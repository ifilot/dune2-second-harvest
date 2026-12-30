#!/usr/bin/env python3
"""How loud voices are against the music, in DOSBox and in the port.

  sound_dos_record.py --mixed --times 1 --out build/dune2/sound-dos-mixed session lose
  sound_dos_level.py DIR [--program EXE]     DIR is a recording of that kind,
                                             NAME/1

The wave of such a recording has both, as DOSBox mixes them. For each spoken
sample its bytes are laid over the wave; the factor that fits best is the level
of the voice, and what is left is the FM chip. The other side is the sound
of the port for the same passage: output.c is given the writes to the FM chip
that DOSBox wrote down. A voice has the factor 1 there (mix_sample). With --program
the port also plays the session, and the wave of --wav is measured; there the
passage can have another piece of music.

Printed for each sample that is heard to its end: the factor of the voice (1: a
byte is worth 256), the level of voice and FM chip in dB below a full wave, and
how much further apart they are in the port. Needs numpy and ffmpeg."""
import argparse
import ctypes
import json
import subprocess
import sys
import tempfile
from pathlib import Path

import numpy as np

sys.dont_write_bytecode = True
HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path[:0] = [str(HERE)]
import sound_dos_fm as fm  # noqa: E402
import sound_dos_port as port  # noqa: E402
from sound_dos_wave import samples  # noqa: E402

CLOCK, PORT_RATE, DOS_RATE = 1193182, 48000, 44100
LOUD = 60                       # RMS below this is silence
SLIP, ALIKE = 600, .8           # milliseconds; correlation of the loudness


def model(data, period, rate):
    """A sample as a wave at a rate, each byte 256, with lines between."""
    values = (np.frombuffer(data, 'u1').astype(float) - 128) * 256
    x = np.arange(int(len(values) * period * rate / 1e6)) * 1e6 / period / rate
    return np.interp(x, np.arange(len(values)), values)


def place(wave, voice, low, high):
    """Where between two frames the sample fits best."""
    low, high = max(0, int(low)), min(int(high), len(wave) - len(voice))
    piece = wave[low:high + len(voice)]
    size = 1 << int(np.ceil(np.log2(len(piece) + len(voice))))
    found = np.fft.irfft(np.fft.rfft(piece, size) * np.conj(np.fft.rfft(voice, size)), size)[:high - low + 1]
    return low + int(found.argmax())


def level(wave, voice, at):
    """(factor, RMS of the voice, RMS of the rest, the rest)"""
    piece = wave[at:at + len(voice)]
    best = None
    for part in np.arange(-1, 1.01, .1):            # it can begin between two frames
        moved = np.interp(np.arange(len(voice)) + part, np.arange(len(voice)), voice)
        factor = float(piece @ moved / (moved @ moved))
        left = piece - factor * moved
        rest = float(np.sqrt(np.mean(left ** 2)))
        if best is None or rest < best[2]:
            best = factor, factor * float(np.sqrt(np.mean(voice ** 2))), rest, left
    return best


def db(value):
    return 20 * np.log10(max(value, 1e-9) / 32768)


def library(folder):
    text = '#include <stdint.h>\nuint64_t timer_clock;\nuint64_t timer_now(void) { return timer_clock; }\n'
    (folder / 'clock.c').write_text(text)
    out, vendor = folder / 'liboutput.so', ROOT / 'src/native/vendor/nuked-opl3'
    subprocess.run(['gcc', '-shared', '-fPIC', '-O2', '-I', str(vendor), str(folder / 'clock.c'),
                    str(ROOT / 'src/native/dos/sound/output.c'), str(vendor / 'opl3.c'), '-o', str(out)], check=True)
    return ctypes.CDLL(str(out))


def render(folder, registers, writes, seconds):
    """The left channel of output.c for writes [(ms, register, value)]."""
    c, result, at = library(folder), [], 0
    clock, block = ctypes.c_uint64.in_dll(c, 'timer_clock'), (ctypes.c_int16 * 2048)()
    for register, value in registers.items():
        c.output_opl(register, value)
    c.output_open()
    for ms in range(0, int(seconds * 1000), 10):
        while at < len(writes) and writes[at][0] < ms + 10:
            clock.value = int(writes[at][0] * CLOCK / 1000)
            c.output_opl(*writes[at][1:])
            at += 1
        clock.value = int((ms + 10) * CLOCK / 1000)
        c.output_mark()
        while (n := min(1024, c.output_ready())) > 0:
            c.output_render(block, n)
            result.append(np.frombuffer(block, '<i2', 2 * n)[::2].copy())
    c.output_close()
    return np.concatenate(result).astype(float)


def envelope(wave, rate, step=.01):
    n = int(rate * step)
    return np.sqrt(np.mean(wave[:len(wave) // n * n].reshape(-1, n) ** 2, 1))


def same_place(rest, alone, begin):
    """RMS of the port's FM chip where its loudness goes as that of the rest of
    DOSBox's wave, within SLIP of the frame begin; None if it nowhere does."""
    a = envelope(rest, DOS_RATE)
    best = None
    for ms in range(-SLIP, SLIP + 1, 5):
        at = begin + ms * PORT_RATE // 1000
        piece = alone[max(0, at):max(0, at) + len(a) * PORT_RATE // 100]
        if at < 0 or len(piece) < len(a) * PORT_RATE // 100:
            continue
        b = envelope(piece, PORT_RATE)
        fit = float(np.corrcoef(a, b)[0, 1]) if b.std() > 0 and a.std() > 0 else 0
        if best is None or fit > best[0]:
            best = fit, float(np.sqrt(np.mean(piece ** 2))), ms
    return best if best and best[0] > ALIKE else None


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('recording', type=Path)
    parser.add_argument('--program', type=Path)
    args = parser.parse_args()
    folder, table = args.recording, samples()
    raw = subprocess.run(['ffmpeg', '-loglevel', 'error', '-i', str(folder / 'sound.flac'), '-f', 's16le', '-'],
                         capture_output=True, check=True).stdout
    dos = np.frombuffer(raw, '<i2').astype(float)
    events = [r for r in map(json.loads, (folder / 'events.jsonl').read_text().splitlines()) if r.get('voice') == 1]
    registers, writes = fm.captures(folder)[0]
    with tempfile.TemporaryDirectory() as scratch:
        scratch = Path(scratch)
        # Where the capture of the FM chip lies in the wave: by its loudness.
        alone = render(scratch, registers, writes, writes[-1][0] / 1000 + 1)
        a, b = envelope(dos, DOS_RATE), envelope(alone, PORT_RATE)
        b = b[:6000]
        shift = place(a - a.mean(), b - b.mean(), 0, min(4000, len(a) - len(b)))
        rows, busy, guess = [], [], None
        for event, after in zip(events, events[1:] + [None]):
            name, data, period = table[event['fnv']]
            voice, length = model(data, period, DOS_RATE), len(data) * period / 1000
            # The wave begins 3 to 4 seconds after the machine.
            low, high = ((event['ms'] - (guess or 4500) + d) * DOS_RATE / 1000 for d in ((-80, 80) if guess else (-1500, 1500)))
            if (after and after['ms'] < event['ms'] + length - 5) or low + len(voice) > len(dos):
                continue                # cut by the next one
            at = place(dos, voice, low, high + len(voice))
            if guess is None:
                guess = event['ms'] - at * 1000 / DOS_RATE
            rows.append((name, at, len(voice), *level(dos, voice, at)))
        for event in events:
            begin = event['ms'] - guess
            busy.append((begin - 1100, begin + len(table[event['fnv']][1]) * event['period'] / 1000 + 100))
        print('%-13s %-29s %-9s %s' % ('', 'DOSBox: factor  voice    FM dB', 'port: FM', 'voice to music, port less DOSBox'))
        apart, skipped = [], 0
        for name, at, count, factor, loud, rest, left in rows:
            begin = int((at / DOS_RATE - shift / 100) * PORT_RATE)
            found = same_place(left, alone, begin) if rest >= LOUD else None
            if found is None:
                skipped += 1            # no music there, or the place is not certain
                continue
            apart.append(db(rest) - db(found[1]))
            print('%-13s %14.3f %6.1f %6.1f    %6.1f    %+.1f   (%.2f, %+d ms)' % (
                name, factor, db(loud), db(rest), db(found[1]), apart[-1], found[0], found[2]))
        print('%d samples left out: no music, or its place in the capture is not certain' % skipped)
        if apart:
            print('%d samples over the FM chip; voice against it in the port %+.1f dB (median) from DOSBox, %+.1f to %+.1f' % (
                len(apart), np.median(apart), min(apart), max(apart)))
        a, b = dos[int(shift * DOS_RATE / 100):], alone
        n = min(len(a) / DOS_RATE, len(b) / PORT_RATE)
        a, b = envelope(a[:int(n * DOS_RATE)], DOS_RATE, 1.), envelope(b[:int(n * PORT_RATE)], PORT_RATE, 1.)
        ratio = [db(y) - db(x) for i, (x, y) in enumerate(zip(a, b)) if x > LOUD and y > LOUD and
                 not any(low <= shift * 10 + i * 1000 <= high for low, high in busy)]
        print('FM chip alone, %d seconds: port %+.1f dB (median) from DOSBox, %+.1f to %+.1f for nine of ten' % (
            len(ratio), np.median(ratio), np.quantile(ratio, .05), np.quantile(ratio, .95)))
        if args.program:
            game(args.program, folder, table, scratch)
    return 0


def game(program, folder, table, scratch):
    """The wave that the port itself writes for the session."""
    session = json.loads((ROOT / 'tests/dune2/play_session' / (folder.parent.name + '.json')).read_text())
    rows = fm.runs(folder)[0]
    (scratch / 's').write_text(port.script(rows))
    clock = ['--clock', session['clock']] if session.get('clock') else []
    subprocess.run([str(program), '--headless', '--virtual-clock', '--script', str(scratch / 's'), '--saves',
                    str(folder / 'before1'), '--sound-log', str(scratch / 'log'), '--wav', str(scratch / 'wav'), *clock,
                    str(ROOT / 'binaries/game-v1.0')], capture_output=True, timeout=900)
    wave = np.frombuffer((scratch / 'wav').read_bytes()[44:], '<i2')[::2].astype(float)
    lines = [line.split() for line in (scratch / 'log').read_text().splitlines()]
    cut = [int(w[1]) for w in lines if w[2] in ('voice', 'stop')]
    print('the port itself, its own piece of music in a mission:')
    first = None
    for w in lines:
        if w[2] != 'voice':
            continue
        name, data, period = table[int(w[5])]
        voice, when = model(data, period, PORT_RATE), int(w[1]) / CLOCK
        if any(when < c / CLOCK < when + len(voice) / PORT_RATE - .01 for c in cut):
            continue
        low, high = ((when - 3) * PORT_RATE, (when + .1) * PORT_RATE) if first is None else (
            (when - first + d) * PORT_RATE for d in (-.01, .01))
        at = place(wave, voice, low, high)
        first = when - at / PORT_RATE if first is None else first
        f, v, r, _ = level(wave, voice, at)
        if r > LOUD:
            print('%-13s factor %.3f voice %5.1f dB, FM %5.1f dB, voice to music %+5.1f dB' % (name, f, db(v), db(r), db(v) - db(r)))


if __name__ == '__main__':
    raise SystemExit(main())
