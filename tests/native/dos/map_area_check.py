#!/usr/bin/env python3
"""Check of the adaptation S1: map_area of game/map.c names area_offsets.

  python3 tests/native/dos/map_area_check.py

The original reaches area_offsets through unit_wobble_offsets, the array in
front of it. The function (row 198 of the overlays, [32CC:057B]) runs in the
emulator with a far callback that notes the tiles it is given. The text of the
function is taken from src/dune2/game/map.c, S1 is applied to it, and it is
compiled for the host with the five position functions it calls. Compared for
each case: the tiles in their order, tile_dirty and tile_updates.

  - the 32 rows that map_area can take equal area_offsets, read from the
    image at the address of the original's expression;
  - all sizes 0..40 at each place inside a tile (1/16 steps along the
    diagonal and both axes), the edges of the map, random positions;
  - rejection: the unchanged text with a gap between the two arrays, as a
    host linker may leave one, gives other tiles."""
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

OUT = Path(os.environ.get('DUNE2_PORT_BUILD', ROOT / 'build/port/map_area'))
SEED = 20261228
OFFSET = 0x57b
CONTEXT = 0x12345678

# far callback(context, tile): stores the tile in its own segment and counts.
#   push bp; mov bp,sp; push bx; mov bx,cs:[100h]; mov ax,[bp+10];
#   mov cs:[bx+102h],ax; add word cs:[100h],2; pop bx; pop bp; retf
CALLBACK = bytes.fromhex('55 8bec 53 2e8b1e0001 8b460a 2e89870201 2e8306000102 5b 5d cb')

HARNESS = '''
#include <stdint.h>
#include <string.h>
typedef uint32_t Position;
#define far
#define register
#define int int16_t
#define MAP_SIDE 64
typedef void (*TileVisit)(void *context, int tile);
%(arrays)s
#define AREA_POINTS ((Position (*)[8])unit_wobble_offsets)
Position tile_half_span[33];
uint8_t tile_dirty[512];
int tile_updates, visited[64], visits;
#define position_tile_x(p) ((uint16_t)(((p) >> 8) & 63))
#define position_tile_y(p) ((uint16_t)(((p) >> 24) & 63))
#define position_on_map(p) (!((p) & 0xc000c000u))
#define position_tile(p) ((uint16_t)(position_tile_y(p) << 6 | position_tile_x(p)))
#define tile_pack(x, y) ((uint16_t)(((y) << 6) | (x)))
#define position_add(a, b) ((((a) + ((b) & 0xffffu)) & 0xffffu) | (((a) & 0xffff0000u) + ((b) & 0xffff0000u)))
%(function)s
static void note(void *context, int tile) { visited[visits++] = tile; }
void run(int extent, Position position)
{
    memset(tile_dirty, 0, sizeof tile_dirty);
    tile_updates = visits = 0;
    map_area(extent, position, 0, note);
}
'''
JOINED = '''struct { int16_t wobble[8][2]; Position area[33][8]; } tables;
#define unit_wobble_offsets tables.wobble
#define area_offsets tables.area'''
APART = JOINED.replace('Position area', 'char gap[64]; Position area')


def build(name, text, arrays):
    OUT.mkdir(parents=True, exist_ok=True)
    source = OUT / (name + '.c')
    source.write_text(HARNESS % {'arrays': arrays, 'function': text})
    library = OUT / (name + '.so')
    subprocess.run(['gcc', '-shared', '-fPIC', '-O1', '-fsigned-char', '-w', str(source), '-o', str(library)],
                   check=True)
    lib = ctypes.CDLL(str(library))
    lib.run.argtypes = (ctypes.c_int16, ctypes.c_uint32)
    lib.run.restype = None
    return lib


def main():
    lines = (ROOT / 'src/dune2/game/map.c').read_bytes().decode('latin-1').replace('\r\n', '\n').split('\n')
    start = next(i for i, line in enumerate(lines)
                 if line.startswith('static void far map_area(') and not lines[i + 1].rstrip().endswith(';'))
    end = lines.index('}', start)
    entry, = (e for e in json.loads((ROOT / 'src/native/dos/adaptations.json').read_text())['adaptations']
              if e['id'] == 'S1')
    assert start < entry['first_line'] - 1 == entry['last_line'] - 1 < end, 'S1 is not in map_area'
    changed = list(lines)
    changed[entry['first_line'] - 1:entry['last_line']] = entry['replacement']
    original = '\n'.join(lines[start:end + 1])
    adapted = '\n'.join(changed[start:end + len(entry['replacement'])])

    m = OverlayMachine()
    row = next(o for o in m.overlays.values() if o.code_seg == m.symbol('_Map_Anim_Redraw_Handler')[0])
    function = (row.code_seg, OFFSET)
    assert m.read(*function, 3) == b'\x55\x8b\xec', 'no function at row %d +%04X' % (row.row, OFFSET)
    wobble, area = m.symbol('_unit_wobble_offsets'), m.symbol('_area_offsets')
    assert wobble[0] == area[0]
    for size in range(32):
        assert m.read(wobble[0], wobble[1] + 32 * (size + 1), 32) == m.read(area[0], area[1] + 32 * size, 32), size
    print('row %d: rows 1..32 behind unit_wobble_offsets are rows 0..31 of area_offsets' % row.row)

    tables = m.read(*wobble, 32) + m.read(*area, 33 * 32)
    spans = m.read(*m.symbol('_tile_half_span'), 33 * 4)
    good = build('adapted', adapted, JOINED)
    bad = build('apart', original, APART)
    for lib, gap in ((good, b''), (bad, bytes(64))):
        data = tables[:32] + gap + tables[32:]
        ctypes.memmove(ctypes.addressof(ctypes.c_char.in_dll(lib, 'tables')), data, len(data))
        ctypes.memmove(ctypes.addressof(ctypes.c_char.in_dll(lib, 'tile_half_span')), spans, len(spans))

    back = m.alloc(64)
    m.write(back, 0, CALLBACK)
    dirty, updates = m.symbol('_tile_dirty'), m.symbol('_tile_updates')

    def in_original(extent, position):
        m.set_word(back, 0x100, 0)
        m.write(*dirty, bytes(512))
        m.set_word(*updates, 0)
        m.call(function, extent, position & 0xffff, position >> 16, CONTEXT & 0xffff, CONTEXT >> 16, 0, back)
        count = m.word(back, 0x100) // 2
        return (struct.unpack('<%dH' % count, m.read(back, 0x102, 2 * count)), m.word(*updates),
                bytes(m.read(*dirty, 512)))

    def in_c(lib, extent, position):
        lib.run(extent, position)
        count = ctypes.c_int16.in_dll(lib, 'visits').value
        tiles = (ctypes.c_uint16 * 64).in_dll(lib, 'visited')
        return (tuple(tiles[:count]), ctypes.c_uint16.in_dll(lib, 'tile_updates').value,
                bytes((ctypes.c_uint8 * 512).in_dll(lib, 'tile_dirty')))

    rng = random.Random(SEED)
    places = [(x << 4, y << 4) for i in range(16) for x, y in ((i, i), (i, 8), (8, i))]
    positions = [((20 << 8) + x) | ((31 << 8) + y) << 16 for x, y in places]
    edges = (0, 1, 0x80, 0xff, 0x3f00, 0x3f80, 0x3fff)
    positions += [x | y << 16 for x in edges for y in edges]
    cases = [(extent, position) for extent in range(41) for position in positions]
    cases += [(rng.randrange(41), rng.randrange(0x4000) | rng.randrange(0x4000) << 16) for _ in range(2000)]
    tiles = rejected = 0
    for case in cases:
        want = in_original(*case)
        got = in_c(good, *case)
        assert got == want, ('extent %d position %08X' % case, got[:2], want[:2])
        tiles += len(want[0])
        rejected += in_c(bad, *case) != want
    print('map_area: %d cases, %d tiles, equal the original' % (len(cases), tiles))
    assert rejected, 'the arrays apart are not noticed'
    print('PASS: S1; the unchanged text with a gap between the arrays differs in %d of the cases' % rejected)


if __name__ == '__main__':
    main()
