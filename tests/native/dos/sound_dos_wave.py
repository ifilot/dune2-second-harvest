#!/usr/bin/env python3
"""What the Sound Blaster of DOSBox played, out of its wave capture.

  sound_dos_wave.py DIR ...     each a recording of sound_dos_record.py;
                                writes DIR/plays.json and prints it

DOSBox glides from one value of a sample to the next with a fixed step and
adds nothing, so a sample of the archives at its rate can be laid over the
wave, and where it lies the two agree within one step in 65536 or so. Found
that way are the start of every sample to a fraction of a millisecond, how
many of its values were heard, and starts that the reader of the memory cannot
see: the same sample once more while it plays. events.jsonl tells which
sample to look for and about when. In the end all that was found is taken away
from the wave; "left" has the places where something is left over.

plays.json: offset (milliseconds of the emulated clock at the start of the
wave), plays [milliseconds, name, FNV-1a, period, bytes, bytes heard, greatest
part of the wave not explained], left [milliseconds, length].
Needs numpy and ffmpeg."""
import json
import subprocess
import sys
from pathlib import Path

import numpy as np

sys.dont_write_bytecode = True
ROOT = Path(__file__).resolve().parents[3]
GAME = ROOT / 'binaries/game-v1.0'
RATE = 44100
MS = RATE / 1000


def fnv(data):
    value = 2166136261
    for byte in data:
        value = (value ^ byte) * 16777619 & 0xffffffff
    return value


def archive(path):
    data, entries, at = path.read_bytes(), [], 0
    while not entries or at < entries[0][1]:
        start = int.from_bytes(data[at:at + 4], 'little')
        if not start:
            break
        end = data.index(b'\0', at + 4)
        entries.append((data[at + 4:end].decode('latin-1'), start))
        at = end + 1
    ends = [start for _, start in entries[1:]] + [len(data)]
    return {name: data[start:end] for (name, start), end in zip(entries, ends)}


def samples():
    """FNV-1a -> (file, bytes, period in microseconds) of all VOC files."""
    found = {}
    for path in sorted(GAME.glob('*.PAK')):
        for name, voc in archive(path).items():
            at = int.from_bytes(voc[20:22], 'little') if name.endswith('.VOC') else len(voc)
            while at < len(voc) and voc[at]:
                size = int.from_bytes(voc[at + 1:at + 4], 'little')
                if voc[at] == 1:
                    data = voc[at + 6:at + 4 + size]
                    found[fnv(data)] = name, data, 256 - voc[at + 4]
                at += 4 + size
    return found


class Sample:
    def __init__(self, data, period):
        values = (np.frombuffer(data, 'u1').astype(np.int32) - 128) << 8
        self.values = np.concatenate([[0], values, [values[-1]] * 3])
        self.size = len(data)
        self.step = (((1000000 // period) << 14) // RATE) / 16384       # as the mixer rounds it
        heard = np.flatnonzero(np.abs(values) > 5 << 8)
        self.quiet = max(0, int(heard[0]) - 2) if len(heard) else 0

    def wave(self, first, count):
        x = np.maximum(0, first + np.arange(count) * self.step)
        i = np.floor(x).astype(int)
        part, i = x - i, np.clip(i, 0, self.size + 2)
        return self.values[i] + (self.values[i + 1] - self.values[i]) * part

    def find(self, wave, low, high):
        """(error, frame) of the best place for the start between two frames"""
        lead = int(self.quiet / self.step) + 1
        count = min(400, max(60, int((self.size - self.quiet) / self.step) - 2))
        low, high = max(int(low), -lead), min(int(high), len(wave) - count - lead - 2)
        best = 1e9, 0.
        for at in range(low, high, 4096):
            end = min(high, at + 4096)
            views = np.lib.stride_tricks.sliding_window_view(wave[at + lead:end + lead + count - 1], count)[:, ::4]
            for sub in (0, .25, .5, .75):
                errors = np.abs(views - self.wave((lead - sub) * self.step, count)[::4]).mean(1)
                k = int(errors.argmin())
                best = min(best, (float(errors[k]), at + k + sub))
        near = best[1] if best[0] < 1e9 else None
        best = 1e9, 0.
        for sub in np.arange(-.3, .31, .02) if near is not None else ():
            frame = int(np.floor(near + sub))
            piece = wave[frame + lead:frame + lead + count]
            if len(piece) == count:
                error = np.abs(piece - self.wave(max(0, (frame + lead - near - sub) * self.step), count)).mean()
                best = min(best, (float(error), near + sub))
        # Where a sample begins evenly, some frames look the same: take the
        # one from which the most is heard.
        error, start = best
        if error < GOOD:
            most = self.heard(wave, start)
            for slide in (n * sign / 2 for n in range(1, 21) for sign in (1, -1)):
                if most >= self.size:
                    break
                heard = self.heard(wave, best[1] + slide)
                if heard > most * 1.02 + 20:
                    most, start = heard, best[1] + slide
        return error, start

    def over(self, piece, first):
        """How far each value of the piece is from the sample, which may lie a
        frame earlier or later."""
        model = self.wave(first - self.step, len(piece) + 2)
        near = np.stack([model[:-2], model[1:-1], model[2:]])
        return np.maximum(0, np.maximum(piece - near.max(0), near.min(0) - piece) - 300)

    def heard(self, wave, start):
        """How many values of the sample lie in the wave from its start on."""
        first = int(np.ceil(start))
        piece = wave[first:first + int(self.size / self.step)]
        over = self.over(piece, (first - start) * self.step)
        over[:int(2 / self.step) + 2] = 0       # it glides from what was there before
        if len(over) < 24:
            return self.size
        bad = np.flatnonzero(np.convolve(over, np.ones(24) / 24, 'valid') > 150)
        if not len(bad):
            return self.size
        at = int(bad[0])
        while at < len(over) - 1 and over[at] == 0:
            at += 1
        return int(at * self.step)


GOOD = 1500             # a mean error below this is a find
SURE = 150              # and below this it is certain, even when only a little was heard


def walk(folder):
    raw = subprocess.run(['ffmpeg', '-loglevel', 'error', '-i', str(folder / 'sound.flac'), '-f', 's16le', '-'],
                         capture_output=True, check=True).stdout
    wave, table, cache = np.frombuffer(raw, '<i2').astype(np.int32), samples(), {}
    events = [row for row in map(json.loads, (folder / 'events.jsonl').read_text().splitlines()) if row.get('voice') == 1]
    if not events:
        return dict(offset=None, plays=[], left=[])

    def sample(key):
        if key not in cache:
            cache[key] = Sample(*table[key][1:])
        return cache[key]
    # The first one that is not all silence tells how the two clocks lie.
    first = next(row for row in events if sample(row['fnv']).quiet < sample(row['fnv']).size / 2)
    error, frame = sample(first['fnv']).find(wave, (first['ms'] - 9000) * MS, (first['ms'] - 1000) * MS)
    if error > GOOD:
        raise ValueError('%s: the first sample is not in the wave' % folder)
    offset, plays = first['ms'] - frame / MS, []
    for i, row in enumerate(events):
        voice = sample(row['fnv'])
        at = (row['ms'] - offset) * MS
        after = (events[i + 1]['ms'] - offset) * MS if i + 1 < len(events) else len(wave)
        error, start = voice.find(wave, at - 60 * MS, at + 60 * MS)
        if error < GOOD and voice.heard(wave, start) < 40 < voice.size:
            again = voice.find(wave, start + 5, start + 30 * MS)
            if again[0] < GOOD and voice.heard(wave, again[1]) > 100:
                error, start = again
        while error < GOOD:
            heard = voice.heard(wave, start)
            plays.append([start, row['fnv'], heard, error])
            end = start + heard / voice.step
            if heard >= voice.size or end > after - 60 * MS and end >= after:
                break
            error, again = voice.find(wave, end - 60, end + 200)
            if again < start + 5 or again >= after:
                break
            start = again
        else:
            if not plays or plays[-1][1] != row['fnv']:
                plays.append([at, row['fnv'], 0, error])
    plays = [row for row in plays if row[2] >= 40 or row[3] < SURE or row[2] >= sample(row[1]).size]
    # Two at the same moment: the end of a sample was taken for its start.
    plays.sort()
    plays = [row for i, row in enumerate(plays) if not any(
        other is not row and abs(other[0] - row[0]) < 5 and other[2] > row[2] for other in plays[max(0, i - 2):i + 3])]
    # Take it away again. What is left over is some other sample that the
    # reader has missed: try all, until nothing more is found.
    tried = set()
    while True:
        plays.sort()
        left = remains(wave, plays, sample)
        places = [a for a, b in left if a not in tried and b - a > 4 * MS]
        if not places:
            break
        tried.add(places[0])
        best = GOOD, 0., 0, 0
        for key in table:
            voice = sample(key)
            at = places[0] - voice.quiet / voice.step
            error, start = voice.find(wave, at - 3 * MS, at + 3 * MS)
            if error < min(best[0], SURE):
                heard = voice.heard(wave, start)
                if heard >= 40:
                    best = error, start, key, heard
        if best[2]:
            plays.append([best[1], best[2], best[3], best[0]])
    left = [[round(float(a / MS + offset), 1), round(float(b - a) / MS, 1)] for a, b in left if b - a > 1.5 * MS]
    return dict(offset=round(offset, 2), left=left, plays=[
        [round(float(start) / MS + offset, 2), table[key][0], key, table[key][2], sample(key).size, heard, round(error)]
        for start, key, heard, error in plays])


def remains(wave, plays, sample):
    """[[first, last]] of the frames that the plays do not explain"""
    rest = wave.astype(float)
    for start, key, heard, error in plays:
        voice = sample(key)
        begin = max(0, int(np.ceil(start)))
        count = min(int(heard / voice.step), len(rest) - begin)
        if count > 0:
            rest[begin:begin + count] = voice.over(wave[begin:begin + count], (begin - start) * voice.step)
    left = []
    for at in np.flatnonzero(np.abs(rest) > 1000):
        if left and at - left[-1][1] < 2 * MS:
            left[-1][1] = int(at)
        else:
            left.append([int(at), int(at)])
    return left


def reduce(folder):
    found = walk(Path(folder))
    text = json.dumps(found).replace('], [', '],\n[')
    (Path(folder) / 'plays.json').write_text(text + '\n')
    return found


if __name__ == '__main__':
    for name in sys.argv[1:]:
        result = reduce(name)
        print(name, 'offset', result['offset'], len(result['plays']), 'plays; left over:', result['left'])
        for row in result['plays']:
            print('%10.2f %-13s %4d us %6d of %6d  %d' % (row[0], row[1], row[3], row[5], row[4], row[6]))
