#!/usr/bin/env python3
"""Record all that the original gives the sound card in the play sessions.

  sound_dos_record.py --out DIR [--jobs N] [--times N] [session ...]

Each session of tests/dune2/play_session is played by the original program in
DOSBox, TIMES times, into DIR/NAME/N. Nothing of the program is changed and
nothing in its memory; what is written down comes from three places:

  *.dro         the raw OPL capture of DOSBox: every write of the FM chip that
                changes a register, with emulated milliseconds. DOSBox begins
                a new file after 30 seconds without a write.
  sound.flac    the wave capture of DOSBox, one channel. PLAY.BAT turns the FM
                chip down in the mixer of DOSBox first, so it has the output of
                the Sound Blaster alone.
  events.jsonl  the memory of the program, looked at every millisecond by a
                process of its own (watch below); a line for each change of
                  starts    the ring of 16 sequences that ALFX.DRV was told
                            to start (3C2 where the next goes, 3C4 what was
                            read, 3C6 the numbers), with the first four bytes of
                            the newest one, which carry its volume
                  voice     what SBDIG.ADV plays: length, period, FNV-1a
                  queue     the samples still to be spoken, the priority of
                            the one that plays, DS:01AA, 3BFC
                  input     what the player did, at the tick at which the
                            program got it: the ring of scan codes of
                            keyboard.asm (2814:0244), the pointer, the buttons
                every line has the state of rand (DS:70F4) too
  beforeN       the files of the game folder that are not as shipped, when run
                N of the program begins
  plays.json    what is in sound.flac (sound_dos_wave.py)
  observed.json place of the pointer and clock at each checkpoint, for
                host_session.py --exact
  reference.json, frames, files   of tools/dune2_play_session.py

No window, no sound: DOSBox runs on an X server without a screen and with the
null driver of SDL."""
import argparse
import json
import os
import shutil
import struct
import subprocess
import sys
import threading
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

sys.dont_write_bytecode = True
HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path[:0] = [str(HERE), str(ROOT / 'tests/native')]
import sound_dos_wave  # noqa: E402
from guard_reference import linear, locate, longword, word  # noqa: E402

SESSIONS = ROOT / 'tests/dune2/play_session'
NAMES = ('session', 'save_load', 'win', 'lose', 'harvest', 'late', 'finale', 'manual')
DGROUP = 0x332f
STATE_SAMPLE, STATE_MUSIC = 0x5a5e, 0x5a2e
ALFX_HEAD = bytes.fromhex('e9d018e9480b')


def watch(memory, base, load, clock, stop):
    """The process that looks. memory is an open file of the emulator's."""
    def read(at, count):
        data = os.pread(memory, count, at)
        if len(data) != count:
            raise OSError
        return data
    ring = voice = queue = bank = mouse = scans = None
    data_at = base + (load + DGROUP) * 16
    keys_at = base + (load + 0x2814) * 16 + 0x244
    parent = os.getppid()
    with open(stop + '/events.jsonl', 'a', buffering=1) as log:
        while os.getppid() == parent:
            time.sleep(.0008)
            now = struct.unpack('<Q', read(clock, 8))[0]
            data = read(data_at, 0x7100)
            row = dict(ms=now, ticks=longword(data, 0x6db8), rand=longword(data, 0x70f4))
            at = linear(data, 0x39e6)
            name = read(base + at, 13).split(b'\0')[0].decode('latin-1') if 0 < at < 0xa0000 else ''
            if name != bank:
                print(json.dumps(dict(row, bank=name)), file=log)
                bank = name
            values = [*struct.unpack_from('<5h', data, 0x1aa), word(data, 0x3bfc)]
            if values != queue:
                print(json.dumps(dict(row, queue=values[:5], priority=values[5])), file=log)
                queue = values
            place = [*struct.unpack_from('<hh', data, 0x6770), data[0x67a9]]
            if place != mouse:
                print(json.dumps(dict(row, input='mouse', place=place)), file=log)
                mouse = place
            keys = read(keys_at, 20)
            if keys[18:] != scans:
                print(json.dumps(dict(row, input='keys', scans=keys[:16].hex(), put=word(keys, 18))), file=log)
                scans = keys[18:]
            entry = linear(data, STATE_MUSIC + 0x0e)
            if 0 < entry < 0x9e000:
                image = read(base + entry, 0x3d6)
                if image[:6] == ALFX_HEAD:
                    put, taken = struct.unpack_from('<HH', image, 0x3c2)
                    if ring is None or ring[0] != put:
                        first = b''
                        where = linear(image, 0x39e)
                        if put < 16 and where:
                            number = image[0x3c6 + (put - 1 & 15)]
                            first = read(base + where + word(read(base + where + 2 * number, 2), 0), 4)
                        ring = (put,)
                        print(json.dumps(dict(row, starts=image[0x3c6:0x3d6].hex(), put=put, taken=taken,
                                              first=first.hex())), file=log)
                elif ring:
                    ring = None
            driver = linear(data, STATE_SAMPLE + 0x0e)
            if not 0 < driver < 0x9e000:
                continue
            image = read(base + driver, 0x150)
            if image[2:6] != b'Copy':
                continue
            block = linear(image, 0x10a)
            state = word(image, 0x14c)
            plays = (block, read(base + block, 64)) if state == 2 and 0 < block < 0xa0000 else None
            if plays != voice:
                if plays:
                    head = plays[1]
                    size = int.from_bytes(head[1:4], 'little')
                    row['voice'] = head[0]
                    if head[0] == 1:
                        value = 2166136261
                        for byte in read(base + block + 6, size - 2):
                            value = (value ^ byte) * 16777619 & 0xffffffff
                        row.update(size=size - 2, period=256 - head[4], fnv=value)
                else:
                    row['voice'] = 'none'
                print(json.dumps(row), file=log)
                voice = plays


def recorder():
    """The session of dune2_play_session.py with the three observers."""
    from sound_reference import KEYS, SoundSession, play
    plain = play.Session

    class Recorder(SoundSession):
        seen, watcher, runs_ = None, None, 0

        def __init__(self, *args, **more):
            super().__init__(*args, **more)
            path = self.out / 'mapper.txt'
            path.write_text('hand_caprawopl "key 293"\nhand_recwave "key 292"\n' + ''.join(
                'key_%s "key %d"\n' % item for item in KEYS.items()))
            batch = self.game / 'PLAY.BAT'
            if 'SOUND_DOS_MIXED' in os.environ:
                return
            batch.write_bytes(batch.read_bytes().replace(b'pause\r\n', b'mixer fm 0:0 /noshow\r\npause\r\n', 1))

        def start(self):
            self.observed = {}
            self.files(1)
            plain.start(self)
            self.mem = os.open('/proc/%d/mem' % self.emulator.pid, os.O_RDONLY)
            until = self.clock.now() + 3
            while self.clock.now() < until:
                time.sleep(.05)
            for key in ('F12', 'F11', 'space'):
                self.xdo('key', key)
                time.sleep(.5)
            threading.Thread(target=self.find, daemon=True).start()

        def files(self, run):
            to = self.out / ('before%d' % run)
            to.mkdir()
            for path in self.game.iterdir():
                original = self.assets / path.name
                if path.is_file() and path.suffix not in ('.BAT', '.COM', '.EXE') and not path.name.startswith('EXIT') and not (
                        original.is_file() and original.read_bytes() == path.read_bytes()):
                    shutil.copy(path, to)

        def xdo(self, *args, **more):
            if args[0] == 'keydown' and self.runs_ < self.ended:
                self.runs_ = self.ended
                self.files(self.ended + 1)      # this key ends the PAUSE between two runs
            return super().xdo(*args, **more)

        def find(self):
            """The program can lie elsewhere in its second run."""
            while self.emulator.poll() is None:
                try:
                    place = locate(self.emulator.pid, self.mem)
                except (ValueError, OSError):
                    place = None
                if place and place != self.seen:
                    self.seen = place
                    if self.watcher:
                        self.watcher.kill()
                    self.watcher = subprocess.Popen(
                        [sys.executable, str(HERE / 'sound_dos_record.py'), '--watch', str(self.mem),
                         *map(str, place), str(self.clock.address), str(self.out)], pass_fds=[self.mem],
                        stderr=(self.out / 'watch.log').open('a'))
                time.sleep(.3)

        def stop(self):
            plain.stop(self)     # SIGTERM: DOSBox closes its captures
            if self.watcher:
                self.watcher.kill()
                self.watcher.wait()

    def note(session, args, name, entered, original=play.note_marks):
        if session.seen:
            base, load = session.seen
            data = os.pread(session.mem, 0x7000, base + (load + DGROUP) * 16)
            session.observed[name] = dict(pointer=struct.unpack_from('<hh', data, 0x6770), ticks=longword(data, 0x6db8),
                                          ms=session.clock.read(session.clock.address))
            (session.out / 'observed.json').write_text(json.dumps(session.observed, indent=1) + '\n')
        return original(session, args, name, entered)

    play.Session, play.note_marks = Recorder, note
    return play


def one(name, number, out, mixed):
    """One recording, then only what is needed of it."""
    work, place = out / name / ('work%d' % number), out / name / str(number)
    for path in (work, place):
        shutil.rmtree(path, ignore_errors=True)
    done = subprocess.run([sys.executable, str(HERE / 'sound_dos_record.py'), '--play', '--record', '--session',
                           str(SESSIONS / (name + '.json')), '--out-dir', str(work)], capture_output=True, text=True,
                          env=dict(os.environ, SDL_AUDIODRIVER='dummy', **({'SOUND_DOS_MIXED': '1'} if mixed else {})))
    work.mkdir(parents=True, exist_ok=True)
    (work / 'play.log').write_text(done.stdout + done.stderr)
    last = ((done.stdout or done.stderr).strip().splitlines() or ['no output'])[-1]
    made = work / 'reference'
    if done.returncode == 0:
        place.mkdir()
        for path in [*made.glob('*.json*'), *(made / 'capture').glob('*.dro'), work / 'play.log', made / 'dosbox.conf']:
            shutil.copy(path, place)
        for path in ('frames', 'files', 'before1', 'before2'):
            if (made / path).is_dir():
                shutil.copytree(made / path, place / path)
        waves = list((made / 'capture').glob('*.wav'))
        if len(waves) != 1 or (made / 'watch.log').read_text():
            last, done.returncode = 'FAIL: %d wave captures; see watch.log' % len(waves), 1
        else:
            subprocess.run(['ffmpeg', '-loglevel', 'error', '-y', '-i', str(waves[0]), '-af', 'pan=mono|c0=c0',
                            '-compression_level', '8', str(place / 'sound.flac')], check=True)
            if not mixed:
                sound_dos_wave.reduce(place)
        shutil.rmtree(work)
    print('%-10s %d %s' % (name, number, last), flush=True)
    return done.returncode


def main():
    if sys.argv[1:2] == ['--watch']:
        memory, base, load, clock = map(int, sys.argv[2:6])
        try:
            watch(memory, base, load, clock, sys.argv[6])
        except OSError:
            pass                # the emulator is gone
        return 0
    if sys.argv[1:2] == ['--play']:
        del sys.argv[1]
        return recorder().main()
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--out', type=Path, default=ROOT / 'build/dune2/sound-dos')
    parser.add_argument('--jobs', type=int, default=4)
    parser.add_argument('--times', type=int, default=3)
    parser.add_argument('--first', type=int, default=1, help='number of the first recording')
    parser.add_argument('--mixed', action='store_true', help='leave the FM chip in the wave, for sound_dos_level.py')
    parser.add_argument('sessions', nargs='*')
    args = parser.parse_args()
    args.out = args.out.resolve()
    args.out.mkdir(parents=True, exist_ok=True)
    with ThreadPoolExecutor(args.jobs) as pool:
        jobs = [pool.submit(one, name, number, args.out, args.mixed) for number in range(args.first, args.first + args.times)
                for name in args.sessions or NAMES]
        return max(job.result() for job in jobs)


if __name__ == '__main__':
    raise SystemExit(main())
