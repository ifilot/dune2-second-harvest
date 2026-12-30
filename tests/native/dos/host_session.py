"""Play a session file of tools/dune2_play_session.py with the port.

  host_session.py --program PORT --session FILE --reference DIR   check
  host_session.py --program PORT --session FILE --record          record

The tool for DOS does the work: its actions, waits, repeats, questions about
the manual, comparison of regions and of written files. This program puts the
port in the place of DOSBox: --headless --virtual-clock --script -, one
command after the other. So the same session file drives both, and
--reference takes what the tool recorded from the original under DOSBox
(build/dune2/play-session/reference, or the like for another session).

Different from DOS:
  - time is that of the machine; nothing depends on the speed of the host;
  - pointer_range is not needed, a place is given to the game as it is;
  - after the program has ended there is no screen of DOS: the regions of a
    checkpoint with "exit" are not compared, only the status counts;
  - the key that DOS waits for between two runs starts the program again.

WHOLE SCREENS. The regions of a session leave out what differs between two
runs of the original, and allow a few percent. With --exact a checkpoint that
has passed is watched on until all 64000 pixels have the colours of the
reference, or until SECONDS have gone by. The pointer goes where the reference
has it if dos_probe.py recorded it (observed.json). exact.json in the output folder
has the smallest number of different pixels of every checkpoint, exact/ the
frames that were nearest. This never makes a checkpoint fail. With it a
checkpoint also takes the time that it took when the reference was recorded
(observed.json), so that the port keeps step with the reference.

In the output folder, beside what the tool writes: runN.script, all commands
of a run, which the port can play again without this program
(--headless --virtual-clock --script runN.script), and runN.answers, what it
then has to print."""
import argparse
import json
import re
import select
import shutil
import subprocess
import sys
import time
import types
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT/'tools'))
from PIL import Image, ImageChops

import dune2_play_session as play
import dune2_version

HANG = 60        # host seconds for one answer; the port is in a loop without host_service
ENDED = (85, 85, 85)   # what is shown after the end of the program


class PortClock:
    """Machine time, summed over the runs of the program."""
    kind, note, waiting = 'machine time of the port', '', 0.0

    def __init__(self):
        self.value = 0.0

    def now(self):
        return self.value

    def stalled(self):
        return 0.0


class PortSession(play.Session):
    options = None     # of the command line

    def __init__(self, exe, assets, out, dosbox, library_path, lose=0, ignore=0, double=0, files=None, clock=None, runs=1,
                 version=None):
        self.out, self.game, self.assets, self.version = out, out/'game', assets, version
        self.exe, self.runs, self.date = exe, runs, clock
        self.questions, self.asked = None, []
        self.clock = PortClock()
        PortSession.live = self
        self.counts, self.total, self.steps = {}, {}, []
        self.range, self.pointer, self.passes = (319, 199), None, None
        self.lose, self.ignore, self.double, self.clicks = lose, ignore, double, 0
        self.doubtful, self.exiting, self.ended = 0, False, 0
        self.last = self.port = self.shown = None
        self.started = self.asks = 0
        self.console = []
        (out/'frames').mkdir(parents=True)
        self.game.mkdir()
        for name, data in (files or {}).items():
            (self.game/name).write_bytes(data)
        self.before = self.hashes()
        play.time = types.SimpleNamespace(sleep=self.sleep, monotonic=self.clock.now, strptime=time.strptime)

    # ---- the program

    def start(self):
        self.began = self.last_change = self.clock.now()
        self.clock_began = self.clock.now()
        self.launch()

    def launch(self):
        self.started += 1
        self.run_began, self.machine = self.clock.now(), 0.0
        command = [self.exe, '--headless', '--virtual-clock', '--script', '-', '--saves', self.game]
        if self.date:
            command += ['--clock', self.date]
        if self.options.sound:
            command += ['--sound-log', str(self.out/('run%d.sound' % self.started))]
        command += [self.assets, '--', *self.options.arguments]
        self.script = (self.out/('run%d.script' % self.started)).open('w')
        self.answers = (self.out/('run%d.answers' % self.started)).open('w')
        self.errors = (self.out/('run%d.errors' % self.started)).open('w')
        self.port = subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=self.errors)
        self.unread, self.status, self.unsent, self.sums = b'', None, [], None
        if self.options.samples:
            self.send('samples %s' % (self.out/('run%d.samples' % self.started)))
        self.settle()

    def finish(self):
        """The program is gone, or shall go."""
        if self.port:
            self.port.stdin.close()
            try:
                self.port.wait(10)
            except subprocess.TimeoutExpired:
                self.port.kill()
                self.port.wait()
            self.port.stdout.close()
            for log in (self.script, self.answers, self.errors):
                log.close()
            self.cut()
        self.port = None

    def cut(self):
        """The program ended in the middle of a command: leave out of the
        script what was sent after it."""
        errors = Path(self.errors.name).read_text()
        found = re.search(r'^-:(\d+): the program ended before the script$', errors, re.M)
        if found and self.status is not None:
            path = Path(self.script.name)
            lines = path.read_text().splitlines()[:int(found.group(1))-1]
            path.write_text('\n'.join([*lines, 'exit 10 '+self.status])+'\n')

    def stop(self):
        self.finish()

    def send(self, line, log=None):
        """It goes out with the next question: ask()."""
        self.script.write((log or line)+'\n')
        self.unsent.append(line)

    def answer_line(self):
        while b'\n' not in self.unread:
            if not select.select([self.port.stdout], [], [], HANG)[0]:
                self.port.kill()
                raise play.Failure('the port does not answer: a loop without host_service?')
            data = self.port.stdout.read1(65536)
            if not data:
                status = self.port.wait()
                self.finish()
                raise play.Failure('the port stopped without an end of the program, status %d; see run%d.errors'
                                   % (status, self.started))
            self.unread += data
        line, self.unread = self.unread.split(b'\n', 1)
        return line.decode()

    def ask(self, line, wanted, log=None):
        """Send a command and wait for its answer; None when the program has
        ended instead."""
        self.send(line, log)
        commands, self.unsent = ''.join(command+'\n' for command in self.unsent), []
        try:
            self.port.stdin.write(commands.encode())
            self.port.stdin.flush()
        except BrokenPipeError:
            pass       # its last lines are still to be read
        while True:
            answer = self.answer_line()
            kind, _, rest = answer.partition(' ')
            self.answers.write((re.sub(r'(palette \w+).*', r'\1', answer) if kind == 'frame' else answer)+'\n')
            if kind == 'console':
                self.console.append(rest)
            elif kind == 'exit':
                self.status, _, at = rest.partition(' at ')
                self.clock.value = self.run_began+float(at)
                name = 'EXITED.TXT' if self.started >= self.runs else 'EXIT%d.TXT' % self.started
                (self.game/name).write_text(self.status+'\n')
                self.finish()
                return None
            elif kind == wanted:
                return rest

    def settle(self):
        """Wait until all commands sent have been done."""
        self.asks += 1
        self.ask('echo %d' % self.asks, 'echo')

    # ---- what the tool asks of DOSBox and the X server

    def sleep(self, seconds):
        if self.options.exact and seconds == .1 and not self.exiting:
            seconds = 1/70       # each picture
        if not self.port:
            self.clock.value += seconds
            return
        self.send('wait %.9f' % seconds)
        self.grab(True)

    def grab(self, passed=False):
        changed = False
        if not self.port:
            frame, self.shown = Image.new('RGB', play.SIZE, ENDED), None
        elif not passed and self.last is not None and not self.touched:
            return self.last
        else:
            path = self.out/'frame.ppm'
            answer = self.ask('frame %s' % path, 'frame', 'frame')
            if answer is None:
                return self.grab()
            self.clock.value = self.run_began+float(re.search(r' at (\S+)', answer).group(1))
            self.touched = False
            sums = re.search(r'mode \S+ pixels \S+ palette \S+', answer).group()
            if sums == self.sums and self.last is not None and self.shown is not None:
                return self.last        # not read again
            self.sums = sums
            data = path.read_bytes()
            if data == self.shown:
                # Every byte as in the file before: the picture is the same
                # one, and once() knows it by that.
                return self.last
            changed = self.shown is not None
            self.shown = data
            frame = Image.new('RGB', play.SIZE)
            with Image.open(path) as picture:
                frame.paste(picture, (0, 0))
        # After a picture of the program one with other bytes is another picture.
        if changed or self.last is None or frame.tobytes() != self.last.tobytes():
            self.last_change = self.clock.now()
        self.last = frame
        return frame

    touched = True

    def alive(self):
        if not self.port and not self.exiting:
            raise play.Failure('program returned to DOS early')

    def xdo(self, *args, check=True):
        words = [str(a) for a in args]
        if not self.port:
            # DOS waits for a key between two runs.
            if words[0] == 'keydown' and self.started < self.runs:
                self.launch()
            return
        self.touched = True
        while words:
            kind = words.pop(0)
            if kind == 'keydown' and words[1:3] == ['keyup', words[0]]:
                self.send('key '+words[0])
                words = words[3:]
            elif kind == 'mousemove':
                self.send('mouse %s %s' % (words.pop(0), words.pop(0)))
            elif kind in ('mousedown', 'mouseup'):
                button = {'1': 'left', '2': 'middle', '3': 'right'}[words.pop(0)]
                self.send(('press ' if kind == 'mousedown' else 'release ')+button)
            else:
                raise ValueError(kind)
        self.settle()

    def host(self, x, y):
        return x, y

    # ---- for --exact

    live = None        # the session in work
    pointers = {}      # checkpoint -> place of the pointer in the reference
    times = {}         # checkpoint -> seconds since the one before it, there
    passed = 0.0       # when the last checkpoint passed here
    followed = False
    equal = None       # the checkpoint whose screen has been equal
    acting = False     # judge is asked by confirm(), not for the checkpoint

    def act(self, action):
        self.acting = True
        super().act(action)

    def park(self, place, wait):
        self.acting = True
        super().park(place, wait)
        self.acting = False

    def follow(self, name):
        """Take the pointer where the reference has it. The program does not
        look at a move while it draws the pointer, in DOS as here, so it is
        sent once more a second later, by way of the next pixel."""
        if name:
            self.followed = False
            place = self.pointers.get(name)
            if not place or tuple(place) == self.pointer:
                return
            self.move(*place)
        elif not self.followed and self.pointer and not self.exiting:
            self.followed = True
            x, y = self.pointer
            self.xdo('mousemove', x+(1 if x < 318 else -1), y)
            self.send('wait 0.02')
            self.xdo('mousemove', x, y)


judge_regions = play.judge
SCREEN = (0, 0, 320, 200)
nearest = {}      # of --exact: checkpoint -> [pixels, box, seconds until then, frame, seconds of the start]


worked = [None, {}]     # a picture, and what was worked out for it


def once(what, frame, work):
    """work() for this picture. Most pictures of a session are the one before
    again (grab() then gives the same object), and what is asked of one
    depends on nothing but its pixels, the checkpoint and the reference."""
    if worked[0] is not frame:
        worked[:] = frame, {}
    if what not in worked[1]:
        worked[1][what] = work()
    return worked[1][what]


def watch(point, frame, reference):
    """True when the screen is the reference or has been watched long enough."""
    now = play.time.monotonic()
    count = once(('pixels', point['name']), frame,
                 lambda: play.changed_pixels(frame.crop(SCREEN), reference.crop(SCREEN)))
    if point['name'] not in nearest:
        PortSession.live.follow(point['name'])
    elif now-nearest[point['name']][4] > 1:
        PortSession.live.follow(None)
    found = nearest.setdefault(point['name'], [count+1, None, 0, None, now])
    if count < found[0]:
        box = ImageChops.difference(frame.crop(SCREEN), reference.crop(SCREEN)).getbbox()
        found[:4] = count, box, now-found[4], frame
    options = PortSession.options
    long = not options.still or point['name'] in options.still.split(',')
    return not count or now-found[4] >= (options.exact if long else min(options.exact, 1))


def judge(point, frame, refs):
    """As the tool, but a program that has ended has no screen to compare."""
    if not point.get('exit'):
        live, options = PortSession.live, PortSession.options
        if options.record:      # the references grow as it goes
            ok, detail = judge_regions(point, frame, refs)
        else:
            ok, detail = once(('regions', point['name']), frame, lambda: judge_regions(point, frame, refs))
            detail = {name: dict(row) for name, row in detail.items()}      # the caller adds to it
        if not options.exact or options.record or live.acting:
            return ok, detail
        # From one checkpoint to the next the port takes the time that DOS
        # took, or it would be ahead of the reference. A screen that was equal
        # before that may go by.
        early = live.clock.now() < live.passed+live.times.get(point['name'], 0)
        if live.equal != point['name']:
            if not ok:
                return ok, detail
            ok = watch(point, frame, refs[point['name']])
            detail['screen'] = dict(rule='equals the reference in all pixels, or watched for long enough', ok=ok)
            if not nearest[point['name']][0]:
                live.equal = point['name']
            elif not ok or early:
                return False, detail
            live.detail = detail
        if early:
            return False, live.detail
        live.passed = live.clock.now()
        return True, live.detail
    ended = frame.getpixel((0, 0)) == ENDED
    return ended, {'end': dict(rule='the program has ended; its last screen is not compared', ok=ended)}


def load_reference(folder, script_bytes):
    info = json.loads((folder/'reference.json').read_text())
    play.need(info['script_sha256'] == play.sha(script_bytes), 'the reference was recorded with another session file')
    refs, wrote = {}, {}
    for name, expected in info['frames'].items():
        data = (folder/'frames'/(name+'.png')).read_bytes()
        play.need(play.sha(data) == expected, 'reference frame changed: '+name)
        with Image.open(folder/'frames'/(name+'.png')) as image:
            refs[name] = image.convert('RGB')
    for name, expected in info.get('files', {}).items():
        data = (folder/'files'/name).read_bytes()
        play.need(play.sha(data) == expected, 'reference file changed: '+name)
        wrote[tuple(name.split('-', 1))] = data
    return refs, wrote


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--program', type=Path, required=True)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument('--record', action='store_true', help='with the port itself, for tests')
    mode.add_argument('--reference', type=Path)
    parser.add_argument('--session', type=Path, default=play.SCRIPT)
    parser.add_argument('--out-dir', type=Path, required=True, help='replaced when it is one of an earlier run')
    parser.add_argument('--assets', type=Path, default=ROOT/'binaries/game-v1.0', help='the game folder, read only')
    parser.add_argument('--no-again', action='store_true')
    parser.add_argument('--still', metavar='NAME,NAME', default='',
                        help='of --exact: only these are watched for SECONDS, the others for at most one')
    parser.add_argument('--samples', action='store_true',
                        help='clocks and random numbers at every tick, to runN.samples')
    parser.add_argument('--sound', action='store_true', help='what reaches the sound output, to runN.sound')
    parser.add_argument('--exact', type=float, metavar='SECONDS', default=0, help='compare whole screens too')
    parser.add_argument('--ignore-click', type=int, default=0)
    parser.add_argument('--until', metavar='NAME', help='the last checkpoint that is played')
    dune2_version.argument(parser)
    parser.add_argument('arguments', nargs='*', help='for the program, after --')
    args = parser.parse_args()
    args.session, args.program = args.session.resolve(), args.program.resolve()
    args.game = dune2_version.get(args.version)
    args.dosbox = args.library_path = args.coverage = None
    args.lose_click = args.double_click = 0
    out = args.out_dir.resolve()
    if out.exists():
        play.need((out/'game').is_dir() and (out/'frames').is_dir(), 'refusing to replace %s' % out)
        shutil.rmtree(out)
    script, script_bytes = play.load_script(args.session)
    if args.until:
        names = [point['name'] for point in script['checkpoints']]
        play.need(args.until in names, 'no checkpoint '+args.until)
        del script['checkpoints'][names.index(args.until)+1:]
    refs = wrote = None
    if args.reference:
        refs, wrote = load_reference(args.reference, script_bytes)
        if (args.reference/'observed.json').exists():
            before = 0
            for name, row in json.loads((args.reference/'observed.json').read_text()).items():
                PortSession.pointers[name] = row['pointer']
                # The count begins again with each run of the program.
                PortSession.times[name] = max(0, row['ticks']-before)/60
                before = row['ticks']
        for point in script['checkpoints']:
            point['timeout'] = point.get('timeout', 15)+args.exact+PortSession.times.get(point['name'], 0)
    PortSession.options = args
    play.Session, play.judge = PortSession, judge
    begun = time.monotonic()
    results, seen, files = play.run(args, script, refs, args.program, out, {}, wrote)
    ok = all(r['status'] in ('recorded', 'pass') for r in results)
    if args.record and ok:
        frames = {p['name']: play.sha((out/'frames'/(p['name']+'.png')).read_bytes()) for p in script['checkpoints']}
        written = {p.name: play.sha(p.read_bytes()) for p in sorted((out/'files').glob('*'))}
        (out/'reference.json').write_text(json.dumps(dict(
            script_sha256=play.sha(script_bytes), frames=frames, files=written), indent=1)+'\n')
    (out/'report.json').write_text(json.dumps(dict(passed=ok, checkpoints=results, **files), indent=1)+'\n')
    if args.exact and not args.record:
        (out/'exact').mkdir()
        rows = {}
        for name, (count, box, after, frame, _) in nearest.items():
            frame.crop(SCREEN).save(out/'exact'/(name+'.png'))
            rows[name] = dict(pixels=count, box=box, after=round(after, 3))
            print('  %-20s %s' % (name, 'equal' if not count else '%5d pixels different in %s' % (count, box)))
        (out/'exact.json').write_text(json.dumps(rows, indent=1)+'\n')
    good = sum(r['status'] in ('recorded', 'pass') for r in results)
    print('%s: %d of %d checkpoints, %.1f s of the machine in %.1f s; %s' % (
        'PASS' if ok else 'FAIL', good, len(results), files['host']['session_seconds'], time.monotonic()-begun, out))
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main())
