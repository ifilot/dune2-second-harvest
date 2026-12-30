"""The port against a recording of sound_dos_record.py, game against game
(part of sound_dos_check.py).

play() gives the program the input of the recording at the same clock ticks,
the files that were there and the date; it writes a sound log. What chance
decides differs then as it does between two recordings: the piece of music of
a mission, and the battle. So the parts are compared that can be equal:

  pieces, compare   each piece of music, from its start to the next: what the
                    registers of every channel of the FM chip hold after each
                    interrupt, 72 a second
  plays, words      the samples: which, how many of their bytes, how long
                    after the one before
  rules             which sample took the place of which"""
import json
import re
import shutil
import subprocess
from pathlib import Path

from sound_dos_fm import Driver, runs
from sound_reference import channel

ROOT = Path(__file__).resolve().parents[3]
CLOCK, INTERRUPT = 1193182, 16572       # of the timer, a second and an interrupt
SPOKEN = 19                             # the least priority of a word (audio.c)
MUSIC, FADE = 9, 1                      # the first byte of a piece of music; the sequence that fades it out


def script(rows):
    """The input of one run of the program as a script of the port."""
    lines, before, put = [], None, None
    for row in rows:
        if row.get('input') == 'mouse':
            x, y, buttons = row['place']
            if before:
                lines.append('tick %d' % row['ticks'])
                if buttons != before[2] and (x, y) != before[:2]:
                    lines.append('mouse %d %d %d' % (*before[:2], buttons))
                lines.append('mouse %d %d %d' % (x, y, buttons))
            before = x, y, buttons
        elif row.get('input') == 'keys':
            if put is not None:
                codes = bytes.fromhex(row['scans'])
                lines.append('tick %d' % row['ticks'])
                lines.append('scan ' + ' '.join('%02x' % codes[(put + i) % 16] for i in range((row['put'] - put) % 16)))
            put = row['put']
    return '\n'.join(lines) + '\nexit 90\n'


def play(program, recording, out):
    """[sound log of each run]. Where the battle went another way the input no
    longer ends the program; it is stopped 90 seconds after the last (3)."""
    recording, out, logs = Path(recording), Path(out), []
    session = json.loads((ROOT / 'tests/dune2/play_session' / (recording.parent.name + '.json')).read_text())
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    for number, rows in enumerate(runs(recording), 1):
        text, saves, log = out / ('run%d.script' % number), out / ('saves%d' % number), out / ('run%d.sound' % number)
        text.write_text(script(rows))
        shutil.copytree(recording / ('before%d' % number), saves)
        clock = ['--clock', session['clock']] if session.get('clock') else []
        done = subprocess.run([str(program), '--headless', '--virtual-clock', '--script', str(text), '--saves', str(saves),
                               '--sound-log', str(log), *clock, str(ROOT / 'binaries/game-v1.0')],
                              capture_output=True, text=True, timeout=600)
        if done.returncode not in (0, 3):
            raise ValueError('%s: the program ends with %d\n%s' % (recording, done.returncode, (done.stdout + done.stderr)[-800:]))
        logs.append(log)
    return logs


class Log:
    """What the port logged: starts [(interrupt, bank, sequence, first four
    bytes)], stream [(interrupt, register, value)], voices [[ms, FNV-1a,
    period, bytes, bytes heard]]."""

    def __init__(self, path, files):
        self.starts, self.stream, self.voices, held, end = [], [], [], {}, None
        view = object.__new__(Driver)
        view.files = files
        for line in Path(path).read_text().splitlines():
            _, time, kind, *rest = line.split()
            time = int(time)
            if kind == 'opl':
                register, value = int(rest[0], 16), int(rest[1], 16)
                if held.get(register, 0) != value:
                    held[register] = value
                    self.stream.append((time // INTERRUPT, register, value))
            elif kind == 'play' and rest[0] != '-':
                bank = rest[0].upper()
                number = files[bank][int(rest[1])]
                if number != 255 and first_byte(files, bank, number) <= MUSIC:
                    self.starts.append((time // INTERRUPT + 1, bank, number, view.scaled(bank, number, int(rest[2]))))
            elif kind in ('voice', 'stop'):
                now = time * 1000 / CLOCK
                if self.voices and self.voices[-1][4] is None:
                    self.voices[-1][4] = now - self.voices[-1][0]
                if kind == 'voice':
                    self.voices.append([now, int(rest[2]), int(rest[1]), int(rest[0]), None])
        for voice in self.voices:       # its time or, with a tick to spare, all of it
            heard = voice[3] if voice[4] is None else round(voice[4] * 1000 / voice[2])
            voice[4] = voice[3] if heard > voice[3] - 2000 / voice[2] else heard


def first_byte(files, bank, number):
    data = files[bank]
    return data[120 + int.from_bytes(data[120 + 2 * number:122 + 2 * number], 'little')]


def pieces(starts, stream, files):
    """[(bank, sequence), interrupts, effects [(interrupt, sequence, first
    bytes)], {interrupt: [(register, value)]}] of each piece of music."""
    result = []
    starts = [row for row in starts if row[0] is not None and row[1]]
    kinds = [number and first_byte(files, bank, number) for _, bank, number, _ in starts]
    for i, (begin, bank, number, _) in enumerate(starts):
        if kinds[i] != MUSIC:
            continue
        j = next((j for j in range(i + 1, len(starts)) if kinds[j] in (0, MUSIC)), None)
        # driver_remove silences the chip at the end of the program.
        end = starts[j][0] if j else max([begin] + [row[0] for row in stream]) - 1
        writes = {}
        for tick, register, value in stream:
            if begin <= tick < end:
                writes.setdefault(tick - begin, []).append((register, value))
        result.append(((bank, number), max(0, end - begin),
                       [(row[0] - begin, row[2], None if isinstance(row[3], list) else row[3])
                        for row in starts[i + 1:j]], writes))
    return result


def compare(ours, theirs):
    """dict: length compared; order: the first interrupt in which not the same
    writes came in the same order; channels {channel: first interrupt after
    which its registers differ}; effect: the first interrupt in which not the
    same effect was started. The first interrupt has fewer writes when a
    register already had the value, so its writes are not compared."""
    length = min(ours[1], theirs[1])
    order = next((k for k in range(1, length) if ours[3].get(k) != theirs[3].get(k)), length)
    a, b, channels = {}, {}, {}
    for k in range(length):
        changed = ours[3].get(k, []) + theirs[3].get(k, [])
        a.update(ours[3].get(k, ()))
        b.update(theirs[3].get(k, ()))
        for register in {register for register, _ in changed}:
            # What only one has set so far can have been there before, and an
            # effect of before can still sound (channels 6 to 8).
            if a.get(register) != b.get(register) and (k or register in a and register in b and channel(register) < 6):
                channels.setdefault(channel(register), k)
    effect = length
    rows = [[row for row in piece[2] if row[0] < length] for piece in (ours, theirs)]
    for i in range(max(map(len, rows))):
        x, y = (row[i] if i < len(row) else None for row in rows)
        if x is None or y is None or x[:2] != y[:2] or x[2] and y[2] and bytes(x[2]) != bytes(y[2]):
            effect = min(row[0] for row in (x, y) if row)
            break
    return dict(length=length, order=order, channels=channels, effect=effect,
                writes=sum(map(len, theirs[3].values())))


def heard(recording, count):
    """The samples that DOSBox played, for each run: [ms, FNV-1a, period,
    bytes, bytes heard]"""
    found = json.loads((Path(recording) / 'plays.json').read_text())
    begins = [rows[0]['ms'] for rows in runs(recording)] + [1 << 60]
    return [[[ms, key, period, size, much] for ms, _, key, period, size, much, _ in found['plays']
             if (begins[i] if i else 0) <= ms < begins[i + 1]] for i in range(count)]


def end_of(voice):
    return voice[0] + voice[4] * voice[2] / 1000


def words(voices):
    """The pauses in milliseconds after samples that were heard to their end,
    when the next came within 60: the words of a message."""
    pauses = [b[0] - end_of(a) for a, b in zip(voices, voices[1:]) if a[4] >= a[3]]
    return [pause for pause in pauses if pause < 60]


def priorities(names):
    """FNV-1a -> the greatest priority that the table in audio.c gives a
    sample with these bytes (two files are the same)."""
    text, result = (ROOT / 'src/dune2/sound/audio.c').read_text(), {}
    rows = [(name.lstrip('+-/?'), int(level)) for name, level in re.findall(r'\{"([^"]*\.VOC)", (\d+)\}', text)]
    for key, name in names:
        level = [p for row, p in rows if row == name] or [
            p for row, p in rows if row[0] == '%' and re.fullmatch('[A-Z]' + re.escape(row[2:]), name)]
        if level:
            result[key] = max(result.get(key, 0), *level)
    return result


def rules(voices, level):
    """Counts of what ended each sample. A message can be ended by the program
    (VOICE_SILENCE), and then anything may follow: silenced; an effect cannot."""
    count = dict(whole=0, equal=0, higher=0, lower=0, silenced=0, stopped=0)
    for a, b in zip(voices, voices[1:] + [None]):
        if a[4] >= a[3]:
            count['whole'] += 1
        elif b is None or b[0] - end_of(a) > 12:
            count['stopped'] += 1
        else:
            x, y = level[a[1]], level[b[1]]
            count['equal' if x == y else 'higher' if y > x else 'silenced' if x >= SPOKEN else 'lower'] += 1
    return count
