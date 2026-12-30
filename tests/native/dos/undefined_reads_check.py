#!/usr/bin/env python3
"""The values that reads past an array, or through a null pointer, get in the
DOS program (adaptations U6..U13, P4..P12, D3, D7): taken from the reference file, loaded by
the emulator, and from its instructions."""
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / 'tools'))
import dune2_reference  # noqa: E402
from dune2_port_emu import LOAD, Machine  # noqa: E402

bad = []


def check(what, ok):
    print('%-78s %s' % (what, 'ok' if ok else 'FAIL'))
    if not ok:
        bad.append(what)


def preload(byte):
    machine = Machine()
    machine.write(0, 0, bytes([byte, 0x01, 0x00, 0x10]))
    ax, dx = machine.call('_file_preload_size', 0xFFFF, 0xFFFF, limit=30_000_000)
    return dx << 16 | ax


def main():
    m = Machine()
    data = Path(dune2_reference.reference_file(dune2_reference.DEFAULT)).read_bytes()
    header = struct.unpack_from('<H', data, 8)[0] * 16

    # U6
    check('C0 sets vector 0 to CS:0174 (mov ax,2500h; mov dx,cs; ...; mov dx,174h)',
          bytes.fromhex('b800258cca8edaba7401cd21') in data[header:header + 0x300])
    seg, off = m.symbol('_file_catalogue')
    rows, total = 0, 0
    while m.word(seg, off + rows * 19) or m.word(seg, off + rows * 19 + 2):
        row = off + rows * 19
        size = m.word(seg, row + 4) | m.word(seg, row + 6) << 16
        if m.read(seg, row + 18, 1)[0] & (0x02 | 0x04) and size:
            total += size + 16
        rows += 1
    with_74, with_0 = preload(0x74), preload(0)
    check('file_preload_size: %d with byte 74h, %d with 0, sum of %d rows %d'
          % (with_74, with_0, rows, total), with_74 == with_0 == total)

    # U7: in the overlay of credits.c (image 3D89) the file offset is the address
    code = data[header + 0x3D89 * 16:header + 0x3D89 * 16 + 0xDD6]
    check('credits_play: `mov di,ax` at 083Bh, DI then only pushed, call of the scroll',
          code[0x833:0x83E] == bytes.fromhex('9a0402280183c4068bf8b8')
          and code[0x859:0x85A] == b'\x57' and code[0xA52:0xA56] == bytes.fromhex('0ee8aaf5'))
    check('credits_scroll: sub sp,19Ch; push si; push di; end read at [bp-1A7h]+8',
          code[3:9] == bytes.fromhex('81ec9c015657')
          and code[0x3FE:0x405] == bytes.fromhex('8d9659fe83c208'))
    # U8
    check('DS:12CF is the colour string, then "IBM.PAL"',
          m.read(m.dgroup, 0x12CF, 20) == b'\0\0\x0c' + bytes(9) + b'IBM.PAL\0')
    # U9
    check('DS:3368 (house_info[-2].voice_letter) holds 0110h', m.word(m.dgroup, 0x3368) == 0x110)
    # P4
    check('DS:3386 (house_info[-1].voice_letter) holds 700', m.word(m.dgroup, 0x3386) == 700)
    # P9: row -1 of the structure types, from its place in memory
    seg, off = m.symbol('_structure_types')
    row = seg * 16 + (off - 0x60 & 0xFFFF) - m.dgroup * 16
    pack = (ROOT / 'binaries/game-v1.0/ENGLISH.PAK').read_bytes()
    starts, at = [], 0
    while struct.unpack_from('<I', pack, at)[0]:
        end = pack.index(b'\0', at + 4)
        starts.append((struct.unpack_from('<I', pack, at)[0], pack[at + 4:end]))
        at = end + 1
    longest = 0
    for (first, name), (last, _) in zip(starts, starts[1:] + [(len(pack), b'')]):
        if name in (b'DUNE.ENG', b'MESSAGE.ENG'):
            table = struct.unpack_from('<%dH' % (struct.unpack_from('<H', pack, first)[0] // 2), pack, first)
            longest = max(longest, *(b - a for a, b in zip(table, table[1:] + (last - first,))))
    check('structure_types[-1] is DS:%04X, in dialog_text (DS:7EB2..81B1) %d bytes behind any text of %d'
          % (row, row - 0x7EB2 - longest, longest), 0x7EB2 + longest <= row <= 0x81B2 - 0x60)
    # P12: the bit sets behind tile_dirty
    sets = [m.symbol('_' + name)[1] for name in ('tile_dirty', 'minimap_pending', 'tile_outlined', 'tile_selected')]
    check('tile_dirty and the three sets behind it lie at %s, 512 bytes each' % ' '.join('%04X' % at for at in sets),
          sets == [0x86BF + 512 * i for i in range(4)] and len({m.symbol('_tile_dirty')[0]} | {m.dgroup}) == 1)
    # D3: a unit of a house without a record; the pool lies in unused memory
    m = Machine()
    pools = 0x9000
    for index, name in enumerate(('_house_pool', '_unit_pool')):
        seg, off = m.symbol(name)
        m.write(seg, off, struct.pack('<HH', 0, pools + index * 0x100))
    m.write(pools, 0, bytes(0x4000))
    m.write(0, 0, bytes(0x60))
    ax, dx = m.call('_unit_allocate', 0xFFFF, 25, 3)      # a sandworm of the Fremen
    vectors = m.read(0, 0, 0x60)
    check('unit_allocate counts the sandworm of a null house at 0000:0006: %04X:%04X' % (dx, ax),
          dx == pools + 0x100 and vectors == bytes(6) + b'\1' + bytes(0x59))
    ax, dx = m.call('_unit_allocate', 0xFFFF, 4, 3)       # troopers are refused at 1 of 0
    check('unit_allocate gives no other unit to a null house: %04X:%04X' % (dx, ax), ax == dx == 0)
    m = Machine()
    # U10
    rows27 = [m.word(0x2BB5 + LOAD, i * 90 + 0x2D) for i in range(27, 32)]
    check('build_priority of the rows 27..31: %s' % rows27, rows27 == [0] * 5)
    # U11
    base = m.symbol('_layout_neighbors')[1]
    check('the word behind layout_neighbors (layout_sizes) is 1',
          m.symbol('_layout_sizes')[1] == base + 7 * 32 and m.word(m.dgroup, base + 7 * 32) == 1)
    # U12: label_text of the type rows 1.. (rows of 60h bytes)
    seg, off = 0x2B3D + LOAD, 0x000A
    labels = [m.word(seg, off + i * 0x60) for i in range(1, 19)]
    check('label_text of the type rows 1..18: %d..%d, above 10' % (min(labels), max(labels)), min(labels) > 10)
    # U13
    seg, off = m.symbol('_sprites')
    check('the doubleword behind sprites[353] is 0',
          m.read(seg, off + 354 * 4, 4) == bytes(4))
    print('%d failed' % len(bad))
    sys.exit(1 if bad else 0)


if __name__ == '__main__':
    main()
