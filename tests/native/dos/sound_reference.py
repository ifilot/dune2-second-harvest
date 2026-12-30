#!/usr/bin/env python3
"""Record what the original sends to the sound card in a scripted session.

  sound_reference.py --record --session FILE --out-dir DIR
  sound_reference.py --reduce film DIR [DIR ...] [session DIR]

The second form writes sound_reference.json beside this file from finished
recordings, for sound_check.py: hashes and times, nothing that sounds. The
recordings of the film have to agree in all that is kept of them.

A play session of tools/dune2_play_session.py in DOSBox with two observers,
neither of which touches the program:
  reference/capture/*.dro   every register write of the FM chip that changes
                            a value, with emulated milliseconds, by the raw
                            OPL capture of DOSBox, started at a PAUSE
                            before the program
  reference/sound.jsonl     memory of the program every 2 ms or so, a line for
                            each change: clock, bank, the start of a sample
                            with length, rate and FNV-1a of its bytes
Linux only.

The capture begins with the first note of the title, with the registers as
DOSBox keeps them, which nobody has cleared; a write that changes nothing is
not in it. The same sample twice in a row, with no pause, is seen once."""
import json
import os
import struct
import sys
import threading
import time
from pathlib import Path

sys.dont_write_bytecode = True
ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / 'tests/native'))
from guard_reference import linear, locate, longword, play, word  # noqa: E402

DGROUP = 0x332f
STATE_SAMPLE, STATE_MUSIC = 0x5a5e, 0x5a2e      # struct driver_state; entry at +0E
PLAYING = 2                                     # SBDIG.ADV +14Ch
SBDIG_HEAD = b'Copy'


# The key maps of DOSBox by default, but for the capture: its Ctrl+Alt+F7 does
# not arrive through xdotool, so it is F12, which the program does not know.
KEYS = dict(esc=27, enter=13, space=32, bspace=8, tab=9, up=273, down=274, right=275, left=276, lshift=304,
            rshift=303, lctrl=306, rctrl=305, lalt=308, ralt=307, slash=47, period=46, comma=44, minus=45,
            **{c: ord(c) for c in 'abcdefghijklmnopqrstuvwxyz0123456789'}, **{'f%d' % n: 281 + n for n in range(1, 11)})


MARK = 25                       # writes to the FM chip from one mark to the next


def fnv(data):
    value = 2166136261
    for byte in data:
        value = (value ^ byte) * 16777619 & 0xffffffff
    return value


def channel(register):
    """The channel of the FM chip that a register belongs to, or None."""
    if 0xa0 <= register < 0xc9:
        return register & 15
    slot = register & 31
    return slot // 8 * 3 + slot % 8 % 3 if 0x20 <= register < 0xf6 and slot % 8 < 6 else None


def capture(path):
    """A .dro file: the registers at its start and the writes after that,
    (milliseconds, register, value)."""
    data = path.read_bytes()
    pairs, _, _, _, _, short, long, codes = struct.unpack_from('<IIBBBBBB', data, 12)
    if data[:12] != b'DBRAWOPL\2\0\0\0':
        raise ValueError('%s: not a capture of DOSBox 0.74' % path)
    table, body, now, rows = data[26:26 + codes], data[26 + codes:], 0, []
    for i in range(pairs):
        code, value = body[2 * i], body[2 * i + 1]
        if code == short:
            now += value + 1
        elif code == long:
            now += value + 1 << 8
        else:
            rows.append((now, table[code & 127] | (code >> 7) << 8, value))
    # First the registers in their order, those of both chips by turns.
    order = [(register & 255, register >> 8) for _, register, _ in rows]
    start = next(i for i in range(1, len(rows)) if order[i] < order[i - 1])
    # The notes (B0..B8) are not among them, so the first write may repeat.
    held, writes = {}, []
    for row in rows[start:]:
        if 0xb0 <= row[1] <= 0xb8:
            if held.get(row[1], 0) == row[2]:
                continue
            held[row[1]] = row[2]
        writes.append(row)
    return {register: value for _, register, value in rows[:start]}, writes


def marks(writes):
    """[count, hash of the registers and values so far, milliseconds]"""
    value, rows = 2166136261, []
    for count, (time_, register, number) in enumerate(writes, 1):
        for byte in (register, number):
            value = (value ^ byte) * 16777619 & 0xffffffff
        if count % MARK == 0:
            rows.append([count, value, round(time_)])
    return rows


def reduce(film, session):
    def read(directory):
        folder = Path(directory) / 'reference'
        rows = [json.loads(line) for line in (folder / 'sound.jsonl').read_text().splitlines()]
        return ([[r['ticks'], r['size'], r['period'], r['fnv']] for r in rows if 'block' in r],
                *capture(next((folder / 'capture').glob('*.dro'))))
    result = {}
    for number, directory in enumerate(film):
        voices, start, writes = read(directory)
        parts = [[w for w in writes if channel(w[1]) == c] for c in range(9)]
        row = dict(voices=voices, start={str(k): v for k, v in start.items()}, channels=[marks(p) for p in parts[:8]],
                   effects=[register << 8 | value for _, register, value in parts[8]])
        # The hash of a write is enough to find it again.
        row['effects'] = [fnv(v.to_bytes(2, 'little')) & 0xffff for v in row['effects']]
        if number:
            first = result['film']
            for c, (a, b) in enumerate(zip(first['channels'], row['channels'])):
                n = min(len(a), len(b))
                if [m[:2] for m in a[:n]] != [m[:2] for m in b[:n]]:
                    raise SystemExit('the recordings of the film differ in channel %d' % c)
            # A short sample can be missed while the host is busy.
            heard = iter(v[1:] for v in first['voices'])
            if not all(v[1:] in heard for v in voices):
                raise SystemExit('the recordings of the film differ in their voices')
        else:
            result['film'] = row
    voices, start, writes = read(session)
    result['session'] = dict(voices=voices, start={str(k): v for k, v in start.items()}, marks=marks(writes[:2000]))
    text = json.dumps(result, separators=(',', ':')).replace(',"', ',\n"').replace('],[[', '],\n[[')
    (Path(__file__).parent / 'sound_reference.json').write_text(text + '\n')


class SoundSession(play.Session):
    reader = None

    def __init__(self, *args, **more):
        super().__init__(*args, **more)
        (self.out / 'mapper.txt').write_text('hand_caprawopl "key 293"\n' + ''.join(
            'key_%s "key %d"\n' % item for item in KEYS.items()))
        conf = self.out / 'dosbox.conf'
        conf.write_text(conf.read_text().replace('[sdl]\n', '[sdl]\nmapperfile=%s\n' % (self.out / 'mapper.txt'), 1))
        batch = self.game / 'PLAY.BAT'
        batch.write_bytes(batch.read_bytes().replace(b'@echo off\r\n', b'@echo off\r\npause\r\n', 1))

    def start(self):
        super().start()
        limit = self.clock.now() + 3
        while self.clock.now() < limit:
            time.sleep(.05)
        self.xdo('key', 'F12')
        time.sleep(.5)
        self.xdo('key', 'space')
        self.finished = threading.Event()
        self.reader = threading.Thread(target=self.sample)
        self.reader.start()

    def stop(self):
        if self.reader:
            self.finished.set()
            self.reader.join()
        super().stop()          # SIGTERM: DOSBox closes the capture file

    def sample(self):
        with open('/proc/%d/mem' % self.emulator.pid, 'rb', buffering=0) as memory, \
                (self.out / 'sound.jsonl').open('w', buffering=1) as log:
            while True:
                try:
                    base, load = locate(self.emulator.pid, memory.fileno())
                    break
                except (ValueError, OSError):
                    if self.finished.wait(.02):
                        return
            try:
                self.observe(memory, log, base, load)
            except OSError:
                pass            # the emulator is gone

    def observe(self, memory, log, base, load):
        def read(at, count):
            data = os.pread(memory.fileno(), count, base + at)
            if len(data) != count:
                raise OSError
            return data
        bank_before, before = None, None
        while not self.finished.wait(.0015):
            data = read((load + DGROUP) * 16, 0x7000)
            now = dict(ticks=longword(data, 0x6db8), ui=longword(data, 0x6dbc), game=longword(data, 0x6dc0),
                       ms=self.clock.read(self.clock.address) if self.clock.memory is not None else None)
            at = linear(data, 0x39e6)
            bank = read(at, 8).split(b'\0')[0].decode('latin-1') if 0 < at < 0xa0000 else ''
            if bank != bank_before:
                print(json.dumps(dict(now, bank=bank)), file=log)
                bank_before = bank
            driver = linear(data, STATE_SAMPLE + 0x0e)
            if not 0 < driver < 0xa0000 - 0x1300:
                continue
            image = read(driver, 0x150)
            if image[2:6] != SBDIG_HEAD:
                continue
            block = linear(image, 0x10a)
            # What plays: where, and how it begins. The next sample can start
            # between two looks, in the same buffer; the same sample again
            # is then not noticed.
            now_plays = (block, read(block, 64)) if word(image, 0x14c) == PLAYING and 0 < block < 0xa0000 else None
            if now_plays and now_plays != before:
                head = now_plays[1]
                size = int.from_bytes(head[1:4], 'little')
                row = dict(now, block=head[0], size=size)
                if head[0] == 1:
                    row.update(size=size - 2, period=256 - head[4], fnv=fnv(read(block + 6, size - 2)))
                print(json.dumps(row), file=log)
            before = now_plays


if __name__ == '__main__':
    if sys.argv[1:3] == ['--reduce', 'film'] and sys.argv[-2] == 'session':
        reduce(sys.argv[3:-2], sys.argv[-1])
        raise SystemExit(0)
    play.Session = SoundSession
    raise SystemExit(play.main())
