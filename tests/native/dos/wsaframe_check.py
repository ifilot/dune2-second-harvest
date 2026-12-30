#!/usr/bin/env python3
"""wsa_frame_placement of src/native/dos against wsaframe.asm under the 8086
emulator: the 64 KiB of the page are compared after each call.

  python3 tests/native/dos/wsaframe_check.py"""
import ctypes
import random
import struct
import sys
from ctypes import c_int16, c_uint16, c_void_p
from pathlib import Path

from decode_check import NATIVE, Machine, assets, build, differ, members

STUBS = Path(__file__).with_name('wsaframe_stubs.c')
MEMORY = Path(__file__).with_name('decode_stubs.c')     # dos_memory, dos_mk_fp
PICTURE, PAGE, PRIORITY, COVER = 0xa000, 0xb000, 0xc000, 0xd000


def load(name, defines=()):
    lib = build(name, [NATIVE / 'scenes/wsaframe.c', STUBS, MEMORY], defines)
    lib.wsa_frame_placement.argtypes = (c_int16, c_int16, c_uint16, c_uint16, c_uint16, c_uint16,
                                        c_uint16, c_uint16, c_uint16)
    lib.stub_setup.argtypes = (c_void_p, ctypes.c_uint, c_void_p, ctypes.c_uint, c_uint16, c_uint16)
    return lib


def pictures():
    """(width, height, pixels): the first difference of animations."""
    out = []
    for _name, body in members('WSA'):
        frames, width, height = struct.unpack_from('<3H', body)
        first, end = struct.unpack_from('<2I', body, 8)
        if not first:
            continue
        pixels = bytearray(width * height)
        assets.apply_xor_delta(pixels, assets.decode_lcw(body[first:end], 0x10000)[0])
        out.append((width, height, bytes(pixels)))
    return out


class Frame:
    def __init__(self, lib):
        self.m, self.lib = m, lib = Machine(), lib
        seg, off = m.symbol('_page_row_offsets')
        rows_off, rows_seg = m.word(seg, off), m.word(seg, off + 2)
        # 200 rows, the end of the page and what follows the table.
        rows = m.read(rows_seg, rows_off, 0x2000)
        assert struct.unpack_from('<201H', rows) == tuple(320 * y for y in range(201))
        self.page = ctypes.create_string_buffer(0x10000)
        base = ctypes.addressof((ctypes.c_char * 0x110000).in_dll(lib, 'dos_memory'))
        self.picture, self.priority, self.cover = (
            (ctypes.c_char * 0x10000).from_address(base + 16 * seg) for seg in (PICTURE, PRIORITY, COVER))
        self.windows = (ctypes.c_uint8 * 0x10000).in_dll(lib, 'screen_windows')
        real = m.read(*m.symbol('_screen_windows'), 21 * 16)
        self.real = [struct.unpack_from('<8H', real, 16 * i) for i in range(21)]
        self.rows = ctypes.create_string_buffer(rows)
        self.drawn = 0

    def run(self, label, x, y, width, height, window, flags, pixels, threshold, record,
            page, priority, cover, at=0, number=0, limit=20_000_000):
        m, lib = self.m, self.lib
        block = (bytes(at) + pixels).ljust(0x10000, b'\x11')
        for buffer, segment, data in ((self.picture, PICTURE, block), (self.page, PAGE, page),
                                      (self.priority, PRIORITY, priority), (self.cover, COVER, cover)):
            ctypes.memmove(buffer, data, 0x10000)
            m.write(segment, 0, data)
        entry = struct.pack('<8H', *[v & 0xffff for v in record])
        ctypes.memmove(ctypes.addressof(self.windows) + 16 * window, entry, 16)
        seg, off = m.symbol('_screen_windows')
        m.write(seg, off + 16 * window, entry)
        # Slots go in pairs; the even one of the selected page is drawn on.
        m.set_word(*m.symbol('_page_selected'), number)
        seg, off = m.symbol('_page_segments')
        m.set_word(seg, off + 2 * (number & 14), PAGE)
        c_int16.in_dll(lib, 'page_selected').value = number
        lib.stub_setup(self.rows, 0x1000, self.page, number & 14, PRIORITY, COVER)
        m.set_word(*m.symbol('_raster_lookup_a'), PRIORITY)
        m.set_word(*m.symbol('_raster_lookup_b'), COVER)
        lib.wsa_frame_placement(x, y, width, height, window, flags,
                                at, PICTURE, threshold)
        m.call('_wsa_frame_placement', x & 0xffff, y & 0xffff, width, height, window, flags,
               at, PICTURE, threshold, limit=limit)
        got = self.page.raw
        differ(label, got, m.read(PAGE, 0, 0x10000))
        self.drawn += got != page


def check(lib, frames, quick=False):
    d = Frame(lib)
    rng = random.Random(0x271b)
    page, priority, cover = (rng.randbytes(0x10000) for _ in range(3))
    modes = [0, 0, 0, 0]
    for i in range(80 if quick else 2000):
        width, height, pixels = rng.choice(frames) if i & 1 else (
            rng.randint(1, 320), rng.randint(1, 200), None)
        pixels = pixels or bytes(b if b & 3 else 0 for b in rng.randbytes(width * height))
        window = rng.randrange(21)
        if rng.random() < 0.5:
            record = d.real[window]
        else:
            columns, rows = rng.randint(0, 40), rng.randint(0, 200)
            record = (rng.randint(0, 40 - columns), rng.randint(0, 200 - rows), columns, rows,
                      0, 0, 0, 0)
        left, top = 8 * record[0], record[1]
        right, bottom = left + 8 * record[2], top + record[3]
        # Around the edges. Not wholly left of the window: see below.
        x = rng.choice((left, left - 1, right - width, right - 1, right, left - width + 1,
                        rng.randint(left - width + 1, max(right + 20, left - width + 1))))
        x = max(x, left - width + 1)
        y = rng.choice((top, top - 1, top - height, top - height + 1, bottom - 1, bottom,
                        rng.randint(top - height - 5, bottom + 5), -300))
        flags = rng.randrange(4) | rng.choice((0, 0, 0x100, 0xfffc))
        d.run('case %d: %dx%d at %d,%d window %s flags %X' % (i, width, height, x, y, record[:4], flags),
              x, y, width, height, window, flags, pixels, rng.choice((0, 1, 0x7f, 0x80, 0xff, 0x105,
              rng.randrange(256))), record, page, priority, cover,
              at=rng.choice((0, rng.randrange(1, 16))), number=rng.randrange(16))
        modes[flags & 3] += 1
    # The defect: a picture wholly left of the window, and a height of 0.
    record = (5, 10, 20, 100, 0, 0, 0, 0)
    edge = 0
    pixels = rng.randbytes(0x8000)
    for flags in range(4):
        for x, width in ((30, 10), (20, 10), (0, 39)):
            d.run('left %d flags %d' % (x, flags), x, 20, width, 2, 0, flags, pixels, 0x40, record,
                  page, priority, cover, limit=200_000_000)
            edge += 1
    d.run('height 0', 50, 20, 3, 0, 0, 0, pixels, 0, record, page, priority, cover,
          limit=200_000_000)
    return modes, edge + 1, d.drawn


def main():
    frames = pictures()
    modes, edge, drawn = check(load('wsaframe'), frames)
    print('wsa_frame_placement: %d cases equal (mode 0: %d, 1: %d, 2: %d, 3: %d; %d pictures of '
          'the game), %d of the defect and height 0; %d calls changed the page' % (
              sum(modes), *modes, len(frames), edge, drawn))
    try:
        check(load('wsaframe_mutant', ['WSAFRAME_SCREEN_WIDTH=321']), frames, quick=True)
    except AssertionError:
        print('rejection: rows 321 bytes apart are detected')
    else:
        sys.exit('rejection check FAILED: the mutant was accepted')


if __name__ == '__main__':
    main()
