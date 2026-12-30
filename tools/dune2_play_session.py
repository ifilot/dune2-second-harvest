#!/usr/bin/env python3
"""Drive one scripted Dune II session in DOSBox and judge named checkpoints.

--record runs the hash-pinned original and stores reference frames; --check EXE
runs another executable against them. Script and regions are data:
tests/dune2/play_session/session.json. A pass shows that this scripted path
works; it is not evidence about game functions the path does not reach.
Exit status: 0 all checkpoints pass, 1 a checkpoint failed, 2 setup error.
--session PATH runs another session file; tools/dune2_play_all.py runs all of
them. Beside what session.json uses, such a file may have:
- {"use": NAME} in the list of checkpoints: that checkpoint of session.json;
- "files": {DOS NAME: text file of the same folder, or {"hex": bytes}}, put
  beside the game, which takes them before the members of its archives;
- "clock": date and time that a small program sets in the emulated machine
  before the game starts, so rand() starts with the same number each time;
- "runs": N: the program is started N times in the same folder;
- in a checkpoint, "files": files the program has written by then, compared
  with those of the recording ("bytes" or "saved_game", compare_bytes);
- the actions ["patch_saved", FILE, CHUNK, OFFSET, HEX], which changes a
  saved game between two runs, and ["pointer_range", X, Y] for a screen on
  which the game keeps the pointer in a smaller area;
- the action ["hover", X, Y, SECONDS]: the pointer rests at X, Y;
- the action ["hold", X, Y, SECONDS]: the left button goes down at X, Y and
  up again after so long;
- the actions for the question about the manual, which is another one each
  time: ["question"] waits until one is asked and its box is empty,
  ["answer"] types the right answer and ["answer", WORD] a wrong one. Text
  and picture are read from the screen (tools/dune2_manual_question.py); a
  question that is not recognized fails the checkpoint.
The pins of a recording are in NAME.sha256.json beside the session file,
those of session.json in region_sha256.json. --version v107 plays v1.07 in its
own game folder (tools/dune2_v107_files.py); it has recordings and pins of its
own, the pins in the folder v107 beside the session file. A session file of
the same name in that folder takes the place of the one of v1.0.
--coverage ROUTINES reads the
marks of a program made by tools/dune2_coverage_build.py.

Load on the host must not decide the result. What a checkpoint requires of
the picture is the same under any load; what is made independent of the host
clock is when input is sent and how long is waited:
- Session time. Every wait and limit is counted with the emulator's own
  count of emulated milliseconds, read from its memory (class Clock). An
  emulator that gets too little processor time falls behind the host clock,
  the game with it, and the tool waits exactly that much longer. A program
  that hangs fails at the same limit as before, because the emulator keeps
  counting. Each limit also has a ceiling in host time (CEILING), and an
  emulator that counts nothing for STALL_HOST seconds ends the run; both are
  reported as such, not as a mismatch.
- Pointer. The game draws its own pointer when the mouse driver calls it. A
  click waits until that pointer is seen at the place, presses, moves two
  pixels and waits until the pointer is seen to follow; only then has the
  game taken the press at the right place, and the button is let go.
- Keys are pressed and let go by one xdotool call without a pause.
- A click is sent again only when the tool did not see the game take it
  (the pointer was not seen to follow), session.json allows it ("again",
  with the reason why that is safe) and the screen shows that nothing
  happened. A program that takes a click and does nothing fails as before.
  --no-again forbids repeats. Every repeat and every pointer step sent
  again is counted, printed and stored in report.json.
--lose-click, --ignore-click and --double-click are self-tests of these rules.
With 16 busy loops beside it on its one processor the original still passed 10
runs of 10. A program that is only too slow is not found on a busy host.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import signal
import struct
import subprocess
import sys
import time

from PIL import Image, ImageChops

import dune2_version
from dune2_version import ROOT
from dune2_manual_question import Questions, plain

SCRIPT = ROOT/'tests/dune2/play_session/session.json'
CONF = '''[sdl]
fullscreen=false
output=surface
autolock=false
usescancodes=false
priority=normal,normal
[dosbox]
machine=svga_s3
memsize=16
[render]
frameskip=0
aspect=false
scaler=none
[cpu]
core=normal
cputype=auto
cycles=fixed 20000
[mixer]
nosound=true
[midi]
mpu401=none
[sblaster]
sbtype=sb16
oplmode=auto
[dos]
keyboardlayout=none
[autoexec]
@echo off
mount d "@GAME@"
d:
PLAY.BAT
'''
BATCH = '@echo off\r\nDUNE2.EXE\r\nif errorlevel 1 goto bad\r\necho 0 >EXITED.TXT\r\n' \
        'goto end\r\n:bad\r\necho 1 >EXITED.TXT\r\n:end\r\n'
# "runs" in the session file: every run but the last ends with EXITn.TXT and waits for a key.
AGAIN_BATCH = '@DUNE2.EXE\r\nif errorlevel 1 goto bad\r\necho 0 >EXIT%d.TXT\r\npause\r\n'
MAGIC = b'D2-ROUTINES-RUN:'      # in front of the table of dune2_coverage_build.py
SIZE = (640, 400)      # largest DOSBox window kept; game screens use 320x200
TOLERANCE = 8          # per colour channel
# Seconds of session time (see the head comment) unless a name says host.
CONFIRM = 1.0          # wait for the game's pointer to follow one pointer move
POINTER_TRIES = 3      # pointer moves sent for one step before going on unconfirmed
POINTER_PIXELS = 4     # changed pixels that count as the pointer having moved
AGAIN = 8.0            # no effect for this long: a click not seen to be taken is repeated
AS_BEFORE = .95        # fraction of a region that must be as before the action for "no effect"
MOST_AGAIN = 2         # repeats of one action, and never more than clicks the game was not seen to take
CEILING = 10           # host seconds allowed for one session second of a limit
CEILING_BASE = 30      # host seconds added to every ceiling
START_HOST = 120       # host seconds for the X server and for the emulator window
PIN_WAIT = 3.0         # --record: wait for the pinned picture after the regions hold still
QUESTION = 20.0        # wait for a question about the manual
KEY_NAMES = {' ': 'space', '/': 'slash'}    # what xdotool calls the characters it does not take as they are
STALL_HOST = 30        # host seconds without one emulated millisecond: the emulator does not run


def sha(data):
    return hashlib.sha256(data).hexdigest()


def need(ok, message):
    if not ok:
        sys.stderr.write('dune2_play_session: '+message+'\n')
        raise SystemExit(2)


class Failure(Exception):
    pass


def pins_of(session, version):
    """The file with the pins of a session file."""
    if version.key != 'v100' and session.parent.name != version.key:
        return session.parent/version.key/(session.stem+'.sha256.json')
    return session.parent/'region_sha256.json' if session == SCRIPT else session.with_suffix('.sha256.json')


def load_script(path):
    """The session file and the bytes a recording depends on: the file, the
    checkpoints it takes from session.json ({"use": name}) and the files it
    brings."""
    data = path.read_bytes()
    script = json.loads(data)
    points = {p['name']: p for p in json.loads(SCRIPT.read_bytes())['checkpoints']}
    for index, point in enumerate(script['checkpoints']):
        if 'use' in point:
            need(point['use'] in points, 'no such checkpoint in session.json: '+point['use'])
            script['checkpoints'][index] = points[point['use']]
            data += json.dumps(points[point['use']]).encode()
    names = [p['name'] for p in script['checkpoints']]
    need(len(names) == len(set(names)), 'a checkpoint name is there twice')
    for name, content in sorted(extra_files(path, script).items()):
        data += name.encode()+content
    return script, data


def set_clock(when):
    """A .COM program that sets the date and the BIOS tick count of the
    emulated machine. The game seeds rand() with that time (gfxinit.c), so a
    session with a "clock" starts with the same random numbers each time."""
    day = time.strptime(when, '%Y-%m-%d %H:%M:%S')
    ticks = round((day.tm_hour*3600+day.tm_min*60+day.tm_sec)*1193182/65536)
    return (b'\xB4\x2B\xB9'+struct.pack('<H', day.tm_year)+b'\xB6'+bytes([day.tm_mon])+b'\xB2'+bytes([day.tm_mday])
            + b'\xCD\x21'                                                       # INT 21h/2Bh: date
            + b'\xB4\x01\xB9'+struct.pack('<H', ticks >> 16)+b'\xBA'+struct.pack('<H', ticks & 0xFFFF)
            + b'\xCD\x1A\xC3')                                                  # INT 1Ah/01h: ticks


def extra_files(session, script):
    """The files a session puts beside the game: {DOS name: bytes}. A text of
    this folder (DOS line ends are made here) or {"hex": bytes}. The game
    opens a loose file before the archive member of the same name (file.c)."""
    made = {}
    for name, source in script.get('files', {}).items():
        need(re.fullmatch(r'[A-Z0-9_]{1,8}\.[A-Z0-9]{1,3}', name) and not name.endswith(('.EXE', '.PAK', '.COM', '.BAT')),
             'not a name for an extra file: '+name)
        if isinstance(source, dict):
            made[name] = bytes.fromhex(source['hex'])
        else:
            made[name] = (session.parent/source).read_text(encoding='ascii').replace('\n', '\r\n').encode()
    return made


def equal_fraction(a, b):
    """The part of the pixels whose colours differ by no more than TOLERANCE,
    each of them: so the one that differs most does not either."""
    red, green, blue = ImageChops.difference(a, b).split()
    most = ImageChops.lighter(ImageChops.lighter(red, green), blue).histogram()
    return sum(most[:TOLERANCE+1])/(a.width*a.height)


def changed_pixels(a, b):
    """Number of pixels that are not exactly equal."""
    red, green, blue = ImageChops.difference(a, b).split()
    return a.width*a.height-ImageChops.lighter(ImageChops.lighter(red, green), blue).histogram()[0]


def around(x, y):
    """Box that holds the game's pointer picture when the pointer is at x, y."""
    return (max(0, x-16), max(0, y-16), min(320, x+18), min(200, y+18))


def graphics_mode(frame):
    """True when nothing is drawn outside the 320x200 window area."""
    return not frame.crop((320, 0, 640, 400)).getbbox() and not frame.crop((0, 200, 320, 400)).getbbox()


def judge(point, frame, refs):
    """Return (all passed, {region: detail}) for one frame."""
    result = {}
    if point.get('screen', '320x200') == '320x200':
        window = graphics_mode(frame)
        result['mode'] = dict(rule='320x200 window', value=window, ok=window)
    for region in point['regions']:
        box = tuple(region['box'])
        source = region.get('changed_from', point['name'])
        same = equal_fraction(frame.crop(box), refs[source].crop(box))
        if 'changed_from' in region:
            value, limit, rule = 1-same, region['min'], 'differs from '+source
        else:
            value, limit, rule = same, region['min'], 'equals reference'
        result[region['name']] = dict(rule=rule, value=round(value, 4), min=limit, ok=value >= limit)
    return all(r['ok'] for r in result.values()), result


def saved_chunks(content):
    """The chunks of a saved game: [(name, place of the data, its size)]."""
    found, at = [], 12
    while at+8 <= len(content):
        size = struct.unpack('>I', content[at+4:at+8])[0]
        found.append((content[at:at+4].decode('latin-1').strip(), at+8, size))
        at += 8+size+(size & 1)
    return found


def compare_bytes(rule, data, wanted):
    """Compare a file the program wrote with that of the recording.

    "bytes": every byte. "saved_game": the file is taken apart into its
    chunks (FORM, 4 byte names, lengths with the high byte first); names,
    order and lengths must be the same, and every byte except those the
    session file lists under "may_differ": {chunk: [record length, [[offset
    in the record, length, why], ...]]}. Returns the detail for the report."""
    def chunks(content):
        return [(name, content[at:at+size]) for name, at, size in saved_chunks(content)]
    detail = dict(rule='file as recorded: '+rule['rule'], bytes=len(data), recorded_bytes=len(wanted))
    if rule['rule'] == 'bytes':
        bad = [i for i in range(max(len(data), len(wanted))) if data[i:i+1] != wanted[i:i+1]]
        return dict(detail, different=len(bad), first=bad[:8], ok=not bad)
    ours, theirs = chunks(data), chunks(wanted)
    shape = data[:4]+data[8:12] == wanted[:4]+wanted[8:12] and [(n, len(c)) for n, c in ours] == [(n, len(c)) for n, c in theirs]
    if not shape:
        return dict(detail, chunks=[(n, len(c)) for n, c in ours], recorded=[(n, len(c)) for n, c in theirs], ok=False)
    allowed, bad = {}, {}
    for (name, mine), (_, theirs_) in zip(ours, theirs):
        record, fields = rule.get('may_differ', {}).get(name, [max(1, len(mine)), []])
        for i, (a, b) in enumerate(zip(mine, theirs_)):
            if a != b:
                free = any(low <= i % record < low+length for low, length, _ in fields)
                (allowed if free else bad).setdefault(name, []).append([i//record, i % record, b, a])
    return dict(detail, different_allowed={n: len(v) for n, v in allowed.items()},
                different={n: v[:40] for n, v in bad.items()}, ok=not bad)


class Clock:
    """Session time in seconds.

    Emulated time when it can be had: DOSBox counts the milliseconds it has
    emulated in one 64-bit word of its own memory (PIC_Ticks of its source),
    and this tool reads that word (/proc/PID/mem; the emulator is its child).
    A starved emulator falls behind the host clock, and exactly by that much
    the word falls behind, so waits and limits counted with it give the
    program the same emulated time under any load.

    Otherwise (an emulator build whose place for the word is not in KNOWN,
    or memory cannot be read): host time
    less the time emulator, X server and tool stood in the run queue
    (/proc/PID/schedstat), which is never ahead of emulated time but far
    behind it on a busy host; without schedstat plain host time.
    """

    # Where the word is, by sha256 of the emulator: offset from the start of
    # the program's writable data (Ubuntu dosbox 0.74-3-5build2). Found
    # by comparing two copies of that data taken a quarter second apart: the
    # largest 64-bit word that grows no faster than the milliseconds of the host
    # and stands still while the emulator is stopped.
    KNOWN = {'9213fb131e11cb195bdff40c24513740ce497c5caf1cef1900ad1faad5c5026b': 0x2447810}

    def __init__(self):
        self.seen = {}
        self.host = self.advanced = time.monotonic()
        self.value = self.waiting = 0.0
        self.memory = self.address = self.ticks = self.emulator = None
        self.ran = 0.0
        self.kind = 'host time less run-queue wait (/proc/PID/schedstat)' \
            if self.queue(os.getpid()) is not None else 'host time (no /proc/PID/schedstat)'
        self.note = ''

    @staticmethod
    def queue(pid, field=1):
        """Seconds the process stood in the run queue (field 0: ran)."""
        try:
            return int(Path('/proc/%d/schedstat' % pid).read_text().split()[field])/1e9
        except (OSError, IndexError, ValueError):
            return None

    def watch(self, pid):
        self.now()
        self.seen[pid] = self.queue(pid)

    def now(self):
        host = time.monotonic()
        step, self.host = host-self.host, host
        waited = 0.0
        for pid, before in self.seen.items():
            value = self.queue(pid)
            if value is not None:
                if before is not None:
                    waited += max(0.0, value-before)
                self.seen[pid] = value
        waited = min(waited, step)
        self.waiting += waited
        if self.memory is None:
            self.value += step-waited
            self.advanced = host
            return self.value
        ticks = self.read(self.address)
        ran = self.queue(self.emulator, 0) or 0.0
        if ticks is not None and ticks > self.ticks:
            if ticks-self.ticks > 1000*(host-self.advanced)+1000:
                # Not the counter after all: that is never ahead of the host.
                self.drop('the word ran ahead of the host clock')
                return self.value
            self.value += (ticks-self.ticks)/1000
            self.ticks, self.advanced, self.ran = ticks, host, ran
        elif ran-self.ran > 2:
            # Not the counter after all: that moves while the emulator runs.
            self.drop('the word stood still while the emulator used 2 s of processor time')
        return self.value

    def stalled(self):
        """Host seconds since the emulated clock last moved."""
        return time.monotonic()-self.advanced

    def read(self, address):
        try:
            data = os.pread(self.memory, 8, address)
        except OSError:
            return None
        return struct.unpack('<Q', data)[0] if len(data) == 8 else None

    def drop(self, why):
        os.close(self.memory)
        self.memory = None
        self.kind = 'host time less run-queue wait (/proc/PID/schedstat)'
        self.note = 'emulated clock given up: '+why

    def attach(self, pid, binary, started):
        """Start reading the emulator's millisecond counter, if it can be had."""
        try:
            spans, take = [], False
            for line in Path('/proc/%d/maps' % pid).read_text().splitlines():
                fields = line.split(None, 5)
                path = fields[5] if len(fields) > 5 else ''
                if fields[1].startswith('rw') and (path == binary or (take and not path)):
                    low, high = (int(v, 16) for v in fields[0].split('-'))
                    spans.append((low, high))
                    take = True
                elif take:
                    break
            if not spans:
                raise OSError('no writable data of %s in the memory map' % binary)
            self.memory = os.open('/proc/%d/mem' % pid, os.O_RDONLY)
            offset = self.KNOWN.get(sha(Path(binary).read_bytes()))
            if offset is None:
                raise OSError('its place in this emulator build is not known')
            # The emulator shows its own title picture before it emulates
            # anything: wait until the word counts, and it must not be
            # ahead of the host milliseconds since the start.
            address, limit, before = spans[0][0]+offset, time.monotonic()+START_HOST, None
            while True:
                value = self.read(address)
                if value is None or value > 1000*(time.monotonic()-started)+5:
                    raise OSError('the word at the known place is not the counter')
                if before is not None and value > before > 0:
                    break
                if time.monotonic() > limit:
                    raise OSError('the word at the known place does not count')
                before = value
                time.sleep(.05)
            self.address, self.ticks, self.emulator = address, self.read(address), pid
            self.ran = self.queue(pid, 0) or 0.0
            self.kind = 'emulated milliseconds counted by the emulator (word at data offset %#x)' % (address-spans[0][0])
            self.advanced = time.monotonic()
        except (OSError, struct.error) as error:
            if self.memory is not None:
                os.close(self.memory)
            self.memory = None
            self.note = 'emulated clock not available: %s' % error


class Session:
    def __init__(self, exe, assets, out, dosbox, library_path, lose=0, ignore=0, double=0, files=None, clock=None, runs=1,
                 version=None):
        self.out, self.game, self.assets, self.version = out, out/'game', assets, version
        self.procs = []
        self.questions = None      # Questions, made when the first one is asked
        self.asked = []            # questions of the checkpoint in work: text, picture, what was typed
        self.clock = Clock()
        self.counts = {}
        self.total = {}
        self.steps = []            # pointer steps of the checkpoint in work: what, seen, seconds
        self.range = (319, 199)    # the largest place of the game's pointer
        self.pointer = None        # where the X pointer was last sent, game pixels
        self.passes = None         # check mode: does this frame pass the checkpoint in work
        self.lose, self.ignore, self.double, self.clicks = lose, ignore, double, 0
        self.doubtful = 0          # clicks of the checkpoint in work the game was not seen to take
        self.exiting = False       # the checkpoint in work ends the program
        self.ended = 0             # runs of the program that have ended as they should
        self.game.mkdir(parents=True)
        (out/'frames').mkdir()
        (out/'fb').mkdir()
        for path in sorted(assets.iterdir()):
            if path.is_file() and path.suffix.upper() in ('.PAK', '.CFG', '.DAT') and not path.name.startswith('_'):
                shutil.copyfile(path, self.game/path.name.upper())
        shutil.copyfile(exe, self.game/'DUNE2.EXE')
        batch = BATCH
        if runs > 1:
            batch = '@echo off\r\n'+''.join(AGAIN_BATCH % n for n in range(1, runs))+batch
        if clock:
            (self.game/'SETCLOCK.COM').write_bytes(set_clock(clock))
            batch = re.sub('(?m)^@?DUNE2', lambda m: 'SETCLOCK.COM\r\n'+m.group(), batch)
        self.runs = runs
        for name, data in (files or {}).items():
            (self.game/name).write_bytes(data)
        (self.game/'PLAY.BAT').write_text(batch, newline='')
        self.before = self.hashes()
        (out/'dosbox.conf').write_text(CONF.replace('@GAME@', str(self.game)))
        self.dosbox, self.library_path = dosbox, library_path

    def hashes(self):
        return {p.name: sha(p.read_bytes()) for p in sorted(self.game.iterdir()) if p.is_file()}

    def start(self):
        # A fixed number rather than -displayfd: that option refuses to start
        # where /tmp/.X11-unix is a read-only mount (WSL).
        used = Path('/proc/net/unix').read_text()
        for number in range(100+os.getpid() % 400, 600):
            if '/tmp/.X11-unix/X%d\n' % number in used or Path('/tmp/.X%d-lock' % number).exists():
                continue
            with (self.out/'xvfb.log').open('wb') as log:
                server = subprocess.Popen(
                    ['Xvfb', ':%d' % number, '-screen', '0', '800x600x24', '-nolisten', 'tcp',
                     '-nocursor', '-fbdir', str(self.out/'fb')],
                    stdout=log, stderr=log, start_new_session=True)
            self.procs.append(server)
            end = time.monotonic()+START_HOST
            while time.monotonic() < end:
                time.sleep(.1)
                if server.poll() is not None or '/tmp/.X11-unix/X%d\n' % number in Path('/proc/net/unix').read_text():
                    break
            time.sleep(.5)
            if server.poll() is None:
                break
        else:
            need(False, 'Xvfb did not start; see xvfb.log')
        self.env = dict(os.environ, DISPLAY=':%d' % number, SDL_VIDEODRIVER='x11',
                        SDL_AUDIODRIVER='dummy', LD_LIBRARY_PATH=self.library_path)
        self.env.pop('LD_PRELOAD', None)
        log = (self.out/'dosbox.log').open('wb')
        self.emulator = subprocess.Popen(
            [self.dosbox, '-conf', str(self.out/'dosbox.conf'), '-noconsole'], cwd=self.out,
            env=self.env, stdin=subprocess.DEVNULL, stdout=log, stderr=log, start_new_session=True)
        self.procs.append(self.emulator)
        self.began = self.last_change = time.monotonic()
        self.clock_began = self.clock.now()
        self.last = None
        for pid in (self.emulator.pid, server.pid, os.getpid()):
            self.clock.watch(pid)
        end = time.monotonic()+START_HOST
        while time.monotonic() < end:
            if self.emulator.poll() is not None:
                raise Failure('emulator ended early, status %s' % self.emulator.returncode)
            found = self.xdo('search', '--name', 'DOSBox', check=False).split()
            if found:
                geometry = self.xdo('getwindowgeometry', '--shell', found[-1])
                values = dict(line.split('=') for line in geometry.splitlines() if '=' in line)
                self.x, self.y = int(values['X']), int(values['Y'])
                self.clock.attach(self.emulator.pid, os.path.realpath(shutil.which(self.dosbox)), self.began)
                return
            time.sleep(.1)
        raise Failure('DOSBox window did not appear in %d s of host time' % START_HOST)

    def stop(self):
        for proc in reversed(self.procs):
            if proc.poll() is None:
                os.killpg(proc.pid, signal.SIGTERM)
                try:
                    proc.wait(5)
                except subprocess.TimeoutExpired:
                    os.killpg(proc.pid, signal.SIGKILL)
                    proc.wait()
        shutil.rmtree(self.out/'fb', ignore_errors=True)

    def xdo(self, *args, check=True):
        try:
            done = subprocess.run(['xdotool', *map(str, args)], env=self.env, capture_output=True, text=True,
                                  timeout=START_HOST)
        except subprocess.TimeoutExpired:
            raise Failure('host too busy: xdotool did not return in %d s' % START_HOST)
        if check and done.returncode:
            raise Failure('xdotool failed: '+done.stderr.strip())
        return done.stdout

    def elapsed(self):
        return time.monotonic()-self.began

    def count(self, what):
        self.counts[what] = self.counts.get(what, 0)+1
        self.total[what] = self.total.get(what, 0)+1

    def limit(self, seconds):
        """A limit in session seconds with its ceiling in host seconds."""
        return (self.clock.now()+seconds, time.monotonic()+CEILING*seconds+CEILING_BASE, seconds)

    def over(self, limit):
        """None, 'limit' (session time is up), or host time is up: 'ceiling',
        or 'stalled' when the emulated clock stood still for STALL_HOST."""
        if self.clock.now() > limit[0]:
            return 'limit'
        if self.clock.stalled() > STALL_HOST:
            return 'stalled'
        return 'ceiling' if time.monotonic() > limit[1] else None

    def busy(self, limit):
        """The failure for a wait that ended by host time, not by session time."""
        if self.clock.stalled() > STALL_HOST:
            try:
                state = Path('/proc/%d/stat' % self.emulator.pid).read_text().rsplit(')', 1)[1].split()[0]
            except (OSError, IndexError):
                state = '?'
            return Failure('the emulator emulated nothing for %d s of host time (process state %s)' % (STALL_HOST, state))
        return Failure('host too busy, no conclusion: %.0f s of host time gave less than %s s of session time'
                       % (CEILING*limit[2]+CEILING_BASE, limit[2]))

    def grab(self):
        """Read the virtual X framebuffer (XWD file); no cooperation by DOSBox needed."""
        data = (self.out/'fb/Xvfb_screen0').read_bytes()
        head = struct.unpack('>25I', data[:100])
        start = head[0]+12*head[19]
        width, height, line = head[4], head[5], head[12]
        full = Image.frombuffer('RGB', (width, height), data[start:start+line*height], 'raw', 'BGRX', line, 1)
        frame = full.crop((self.x, self.y, self.x+SIZE[0], self.y+SIZE[1]))
        if self.last is None or frame.tobytes() != self.last.tobytes():
            self.last, self.last_change = frame, time.monotonic()
        return frame

    def marker(self):
        """The file that says that the run of the program in work has ended."""
        return self.game/('EXITED.TXT' if self.ended >= self.runs-1 else 'EXIT%d.TXT' % (self.ended+1))

    def marks(self, magic, count):
        """The numbers of the bytes that are set in the table behind magic, in
        the memory of the emulated machine: the routines a program of
        dune2_coverage_build.py has entered. Read from /proc/PID/mem; the
        machine has 16 MB, in one block. More than one copy of the table can
        be there (a buffer that held the program file); those are 0."""
        found, copies = set(), 0
        with open('/proc/%d/mem' % self.emulator.pid, 'rb', 0) as memory:
            for line in Path('/proc/%d/maps' % self.emulator.pid).read_text().splitlines():
                fields = line.split(None, 5)
                low, high = (int(v, 16) for v in fields[0].split('-'))
                if not fields[1].startswith('rw') or len(fields) > 5 or high-low < 16 << 20:
                    continue
                try:
                    memory.seek(low)
                    data = memory.read(high-low)
                except OSError:
                    continue
                at = data.find(magic)
                while at >= 0:
                    table = data[at+len(magic):at+len(magic)+count]
                    if len(table) == count and not table.strip(b'\0\1'):
                        copies += 1
                        found.update(i for i, v in enumerate(table) if v)
                    at = data.find(magic, at+1)
        return found, copies

    def alive(self):
        if self.emulator.poll() is not None:
            raise Failure('emulator ended early, status %s' % self.emulator.returncode)
        if not self.exiting and (self.marker().exists() or (self.game/'EXITED.TXT').exists()):
            raise Failure('program returned to DOS early')

    def pause(self, seconds):
        limit = self.limit(seconds)
        while not self.over(limit):
            self.grab()
            self.alive()
            time.sleep(min(.1, max(.005, limit[0]-self.clock.value)))
        if self.clock.now() <= limit[0]:
            raise self.busy(limit)

    def confirm(self, box, send, what):
        """Send pointer input and wait until the picture in box changes: the
        game has drawn its pointer anew, so it has taken the input sent before
        it. Also true when the checkpoint in work already passes. False after
        CONFIRM session seconds without either."""
        before = self.grab().crop(box)
        send()
        limit = self.limit(CONFIRM)
        while True:
            frame = self.grab()
            self.alive()
            seen = changed_pixels(frame.crop(box), before) >= POINTER_PIXELS or bool(self.passes and self.passes(frame))
            if seen or self.over(limit):
                self.steps.append([what, seen, round(self.clock.now()-limit[0]+CONFIRM, 2)])
                return seen
            time.sleep(.02)

    def host(self, x, y):
        """The place on the X screen that puts the game's pointer at x, y."""
        return self.x+round(x*319/self.range[0]), self.y+round(y*199/self.range[1])

    def move(self, x, y):
        self.xdo('mousemove', *self.host(x, y))
        self.pointer = (x, y)

    def point(self, x, y):
        """Move the pointer and wait until the game shows its pointer there."""
        if self.pointer == (x, y):
            return True
        for attempt in range(POINTER_TRIES):
            if attempt:
                # X sends no event for a move to the same place: go one pixel aside first.
                self.count('pointer_moves_repeated')
                self.xdo('mousemove', *self.host(x+(1 if x < 318 else -1), y))
            if self.confirm(around(x, y), lambda: self.move(x, y), 'move'):
                return True
        self.count('pointer_moves_unconfirmed')
        return False

    def park(self, place, wait):
        """Put the pointer where it covers no region. Not needed for a pass
        (tried without, all 24 pass), so not repeated when it is not seen."""
        if self.pointer == tuple(place):
            return
        if wait:
            self.confirm(around(*place), lambda: self.move(*place), 'park')
        else:
            self.move(*place)

    def hold(self, x, y, seconds):
        """Hold the button at a place. The step that shows that the press was
        taken goes down, or to the right at the lower edge: a border on which
        the game scrolls the map is only two pixels wide."""
        self.point(x, y)
        self.pause(.3)
        hop = (x, y+2) if y < 196 else (x+2, y)
        self.confirm(around(x, y), lambda: self.xdo('mousedown', 1, 'mousemove', *self.host(*hop)), 'press')
        self.pointer = hop
        self.pause(seconds)
        self.xdo('mouseup', 1)
        self.pause(.2)

    def hover(self, x, y, seconds):
        """The pointer rests at a place, and goes back into the middle."""
        self.point(x, y)
        self.pause(seconds)
        self.point(160, 110)

    def click(self, x, y, counted=True, button=1):
        self.clicks += counted
        placed = self.point(x, y)
        self.pause(.3)
        # The game stores a button event with the pointer place it stored at
        # the driver call before, and DOSBox gives every call the place of
        # that moment. So the press counts at x, y once the pointer was seen
        # there, and the pointer may leave only after the press was taken:
        # the pointer following a two pixel step shows that.
        hop = (x+2 if x+2 < 318 else x-2, y)
        pressed = self.clock.now()
        press = ['mousedown', button]
        lost = counted and self.clicks == self.lose
        if lost or (counted and self.clicks == self.ignore):
            self.count('clicks_withheld_by_option')
            press = []
        seen = self.confirm(around(x, y), lambda: self.xdo(*press, 'mousemove', *self.host(*hop)), 'press')
        self.pointer = hop
        for attempt in range(1, POINTER_TRIES):
            if seen:
                break
            self.count('pointer_moves_repeated')
            place = hop if attempt % 2 == 0 else (x, y)
            seen = self.confirm(around(x, y), lambda: self.move(*place), 'press')
        if lost or not seen:
            self.count('presses_unconfirmed')
        if lost or not seen or not placed:
            self.doubtful += 1
        self.pause(max(0, .15-(self.clock.now()-pressed)))
        self.xdo('mouseup', button)
        self.pause(.2)
        if counted and self.clicks == self.double:
            self.count('clicks_doubled_by_option')
            self.click(x, y, False, button)

    def question(self):
        """Wait until a question about the manual can be read and nothing is
        in the box for the answer. The question before it does not count: its
        answer stands in the box until the box is taken away."""
        if self.questions is None:
            self.questions = Questions(self.assets, self.version)
        limit, why = self.limit(QUESTION), 'no empty box for an answer'
        while True:
            screen = self.grab().crop((0, 0, 320, 200))
            self.alive()
            if self.questions.box_empty(screen):
                found, why = self.questions.read(screen)
                if found:
                    return found
            over = self.over(limit)
            if over == 'limit':
                raise Failure('no question about the manual: '+why)
            if over:
                raise self.busy(limit)
            time.sleep(.02)

    def answer(self, wrong=None):
        """Type the right answer to the question on the screen, or a word that
        is wrong for every question, and see it stand in the box."""
        text, picture, word = self.question()
        if wrong:
            need(all(plain(q[2]) != plain(wrong) for q in self.questions.list), 'right for a question: '+wrong)
            word = wrong
        self.asked.append([text, picture, word])
        self.pause(.5)       # the box is drawn just before the program empties its input
        for char in word:
            self.act(['key', KEY_NAMES.get(char, char)])
        limit = self.limit(CONFIRM)
        while not self.questions.typed(self.grab().crop((0, 0, 320, 200)), word):
            self.alive()
            over = self.over(limit)
            if over:
                raise Failure('the box does not show what was typed: '+word) if over == 'limit' else self.busy(limit)
            time.sleep(.02)

    def act(self, action):
        kind, *args = action
        if kind in ('click', 'right_click'):
            self.click(*args, button=3 if kind == 'right_click' else 1)
        elif kind == 'hold':
            self.hold(*args)
        elif kind == 'hover':
            self.hover(*args)
        elif kind == 'key':
            # One call, no pause: a key held through a busy moment of the host
            # would repeat (DOSBox typematic, 500 ms).
            self.xdo('keydown', args[0], 'keyup', args[0])
            self.pause(.25)
        elif kind == 'pointer_range':
            # The largest pointer place the game allows (mouse_limits). DOSBox
            # stretches its window over the range from 0 to it.
            self.range = tuple(args)
            self.pointer = None
        elif kind == 'patch_saved':
            # File, chunk, offset, hex bytes: change a saved game between two
            # runs of the program, to reach a late mission without playing up
            # to it. The same bytes for the recording and for every check.
            name, chunk, offset, new = args
            path, new = self.game/name, bytes.fromhex(new)
            data = bytearray(path.read_bytes())
            start = next(at for n, at, _ in saved_chunks(bytes(data)) if n == chunk)+offset
            data[start:start+len(new)] = new
            path.write_bytes(data)
        elif kind == 'question':
            self.question()
        elif kind == 'answer':
            self.answer(*args)
        elif kind == 'wait':
            self.pause(args[0])
        elif kind == 'repeat':
            for _ in range(args[0]):
                for inner in args[1]:
                    self.act(inner)
        else:
            raise ValueError(kind)


def frozen_note(session):
    return 'screen unchanged for the last %.1f s of host time' % (time.monotonic()-session.last_change)


def activity(session, point):
    """Sample a live area; it must keep changing through the whole period.
    Nothing is allowed for a tool that was kept from sampling: the longest
    time between two samples is reported beside the longest still time."""
    rule = point['activity']
    box, seconds = tuple(rule['box']), rule['seconds']
    seen, changes, last = set(), [], None
    limit = session.limit(seconds)
    begun, stamp, unseen = session.clock.now(), 0.0, 0.0
    while not session.over(limit):
        digest = sha(session.grab().crop(box).tobytes())
        sampled = session.clock.now()-begun
        stamp, unseen = sampled, max(unseen, sampled-stamp)
        if digest != last:
            changes.append(stamp)
            last = digest
        seen.add(digest)
        session.alive()
        time.sleep(.1)
    if session.clock.now() <= limit[0]:
        raise session.busy(limit)
    gaps = [b-a for a, b in zip(changes, changes[1:]+[max(stamp, seconds)])]
    detail = dict(rule='live area keeps changing for %s s' % seconds, distinct_frames=len(seen), min=rule['min_distinct'],
                  longest_still_seconds=round(max(gaps), 2), max_still_seconds=rule['max_still'],
                  longest_between_samples=round(unseen, 2))
    detail['ok'] = len(seen) >= rule['min_distinct'] and max(gaps) <= rule['max_still']
    return detail


def no_effect(point, previous, frame, before, refs):
    """True when the screen shows that the last action did nothing. The rule
    says what shows it ("when"): "previous", the checkpoint before still
    passes; "both", the default, that and the regions of this checkpoint are
    as they were before the action; "unmatched", nothing more than that this
    checkpoint does not pass (the caller knows), for a click that may be sent
    twice in any state."""
    when = point['again'].get('when', 'both')
    if when == 'unmatched':
        return True
    if previous is None or before is None:
        return False
    if not judge(previous, frame, refs)[0]:
        return False
    return when == 'previous' or all(
        equal_fraction(frame.crop(tuple(r['box'])), before.crop(tuple(r['box']))) >= AS_BEFORE for r in point['regions'])


def note_marks(session, args, name, entered):
    """With --coverage: add the routines first entered up to this checkpoint."""
    if args.coverage and session.emulator.poll() is None:
        found, copies = session.marks(MAGIC, len(args.coverage))
        before = set().union(*map(set, entered.values()))
        entered[name] = sorted(found-before)
        if not copies:
            print('No table of dune2_coverage_build.py in the memory at '+name)


def run(args, script, refs, exe, out, pins, wrote=None):
    """wrote: {(checkpoint, file name): bytes} of the recording, for --check."""
    recording = refs is None
    refs = {} if recording else refs
    session = Session(exe, args.assets, out, args.dosbox, args.library_path,
                      args.lose_click, args.ignore_click, args.double_click,
                      extra_files(args.session, script), script.get('clock'), script.get('runs', 1), args.game)
    results = [dict(name=p['name'], status='not reached') for p in script['checkpoints']]
    entered = {}
    park = tuple(script['park'])
    try:
        session.start()
        previous = frame = None
        for point, row in zip(script['checkpoints'], results):
            exiting = session.exiting = point.get('exit', False)
            row['status'] = 'fail'
            seconds = point.get('timeout', 15)
            session.counts, session.steps, session.doubtful, session.asked = {}, [], 0, []
            host_begun, queue_begun, before = time.monotonic(), session.clock.waiting, frame
            session.passes = None if recording else (lambda picture, p=point: judge(p, picture, refs)[0])
            for action in point.get('actions', []):
                session.act(action)
            begun = session.clock.now()
            if not exiting:
                session.park(point.get('park', park), bool(point.get('actions')))
            live = None
            if 'activity' in point:
                live = activity(session, point)
                begun = session.clock.now()
            boxes = [tuple(r['box']) for r in point['regions']]
            limit = session.limit(seconds-round(session.clock.now()-begun, 2)+(point.get('settle', 1.5) if recording else 0))
            if recording:
                # Reference frame: after the settle time all regions must hold
                # still (within their own limits) for one second and not be blank.
                # Where a pinned region goes on changing within its limit (the
                # first logo glitters for a moment), the frame with exactly the
                # pinned picture is taken; without one, the picture as it is
                # after PIN_WAIT, and the comparison with the pins reports it.
                session.pause(point.get('settle', 1.5))
                wanted = {tuple(r['box']): pins[point['name']][r['name']] for r in point['regions']
                          if r['name'] in pins.get(point['name'], {})}
                held = held_since = exact = None
                while True:
                    session.alive()
                    frame = session.grab()
                    black = frame.crop(boxes[0]).convert('L').histogram()[0]
                    area = (boxes[0][2]-boxes[0][0])*(boxes[0][3]-boxes[0][1])
                    blank = 1-black/area < point.get('min_drawn', .02)
                    moving = []
                    for r, b in zip(point['regions'], boxes):
                        if 'changed_from' in r:
                            value = 1-equal_fraction(frame.crop(b), refs[r['changed_from']].crop(b))
                        elif held is None or r.get('blinks'):
                            continue
                        else:
                            value = equal_fraction(frame.crop(b), held.crop(b))
                        if value < r['min']:
                            moving.append(r['name'])
                    if moving or held is None:
                        held, held_since, exact = frame, session.clock.now(), None
                    if not blank and all(sha(frame.crop(b).tobytes()) == h for b, h in wanted.items()):
                        exact = frame
                    still = 0 if blank else session.clock.now()-held_since
                    if still >= 1 and exact or still >= 1+PIN_WAIT:
                        frame = exact or frame
                        break
                    over = session.over(limit)
                    if over:
                        session.last.save(out/'frames'/(point['name']+'-failed.png'))
                        if over != 'limit':
                            raise session.busy(limit)
                        raise Failure('regions never held still ('+', '.join(moving)+'); '+frozen_note(session))
                    time.sleep(.01)
                refs[point['name']] = frame
                ok, detail = judge(point, frame, refs)
            else:
                best = over = None
                rule = None if args.no_again else point.get('again')
                repeats = 0
                again_at = begun+(rule or {}).get('after', AGAIN)
                while True:
                    session.alive()
                    frame = session.grab()
                    ok, detail = judge(point, frame, refs)
                    score = sum(r['ok'] for r in detail.values())
                    if best is None or score >= best[0]:
                        best = (score, frame, detail)
                    over = session.over(limit)
                    if ok or over:
                        break
                    now = session.clock.now()
                    if rule and repeats < min(session.doubtful, rule.get('most', MOST_AGAIN)) and now >= again_at \
                            and no_effect(point, previous, frame, before, refs):
                        # A click was not seen to be taken and the screen shows
                        # that nothing happened: send it again.
                        repeats += 1
                        session.count('actions_repeated')
                        for action in rule.get('actions', point['actions']):
                            session.act(action)
                        if not exiting:
                            session.park(point.get('park', park), True)
                        limit = session.limit(seconds)
                        again_at = session.clock.now()+rule.get('after', AGAIN)
                        continue
                    time.sleep(.1)
                _, frame, detail = best
                if not ok and over != 'limit':
                    session.last.save(out/'frames'/(point['name']+'-failed.png'))
                    raise session.busy(limit)
            if exiting:
                limit = session.limit(5)
                marker = session.marker()
                while not marker.exists() and not session.over(limit):
                    time.sleep(.1)
                value = marker.read_text().strip() if marker.exists() else 'absent'
                session.ended += 1
                session.exiting = session.ended >= session.runs
                detail['dos_return'] = dict(rule='program returned to DOS with errorlevel 0', value=value, ok=value == '0')
            if live:
                detail['activity'] = live
            for rule in point.get('files', []):
                # A file the program has written by now; the screen says that
                # it is done, so it is read once.
                path = session.game/rule['name']
                data = path.read_bytes() if path.exists() else None
                if data is not None:
                    (out/'files').mkdir(exist_ok=True)
                    (out/'files'/(point['name']+'-'+rule['name'])).write_bytes(data)
                if data is None or not data:
                    detail[rule['name']] = dict(rule='file written', ok=False)
                elif recording:
                    detail[rule['name']] = dict(rule='file written', bytes=len(data), ok=True)
                else:
                    detail[rule['name']] = compare_bytes(rule, data, wrote[point['name'], rule['name']])
            row.update(waited=round(session.clock.now()-begun, 2), at=round(session.elapsed(), 1),
                       host_seconds=round(time.monotonic()-host_begun, 2),
                       queue_seconds=round(session.clock.waiting-queue_begun, 2), regions=detail)
            if session.counts:
                row['repeats'] = dict(session.counts)
            if session.steps:
                row['pointer_steps'] = session.steps
            if session.asked:
                row['asked'] = session.asked
            frame.save(out/'frames'/(point['name']+'.png'))
            if not all(r['ok'] for r in detail.values()):
                bad = [n for n, r in detail.items() if not r['ok']]
                raise Failure('mismatch in '+', '.join(bad)+'; '+frozen_note(session))
            note_marks(session, args, point['name'], entered)
            row['status'] = 'recorded' if recording else 'pass'
            note = '  '+', '.join('%s %d' % item for item in sorted(session.counts.items())) if session.counts else ''
            print('%-9s %-16s at %5.1f s%s' % (row['status'], row['name'], row['at'], note), flush=True)
            previous = point
    except Failure as error:
        row = next((r for r in results if r['status'] == 'fail'), results[0])
        row.update(status='fail', reason=str(error), at=round(session.elapsed(), 1) if hasattr(session, 'began') else 0)
        if hasattr(session, 'emulator'):
            note_marks(session, args, row['name'], entered)
        if session.counts:
            row['repeats'] = dict(session.counts)
        if getattr(session, 'last', None):
            session.last.save(out/'frames'/(row['name']+'-failed.png'))
        print('FAIL      %-16s at %5.1f s: %s' % (row['name'], row['at'], error), flush=True)
    finally:
        session.stop()
    if args.coverage:
        (out/'coverage.json').write_text(json.dumps(dict(
            session=args.session.stem, passed=all(r['status'] in ('recorded', 'pass') for r in results), entered=entered))+'\n')
    after = session.hashes()
    changed = sorted(n for n in set(after) | set(session.before) if after.get(n) != session.before.get(n))
    session.clock.now()
    host = dict(clock=session.clock.kind, clock_note=session.clock.note,
                host_seconds=round(session.elapsed(), 1) if hasattr(session, 'began') else 0,
                session_seconds=round(session.clock.value-session.clock_began, 1) if hasattr(session, 'began') else 0,
                queue_seconds=round(session.clock.waiting, 1),
                load_average=os.getloadavg()[0])
    return results, refs, dict(files_before=session.before, files_changed_or_created=changed,
                               repeats=dict(session.total), host=host)


def confusion(script, refs):
    """Check that no checkpoint already matches the screen before it."""
    notes = []
    previous = None
    for point in script['checkpoints']:
        if previous and not point.get('may_match_previous') and judge(point, refs[previous], refs)[0]:
            notes.append(point['name']+' already matches '+previous)
        previous = point['name']
    return notes


def region_hashes(script, refs):
    return {p['name']: {r['name']: sha(refs[p['name']].crop(tuple(r['box'])).tobytes())
                        for r in p['regions'] if 'changed_from' not in r and not r.get('unpinned')}
            for p in script['checkpoints'] if p['name'] in refs}


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument('--record', action='store_true')
    mode.add_argument('--check', type=Path, metavar='EXE')
    dune2_version.argument(parser)
    parser.add_argument('--out-dir', type=Path,
                        help='holds reference/ (from --record) and check-LABEL/; default build/dune2/play-session, '
                             'for v1.07 play-session-v107')
    parser.add_argument('--label', help='name of the check directory, default: start of the EXE hash')
    parser.add_argument('--assets', type=Path, help='the game folder, read only; default: that of the version')
    parser.add_argument('--reference', type=Path)
    parser.add_argument('--dosbox', default=os.environ.get('DOSBOX', '/usr/bin/dosbox'))
    parser.add_argument('--library-path', default=os.environ.get('DOSBOX_LIBRARY_PATH', ''))
    parser.add_argument('--session', type=Path, default=SCRIPT,
                        help='another session.json, for a control; the recording must have been made with it')
    parser.add_argument('--no-again', action='store_true',
                        help='never send an action a second time (the "again" rules of session.json are not used)')
    parser.add_argument('--lose-click', type=int, default=0, metavar='N',
                        help='self-test of the tool: click N (counted from 1) is not sent and the tool knows that the '
                             'game did not take it; it must be repaired by one repeat')
    parser.add_argument('--ignore-click', type=int, default=0, metavar='N',
                        help='self-test of the tool: click N is not sent and the tool does not know, as if the program '
                             'took it and did nothing; the check must fail')
    parser.add_argument('--double-click', type=int, default=0, metavar='N',
                        help='self-test of the tool: send click N twice')
    parser.add_argument('--coverage', type=Path, metavar='ROUTINES',
                        help='with --check of a program of dune2_coverage_build.py: its routines.json; the routines '
                             'entered up to each checkpoint are written to coverage.json')
    # A stopped tool stops its emulator and X server too.
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(143))
    args = parser.parse_args()
    if args.coverage:
        args.coverage = json.loads(args.coverage.read_text())
    args.game = version = dune2_version.get(args.version)
    old = version.key == 'v100'
    args.assets = args.assets or (ROOT/'binaries/game-v1.0' if old else version.reference.parent)
    args.out_dir = args.out_dir or ROOT/'build/dune2'/('play-session' if old else 'play-session-'+version.key)
    args.session = args.session.resolve()
    own = args.session.parent/version.key/args.session.name
    if own.is_file():
        args.session = own
    script, script_bytes = load_script(args.session)
    base = args.out_dir.resolve()
    assets = args.assets.resolve()
    need(assets.is_dir() and (assets/'DUNE.PAK').is_file(), 'assets not found: %s' % assets)
    need(base != assets and assets not in base.parents and base not in assets.parents, 'output must not overlap the assets')
    need(not set('"\n') & set(str(base)), 'unsupported character in output path')
    for tool in ('Xvfb', 'xdotool', args.dosbox):
        need(shutil.which(tool), 'missing tool '+tool)
    exe = (version.reference_path(args.reference) if args.record else args.check).resolve()
    need(exe.is_file(), 'missing executable %s' % exe)
    need(not (args.record and (args.lose_click or args.ignore_click or args.double_click)), 'the self-tests are for --check')
    digest = sha(exe.read_bytes())
    stored = base/'reference'
    refs = wrote = None
    if args.record:
        need(digest == version.pin, 'the reference executable does not have the pinned hash')
        out = stored
    else:
        need((stored/'reference.json').is_file(), 'no usable reference; run --record first')
        info = json.loads((stored/'reference.json').read_text())
        need(info['script_sha256'] == sha(script_bytes), 'references were recorded with another session.json')
        refs = {}
        for name, expected in info['frames'].items():
            data = (stored/'frames'/(name+'.png')).read_bytes()
            need(sha(data) == expected, 'reference frame changed: '+name)
            with Image.open(stored/'frames'/(name+'.png')) as image:
                refs[name] = image.convert('RGB')
        wrote = {}
        for name, expected in info.get('files', {}).items():
            data = (stored/'files'/name).read_bytes()
            need(sha(data) == expected, 'reference file changed: '+name)
            wrote[tuple(name.split('-', 1))] = data
        out = base/('check-'+(args.label or digest[:12]))
        need(out.parent == base, 'label must be a plain name')
    if out.exists():
        need((out/'game').is_dir() or (out/'report.json').is_file(), 'refusing to replace %s' % out)
        shutil.rmtree(out)
    print(('Recording ' if args.record else 'Checking ')+str(exe), digest, flush=True)
    stored_pins = pins_of(args.session, version)
    pins = json.loads(stored_pins.read_text()) if stored_pins.is_file() else {}
    results, seen, files = run(args, script, refs, exe, out, pins, wrote)
    ok = all(r['status'] in ('recorded', 'pass') for r in results)
    problems = []
    if args.record and ok:
        problems = confusion(script, seen)
        actual = region_hashes(script, seen)
        (out/'region_sha256.json').write_text(json.dumps(actual, indent=1)+'\n')
        if pins:
            problems += ['region hash differs from the stored pin: %s/%s' % (n, r)
                         for n in actual for r in actual[n] if pins.get(n, {}).get(r) != actual[n][r]]
        ok = not problems
        if ok:
            frames = {p['name']: sha((out/'frames'/(p['name']+'.png')).read_bytes()) for p in script['checkpoints']}
            written = {p.name: sha(p.read_bytes()) for p in sorted((out/'files').glob('*'))}
            (out/'reference.json').write_text(json.dumps(
                dict(executable_sha256=digest, script_sha256=sha(script_bytes), frames=frames,
                     **(dict(files=written) if written else {})), indent=1)+'\n')
    emulator = subprocess.run([args.dosbox, '-version'], capture_output=True, text=True).stdout
    emulator = next((line for line in emulator.splitlines() if 'version' in line), 'unknown')
    report = dict(mode='record' if args.record else 'check', passed=ok, executable=str(exe), executable_sha256=digest,
                  executable_is_original=digest == version.pin, game=version.title,
                  emulator=emulator,
                  emulator_sha256=sha(Path(shutil.which(args.dosbox)).read_bytes()),
                  configuration=CONF, script_sha256=sha(script_bytes), tool_sha256=sha(Path(__file__).read_bytes()),
                  self_test=dict(lose_click=args.lose_click, ignore_click=args.ignore_click, double_click=args.double_click),
                  again_rules_used=not args.no_again,
                  problems=problems, checkpoints=results, **files)
    (out/'report.json').write_text(json.dumps(report, indent=1)+'\n')
    for problem in problems:
        print('PROBLEM', problem)
    good = sum(r['status'] in ('recorded', 'pass') for r in results)
    repeats = files['repeats']
    host = files['host']
    print('Input sent again: %s' % (', '.join('%s %d' % item for item in sorted(repeats.items())) or 'nothing'))
    print('Time: %.1f s of the session clock in %.1f s of host time; emulator, X server and tool waited %.1f s for a '
          'processor; load average %.1f' % (host['session_seconds'], host['host_seconds'], host['queue_seconds'],
                                           host['load_average']))
    print('Clock: %s%s' % (host['clock'], '; '+host['clock_note'] if host['clock_note'] else ''))
    print('%s: %d of %d checkpoints; %s' % ('PASS' if ok else 'FAIL', good, len(results), out/'report.json'))
    return 0 if ok else 1


if __name__ == '__main__':
    raise SystemExit(main())
