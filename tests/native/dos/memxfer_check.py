#!/usr/bin/env python3
"""memory_copy and memory_normalize of src/native/dos against memxfer.asm
under the 8086 emulator.

  python3 tests/native/dos/memxfer_check.py"""
import ctypes
import random
import sys
from ctypes import c_uint32, c_void_p

from decode_check import NATIVE, Machine, build, differ

BASE, EXTENT = 0x90000, 0x60000        # the part of memory that is compared


def load(name, defines=()):
    lib = build(name, [NATIVE / 'engine/memory/memxfer.c'], defines)
    lib.memory_copy.argtypes = (c_void_p, c_void_p, c_uint32)
    lib.memory_normalize.argtypes = (c_void_p,)
    lib.memory_normalize.restype = c_void_p
    return lib


def check(lib, quick=False):
    m = Machine()
    rng = random.Random(0x293a)
    memory = ctypes.create_string_buffer(0x80000)
    base = ctypes.addressof(memory)
    block = rng.randbytes(EXTENT)
    copies = overlaps = 0

    def copy(label, source, target, size):
        # source, target: linear addresses in [BASE, BASE + EXTENT)
        forms = []
        for linear in (source, target):
            offset = rng.choice((linear & 15, (linear & 15) + 16 * rng.randrange(min(0xfff, (linear - BASE) // 16 + 1))))
            forms += [offset, (linear - offset) >> 4]
        ctypes.memmove(memory, block, EXTENT)
        m.write(BASE >> 4, 0, block)
        lib.memory_copy(base + source - BASE, base + target - BASE, size)
        m.call('_memory_copy', *forms, size & 0xffff, size >> 16)
        differ('%s %X -> %X, %X bytes' % (label, source, target, size),
               memory.raw[:EXTENT], m.read(BASE >> 4, 0, EXTENT))

    edges = (0, 1, 2, 3, 0x7ffe, 0x7fff, 0x8000, 0x8001, 0xffff, 0x10000, 0x10001, 0x18003, 0x20000)
    for i, size in enumerate(edges):
        for odd in (0, 1, 7, 15):
            copy('edge %d' % i, BASE + 0x100 + odd, BASE + 0x30000 + 3 * odd, size)
            copies += 1
    for i in range(20 if quick else 1000):
        size = rng.choice((rng.randrange(64), rng.randrange(0x1000), rng.randrange(0x20000 if i % 10 == 0 else 0x9000)))
        source = BASE + rng.randrange(0x100, 0x28000)
        if i & 1:
            target = BASE + 0x30000 + rng.randrange(0x10000)
            copy('random %d' % i, source, target, size)
            copies += 1
        else:
            target = source + rng.choice((-33, -2, -1, 0, 1, 2, 3, 17, rng.randint(-200, 200)))
            copy('overlap %d' % i, source, target, size)
            overlaps += 1

    # The normalizer: the same address in the original, the same pointer here.
    normalized = 0
    for i in range(20 if quick else 2000):
        segment = rng.choice((0, 0xefff, 0xf000, 0xffff, rng.randrange(0x10000)))
        offset = rng.choice((0, 15, 16, 0xffff, rng.randrange(0x10000)))
        ax, dx = m.call('_memory_normalize', offset, segment)
        if segment >= 0xf000:
            assert (ax, dx) == (offset, segment), 'token changed'
        else:
            assert (dx * 16 + ax) & 0xfffff == (segment * 16 + offset) & 0xfffff and (
                ax < 16 or segment * 16 + offset >= 0x100000), (segment, offset, dx, ax)
        pointer = base + rng.randrange(0x1000)
        assert lib.memory_normalize(pointer) == pointer, 'C moved the pointer'
        normalized += 1
    return copies, overlaps, normalized


def main():
    print('memory_copy: %d separate and %d overlapping cases equal\nmemory_normalize: %d cases, '
          'the original returns the same address, the C the same pointer' % check(load('memxfer')))
    try:
        check(load('memxfer_mutant', ['MEMXFER_CHUNK_WORDS=0x3fffu']), quick=True)
    except AssertionError:
        print('rejection: pieces of 32766 bytes are detected')
    else:
        sys.exit('rejection check FAILED: the mutant was accepted')


if __name__ == '__main__':
    main()
