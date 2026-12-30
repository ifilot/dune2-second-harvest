#!/usr/bin/env python3
"""The sound of the running game, against recordings of the original.

  python3 tests/native/dos/sound_check.py

Builds the translated game as program_check.py does and plays two scripts on
the virtual clock with --sound-log, which writes down each event that reaches
the sound output: every write to the FM chip and every sample with its bytes.

  film     160 seconds without input: logos and introduction
  session  Escape, House Atreides, the Mentat, briefing, mission 1, a trike
           ordered away; the waits are chosen so that the clicks come at about
           the clock ticks they had in the recording

Each is played twice and has to give the same log. What DOSBox recorded is in
sound_reference.json (sound_reference.py tells how); compared with it:

  film     channels 0..7 of the FM chip: the same writes in the same order, and
           on the music's channels 0..5 at the same time after the first
           note, within TOLERANCE milliseconds; channel 8, which has the
           effects, all but a few writes; the samples, their length, rate and
           bytes, in order and within TICKS of the clock
  session  all writes together, from the title into the briefing, and the
           samples in order

NOT compared: the music of a mission (chosen at random, from the time of the
clicks), the balance and the sound of the chip itself (sounddrv_output_check.py)
and a sample that follows itself without a pause, which the recorder misses.

Rejection: a changed register value, a write left out and a changed sample are
noticed. The game is also played with the thread of the sound device on the
null device of OpenAL, and --wav has to give a file that is not silent."""
import json
import os
import shutil
import struct
import subprocess
import sys
from pathlib import Path

sys.dont_write_bytecode = True
import program_check as program  # noqa: E402
from sound_reference import MARK, channel, fnv, marks  # noqa: E402

HERE = Path(__file__).resolve().parent
WORK = program.WORK
TOLERANCE = 15          # milliseconds; the DOS clock of a capture has 1, a tick is 16.7
EFFECTS = 500           # the same for channels 6 and 7: the program loads samples between
TICKS = 40              # of 60 a second: loading takes no time in the port
PLAIN = ('--headless', '--virtual-clock')
FILM = 'wait 160\nquit\n'
SESSION = """wait 13.2\nkey Escape\nwait 1.85\nclick 125 154\nwait 15.4\nclick 61 85\nwait 9.5
click 61 150\nwait 0.5\nclick 61 150\nwait 0.5\nclick 61 150\nwait 0.5\nclick 61 150\nwait 0.5
click 184 179\nwait 9.8\nclick 61 150\nwait 0.5\nclick 61 150\nwait 0.5\nclick 61 150\nwait 0.5
click 61 150\nwait 5\nclick 200 181\nwait 5.3\nclick 276 101\nwait 3.5\nclick 152 159\nwait 3\nkey m
wait 2\nclick 120 150\nwait 8\nquit\n"""


def play(exe, name, script, *options, **environment):
    place = WORK / ('sound-' + name)
    shutil.rmtree(place, ignore_errors=True)
    place.mkdir(parents=True)
    (place / 'script.txt').write_text(script)
    shutil.copytree(program.GAME, place / 'game')
    done = subprocess.run([exe, '--headless', '--script', 'script.txt', '--saves', 'saves', *options, 'game'],
                          cwd=place, capture_output=True, text=True, timeout=900,
                          env=dict(os.environ, **environment))
    if done.returncode:
        sys.exit('FAIL: %s ends with %d\n%s' % (name, done.returncode, (done.stdout + done.stderr)[-1500:]))
    return place


class Log:
    """A sound log, with the FM writes as a capture of DOSBox has them that
    began with the registers of start."""

    def __init__(self, text, start):
        self.voices, self.writes, self.music = [], [], []
        held, first = {int(k): v for k, v in start.items()}, None
        for line in text.splitlines():
            ticks, time_, kind, *rest = line.split()
            ticks, now = int(ticks), int(time_) * 1000 / 1193182
            if kind == 'voice':
                self.voices.append([ticks, *map(int, rest)])
            elif kind == 'play':
                self.music.append((ticks, rest[0], int(rest[1]), int(rest[2])))
            elif kind == 'opl':
                register, value = int(rest[0], 16), int(rest[1], 16)
                if first is None:
                    if not (0xb0 <= register <= 0xb8 and value & 32):
                        continue
                    first = now
                elif held.get(register, 0) == value:
                    continue
                held[register] = value
                self.writes.append((now - first, register, value))


def same_writes(what, ours, theirs, whole, tolerance):
    """ours: writes of the port; theirs: marks of DOS. With whole the port has
    to end first and all its writes have to be there. Returns the count."""
    ours = marks(ours)
    equal = 0
    while equal < min(len(ours), len(theirs)) and ours[equal][:2] == theirs[equal][:2]:
        equal += 1
    if whole and equal < len(ours):
        raise ValueError('%s: the writes differ between %d and %d' % (what, equal * MARK, equal * MARK + MARK))
    late = max(abs(a[2] - b[2]) for a, b in zip(ours[:equal], theirs)) if equal else 0
    if late > tolerance:
        raise ValueError('%s: %d ms from the recording' % (what, late))
    return equal * MARK, late


def longest(a, b):
    """The length of the longest common subsequence."""
    row = [0] * (len(b) + 1)
    for x in a:
        before = 0
        for j, y in enumerate(b, 1):
            before, row[j] = row[j], before + 1 if x == y else max(row[j], row[j - 1])
    return row[-1]


def same_voices(what, ours, theirs, end, ticks):
    """Every sample of DOS up to the tick end is in ours, in order; what ours
    has besides repeats the one before. Returns (count, repeats, offsets)."""
    at, repeats, offsets = 0, 0, []
    theirs = [v for v in theirs if v[0] <= end]
    for voice in theirs:
        while at < len(ours) and ours[at][1:] != voice[1:]:
            if not at or ours[at][1:] != ours[at - 1][1:]:
                raise ValueError('%s: the sample at tick %d is not in the recording' % (what, ours[at][0]))
            at, repeats = at + 1, repeats + 1
        if at == len(ours):
            raise ValueError('%s: the sample of tick %d is missing' % (what, voice[0]))
        offsets.append(voice[0] - ours[at][0])
        at += 1
    if ticks and max(map(abs, offsets)) > ticks:
        raise ValueError('%s: a sample is %d ticks from the recording' % (what, max(map(abs, offsets))))
    for voice in ours[at:]:
        if voice[1:] != ours[at - 1][1:]:
            raise ValueError('%s: the sample at tick %d is not in the recording' % (what, voice[0]))
        repeats += 1
    return len(theirs), repeats, offsets


def film(text, reference, say=print):
    log = Log(text, reference['start'])
    parts = [[w for w in log.writes if channel(w[1]) == c] for c in range(9)]
    rows = [same_writes('channel %d' % c, parts[c], reference['channels'][c], True, TOLERANCE if c < 6 else EFFECTS)
            for c in range(8)]
    say('film: channels 0..5 of the FM chip, %d writes, the same; at most %d ms from the recording' % (
        sum(r[0] for r in rows[:6]), max(r[1] for r in rows[:6])))
    say('film: channels 6 and 7, with effects, %d writes, the same; at most %d ms' % (
        sum(r[0] for r in rows[6:]), max(r[1] for r in rows[6:])))
    ours = [fnv(bytes((v, r))) & 0xffff for _, r, v in parts[8]]
    common = longest(ours, reference['effects'])
    say('film: channel 8, %d of %d writes in the same order' % (common, len(ours)))
    if common < len(ours) - 10:
        raise ValueError('channel 8: too many other writes')
    count, repeats, offsets = same_voices('film', log.voices, reference['voices'], 160 * 60, TICKS)
    say('film: %d samples, the same; %d to %d ticks later in the recording; the port repeats %d of them at once' % (
        count, min(offsets), max(offsets), repeats))
    return log


def session(text, reference, say=print):
    log = Log(text, reference['start'])
    count, late = same_writes('session', log.writes, reference['marks'], False, 1500)
    if count < 1300:
        raise ValueError('session: only %d writes as in the recording' % count)
    say('session: the first %d writes to the FM chip the same, %.0f s from the title into the briefing; '
        'at most %d ms from the recording' % (count, log.writes[count - 1][0] / 1000, late))
    count, repeats, _ = same_voices('session', log.voices, reference['voices'][:3], 1 << 30, 0)
    say('session: %d samples, the same: the Mentat, the trike and the finished slab' % count)
    say('session: music ' + ', '.join('%s %d at tick %d' % (name.split('.')[0], number, ticks)
                                      for ticks, name, number, volume in log.music if volume and number != 53))
    return log


def rejected(what, test, text, reference):
    try:
        test(text, reference, lambda _: None)
    except ValueError as error:
        print('rejected: %s (%s)' % (what, error))
    else:
        program.check(False, what + ' is not noticed')


def main():
    if not (program.GAME / 'DUNE.PAK').is_file():
        print('NOT RUN: no game files in %s' % program.GAME)
        return 77
    reference = json.loads((HERE / 'sound_reference.json').read_text())
    tree = program.adaptations.prepare(program.adaptations.translator())
    program.adaptations.check_translation(tree, program.adaptations.config())
    exe = program.build(tree, 'plain', 'OFF')
    texts = {}
    for name, script, test in (('film', FILM, film), ('session', SESSION, session)):
        logs = [(play(exe, name + str(i), script, *PLAIN, '--sound-log', 'sound.log') / 'sound.log').read_text()
                for i in (1, 2)]
        program.check(logs[0] == logs[1], name + ': two runs differ')
        print('%s: two runs give the same %d events' % (name, len(logs[0].splitlines())))
        texts[name] = logs[0]
        try:
            test(logs[0], reference[name])
        except ValueError as error:
            program.check(False, str(error))

    lines = texts['film'].splitlines()
    middle = next(i for i in range(len(lines) // 2, len(lines)) if ' opl A0 ' in lines[i])
    other = lines[middle][:-2] + '%02X' % (int(lines[middle][-2:], 16) ^ 1)
    rejected('another register value', film, '\n'.join(lines[:middle] + [other] + lines[middle + 1:]), reference['film'])
    rejected('a write left out', film, '\n'.join(lines[:middle] + lines[middle + 1:]), reference['film'])
    voices = [i for i, line in enumerate(lines) if ' voice ' in line]
    rejected('a sample left out', film, '\n'.join(lines[:voices[3]] + lines[voices[3] + 1:]), reference['film'])

    place = play(exe, 'wav', 'wait 14\nquit\n', *PLAIN, '--wav', 'title.wav')
    data = (place / 'title.wav').read_bytes()
    samples = struct.unpack('<%dh' % ((len(data) - 44) // 2), data[44:])
    program.check(13 < len(samples) / 96000 < 15 and max(samples) > 1000, 'the WAV file is short or silent')
    print('%s: %.1f s, largest value %d' % (place / 'title.wav', len(samples) / 96000, max(samples)))

    # The clock of the host and the thread of the device, but no sound.
    place = play(exe, 'null', 'wait 12\nquit\n', '--sound-log', 'sound.log', ALSOFT_DRIVERS='null')
    log = Log((place / 'sound.log').read_text(), reference['film']['start'])
    program.check(len(log.writes) > 100, 'nothing reaches the null device')
    print('null device of OpenAL, clock of the host: %d writes to the FM chip in 12 s' % len(log.writes))
    if program.failures:
        return 1
    print('PASS: the sound of the running game as recorded from the original')
    return 0


if __name__ == '__main__':
    sys.exit(main())
