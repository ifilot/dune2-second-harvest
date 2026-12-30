#!/usr/bin/env python3
"""Check of the adaptation D2: region_cycle of ui/stratmap.c.

  python3 tests/native/lower/region_cycle_check.py

The original copies 12 bytes from region_colors + 3 * region_phase, which
with a phase above 0 runs on into region_colors2, the array that follows
it in DGROUP. D2 copies the same bytes in two parts. The function of the
original program ([3303:12EB], in an overlay) runs in the emulator; the
text of the function is taken from src/dune2/ui/stratmap.c, D2 is applied
to it, and it is compiled for the host. Compared for every phase and for
random contents of the two arrays: the 768 bytes of the palette,
region_phase and region_next. palette_transfer, which only shows the
palette, returns at once on both sides.

  - in the original's image region_colors2 lies 12 bytes behind
    region_colors;
  - rejection: the unchanged text with 4 bytes between the two arrays, as
    the host's linker has them, gives another palette.
"""
import ctypes
import json
import os
import random
import struct
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / 'tools'))
from dune2_port_emu_overlay import OverlayMachine  # noqa: E402

OUT = Path(os.environ.get('DUNE2_PORT_BUILD', ROOT / 'build/port/region_cycle'))
SEED = 20261228

HARNESS = '''
#include <stdint.h>
#include <string.h>
#define far
#define int int16_t
#define long int32_t
#define CYCLE_FIRST 251
#define CYCLE_COLORS 4
%(arrays)s
long region_next, clock_ui_ticks;
int region_phase;
unsigned char palette[768], *palette_active = palette;
static void palette_transfer(unsigned char *colors, int first, int last) { (void)colors; (void)first; (void)last; }
%(function)s
'''
JOINED = '''struct { unsigned char one[12], two[12]; } colors;
#define region_colors colors.one
#define region_colors2 colors.two'''
APART = JOINED.replace('one[12], two[12]', 'one[12], gap[4], two[12]')


def build(name, text, arrays):
    OUT.mkdir(parents=True, exist_ok=True)
    source = OUT / (name + '.c')
    source.write_text(HARNESS % {'arrays': arrays, 'function': text})
    library = OUT / (name + '.so')
    subprocess.run(['gcc', '-shared', '-fPIC', '-O1', '-fsigned-char', '-w', str(source), '-o', str(library)],
                   check=True)
    return ctypes.CDLL(str(library))


def main():
    lines = (ROOT / 'src/dune2/ui/stratmap.c').read_bytes().decode('latin-1').replace('\r\n', '\n').split('\n')
    start = lines.index('void far region_cycle(void)')
    end = lines.index('}', start)
    entry, = (e for e in json.loads((ROOT / 'src/native/dos/adaptations.json').read_text())['adaptations']
              if e.get('id') == 'D2')
    assert start < entry['first_line'] - 1 <= entry['last_line'] - 1 < end, 'D2 is not in region_cycle'
    changed = list(lines)
    changed[entry['first_line'] - 1:entry['last_line']] = entry['replacement']
    grown = len(entry['replacement']) - (entry['last_line'] - entry['first_line'] + 1)
    original = '\n'.join(lines[start:end + 1])
    adapted = '\n'.join(changed[start:end + 1 + grown])

    m = OverlayMachine()
    function = m.symbol('_region_cycle')
    assert m.read(*function, 3) == b'\x55\x8b\xec', 'no function at %04X:%04X' % function
    one, two = m.symbol('_region_colors'), m.symbol('_region_colors2')
    assert one[0] == two[0] and two[1] == one[1] + 12, 'region_colors2 does not follow region_colors'
    print('the original: region_colors at DGROUP:%04X, region_colors2 at DGROUP:%04X, 12 bytes on' % (one[1], two[1]))
    m.write(*m.symbol('_palette_transfer'), b'\xcb')        # retf: the emulated machine has no VGA
    buffer = m.alloc(48)
    active, phase = m.symbol('_palette_active'), m.symbol('_region_phase')
    upcoming, clock = m.symbol('_region_next'), m.symbol('_clock_ui_ticks')
    m.write(*active, struct.pack('<HH', 0, buffer))

    def in_original(before, due, now, colors, palette):
        m.set_word(*phase, before)
        m.write(*upcoming, struct.pack('<l', due))
        m.write(*clock, struct.pack('<l', now))
        m.write(*one, colors)
        m.write(buffer, 0, palette)
        m.call(function)
        return (m.read(buffer, 0, 768), m.word(*phase), struct.unpack('<l', m.read(*upcoming, 4))[0])

    def in_c(lib, gap, before, due, now, colors, palette):
        data = colors[:12] + gap + colors[12:]
        ctypes.memmove(ctypes.addressof(ctypes.c_char.in_dll(lib, 'colors')), data, len(data))
        ctypes.memmove(ctypes.addressof(ctypes.c_char.in_dll(lib, 'palette')), palette, 768)
        ctypes.c_int16.in_dll(lib, 'region_phase').value = before
        ctypes.c_int32.in_dll(lib, 'region_next').value = due
        ctypes.c_int32.in_dll(lib, 'clock_ui_ticks').value = now
        lib.region_cycle()
        return (bytes((ctypes.c_uint8 * 768).in_dll(lib, 'palette')), ctypes.c_uint16.in_dll(lib, 'region_phase').value,
                ctypes.c_int32.in_dll(lib, 'region_next').value)

    good = build('adapted', adapted, JOINED)
    bad = build('apart', original, APART)
    rng = random.Random(SEED)
    cases = rejected = 0
    for before in range(4):
        for due, now in ((0, 100), (100, 100), (101, 100), (-5, 0), (70000, 70001)):
            for _ in range(25):
                colors = bytes(rng.randrange(256) for _ in range(24))
                palette = bytes(rng.randrange(256) for _ in range(768))
                want = in_original(before, due, now, colors, palette)
                got = in_c(good, b'', before, due, now, colors, palette)
                assert got == want, ('phase %d, due %d at %d' % (before, due, now), got[1:], want[1:])
                rejected += in_c(bad, bytes(4), before, due, now, colors, palette) != want
                cases += 1
    print('region_cycle: %d cases, palette, phase and next tick equal the original' % cases)
    assert rejected, 'the arrays apart are not noticed'
    print('PASS: D2; the unchanged text with 4 bytes between the arrays differs in %d of the cases' % rejected)


if __name__ == '__main__':
    main()
