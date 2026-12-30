#!/usr/bin/env python3
"""The routines of src/native/dos/scenes/delta.c against delta.asm under
the 8086 emulator.

  python3 tests/native/dos/delta_check.py"""
import ctypes
import random
import struct
import sys
from pathlib import Path
from ctypes import c_int16, c_uint16, c_void_p

from decode_check import DST, NATIVE, SRC, Machine, assets, build, differ, members

STUBS = Path(__file__).with_name('decode_stubs.c')


def load(name, defines=()):
    lib = build(name, [NATIVE / 'scenes/delta.c', STUBS], defines)
    lib.wsa_delta_xor.argtypes = (c_void_p, c_void_p)
    lib.wsa_delta_page.argtypes = (c_void_p, c_void_p, c_uint16, c_int16)
    lib.memory_swap.argtypes = (c_uint16,) * 5
    lib.memory_move.argtypes = (c_uint16,) * 4
    return lib


class Delta:
    def __init__(self, lib):
        self.m, self.lib = Machine(), lib
        # The library's dos_memory stands for the emulator's: the same
        # segments, so the same pointers.
        memory = (ctypes.c_char * 0x110000).in_dll(lib, 'dos_memory')
        self.base = ctypes.addressof(memory)
        self.src = (ctypes.c_char * 0x30000).from_address(self.base + SRC * 16)
        self.dst = (ctypes.c_char * 0x30000).from_address(self.base + DST * 16)

    def run(self, label, stream, memory, off, width=None, copy=0, source_at=0):
        """width None: wsa_delta_xor. memory is the content of the
        destination segment, the block starts at off in it."""
        m = self.m
        source = bytes(source_at) + stream
        extent = 0x10000 + (off & ~15) + 16
        fill = memory + bytes(extent - len(memory))
        ctypes.memmove(self.src, source, len(source))
        ctypes.memmove(self.dst, fill, extent)
        m.write(SRC, 0, source)
        m.write(DST, 0, fill)
        at = ctypes.addressof(self.dst) + off
        stream_at = ctypes.addressof(self.src) + source_at
        if width is None:
            self.lib.wsa_delta_xor(at, stream_at)
            m.call('_wsa_delta_xor', off, DST, source_at, SRC)
        else:
            self.lib.wsa_delta_page(at, stream_at, width, copy)
            m.call('_wsa_delta_page', off, DST, source_at, SRC, width, copy & 0xffff)
        differ(label, self.dst.raw[:extent], m.read(DST, 0, extent))
        return self.dst.raw[off:extent]

    def segments(self, label, rng, first, second):
        ctypes.memmove(self.src, first, len(first))
        ctypes.memmove(self.dst, second, len(second))
        self.m.write(SRC, 0, first)
        self.m.write(DST, 0, second)

    def compare(self, label, extent):
        differ(label, self.src.raw[:extent], self.m.read(SRC, 0, extent))
        differ(label, self.dst.raw[:extent], self.m.read(DST, 0, extent))

    def swap(self, label, rng, quick=False):
        first_off = rng.choice((0, 0xfff0, 0xffff, rng.randrange(0x10000)))
        second_off = rng.choice((0, 0xfffe, rng.randrange(0x10000)))
        count = rng.choice((0, 1, 2, 0xffff, rng.randrange(3000)))
        if quick:
            count = 100
        second = SRC if rng.random() < 0.4 else DST     # one segment: overlap
        if second == SRC:
            second_off = (first_off + rng.randint(-20, 20)) & 0xffff
        self.segments(label, rng, rng.randbytes(0x10000), rng.randbytes(0x10000))
        self.lib.memory_swap(SRC, first_off, second, second_off, count)
        self.m.call('_memory_swap', SRC, first_off, second, second_off, count)
        self.compare(label, 0x10000)

    def move(self, label, rng):
        # A normalized pointer reaches 15 bytes past 64 KiB.
        source = rng.choice((0, 1, 15, 16, 0xfff1, 0xffff, rng.randrange(0x10000)))
        target = rng.choice(((source + rng.randint(-30, 30)) & 0xffff, rng.randrange(0x10000)))
        count = rng.choice((0, 1, 2, 17, 0xffff, rng.randrange(2000)))
        self.segments(label, rng, rng.randbytes(0x10), rng.randbytes(0x10010))
        self.lib.memory_move(DST, source, target, count)
        self.m.call('_memory_move', DST, source, target, count)
        self.compare(label, 0x10010)


def random_stream(rng, pieces):
    out = bytearray()
    for _ in range(pieces):
        kind = rng.choice(('literal', 'repeat', 'skip', 'longskip', 'longliteral', 'longrepeat'))
        if kind == 'literal':
            n = rng.randint(1, 127)
            out += bytes((n,)) + rng.randbytes(n)
        elif kind == 'repeat':
            out += bytes((0, rng.randint(1, 255), rng.randrange(256)))
        elif kind == 'skip':
            out.append(rng.randint(0x81, 0xff))
        elif kind == 'longskip':
            out += struct.pack('<BH', 0x80, rng.choice((1, 320, rng.randint(1, 3000), 0x7fff)))
        elif kind == 'longliteral':
            n = rng.randint(1, 700)
            out += struct.pack('<BH', 0x80, 0x8000 + n) + rng.randbytes(n)
        else:
            out += struct.pack('<BHB', 0x80, 0xc000 + rng.randint(1, 2000), rng.randrange(256))
    return bytes(out) + b'\x80\0\0'


def check(lib, quick=False):
    d = Delta(lib)
    rng = random.Random(0x290d)
    n = dict(files=0, frames=0, linear=0, page=0, wrap=0, move=0, swap=0)

    # Real data: every frame of every animation, one on the other, as a
    # run of bytes and as rows on a page.
    for name, body in members('WSA'):
        frames, width, height = struct.unpack_from('<3H', body)
        offsets = struct.unpack_from('<%dI' % (frames + 2), body, 8)
        memory = bytes(width * height)
        page = bytes(64000)
        x = (320 - width) // 2
        for i in range(frames + 1):
            if not (offsets[i] and offsets[i + 1]):
                continue
            delta = assets.decode_lcw(body[offsets[i]:offsets[i + 1]], 0x10000)[0]
            label = '%s frame %d' % (name, i)
            memory = d.run(label, delta, memory, 0)[:width * height]
            copy = 1 if i == 0 else 0
            page = (bytes(x) + d.run(label + ' page', delta, page[x:], 0, width, copy))[:64000]
            n['frames'] += 1
        n['files'] += 1
        if quick:
            break

    for i in range(20 if quick else 700):
        stream = random_stream(rng, rng.randint(0, 40))
        off = rng.randrange(64)
        memory = rng.randbytes(0x8000)
        if i & 1:
            d.run('linear %d' % i, stream, memory, off, source_at=rng.randrange(32))
            n['linear'] += 1
        else:
            width = rng.choice((1, 2, 64, 184, 304, 320, 321, rng.randint(1, 320)))
            d.run('page %d' % i, stream, memory, off, width, rng.choice((0, 1, -1, 256)),
                  source_at=rng.randrange(32))
            n['page'] += 1
    # Counts of 0 (65536 times) and skips past 64 KiB.
    skips = struct.pack('<BH', 0x80, 0x7fff) * 3
    for label, stream in (('repeat 0', b'\x00\x00\x5a'),
                          ('long repeat 0', b'\x80\x00\xc0\xa5'),
                          # 65536 literals wrap the source to offset 3, where the
                          # end command stands.
                          ('long literal 0', b'\x80\x00\x80\x80\x00\x00' + rng.randbytes(0xfff0)),
                          ('skips', skips + b'\x05abcde'),
                          ('skip in rows', b'\x80\x00\x40\x80\x00\x40\x03xyz')):
        stream += b'\x80\0\0'
        d.run(label, stream, rng.randbytes(0x10000), 16)
        d.run(label + ' rows', stream, rng.randbytes(0x10000), 0, 100, 0)
        d.run(label + ' copy', stream, rng.randbytes(0x10000), 32, 7, 1)
        n['wrap'] += 3
    for i in range(20 if quick else 1000):
        d.move('move %d' % i, rng)
        n['move'] += 1
        d.swap('swap %d' % i, rng, quick)
        n['swap'] += 1
    return n


def main():
    n = check(load('delta'))
    print('wsa_delta_xor: %(frames)d frames of %(files)d WSA files, %(linear)d random streams, equal' % n)
    print('wsa_delta_page: the same %(frames)d frames, %(page)d random streams, equal' % n)
    print('65536-counts and 64 KiB wraps (both decoders): %(wrap)d cases equal' % n)
    print('memory_move: %(move)d cases equal' % n)
    print('memory_swap: %(swap)d cases equal' % n)
    try:
        check(load('delta_mutant', ['DELTA_ROW_BYTES=319']), quick=True)
    except AssertionError:
        print('rejection: rows 319 bytes apart are detected')
    else:
        sys.exit('rejection check FAILED: the mutant was accepted')


if __name__ == '__main__':
    main()
