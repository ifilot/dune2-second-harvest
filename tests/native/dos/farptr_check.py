"""farptr.c against farptr.asm of the reference, run under the emulator.

The host's dos_memory mirrors the emulated address space: the block at DOS
segment BASE is compared with dos_memory + 16 * BASE, so results are compared
as linear addresses. Also dos_fp_seg/off/mk_fp, against _pointer_normalize.

  python3 tests/native/dos/farptr_check.py
"""
import ctypes as C
import random
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / 'tools'))
from dune2_port_emu import Machine  # noqa: E402

SOURCE = ROOT / 'src/native/dos/engine/memory/farptr.c'
BASE = 0x5000                   # free in the emulator: above the image
SIZE = 0x30000                  # up to 8000:0, the stack
START = BASE * 16


def build(directory, name, *defines):
    out = Path(directory) / name
    subprocess.run(['gcc', '-shared', '-fPIC', '-fsigned-char', '-O1', '-Wall', '-Wextra',
                    '-Werror', *defines, str(SOURCE), '-o', str(out)], check=True)
    lib = C.CDLL(str(out))
    for fn, res, args in (
            ('pointer_normalize', C.c_void_p, [C.c_void_p]),
            ('pointer_alias', C.c_void_p, [C.c_void_p]),
            ('pointer_add', C.c_void_p, [C.c_void_p, C.c_uint32]),
            ('pointer_difference', C.c_int32, [C.c_void_p, C.c_void_p]),
            ('pointer_move', None, [C.c_void_p, C.c_void_p, C.c_int32]),
            ('pointer_swap32', C.c_uint32, [C.c_uint32]),
            ('pointer_swap16', C.c_uint16, [C.c_uint16]),
            ('dos_fp_seg', C.c_uint16, [C.c_void_p]),
            ('dos_fp_off', C.c_uint16, [C.c_void_p]),
            ('dos_mk_fp', C.c_void_p, [C.c_uint16, C.c_uint16])):
        getattr(lib, fn).restype = res
        getattr(lib, fn).argtypes = args
    lib.base = C.addressof(C.c_uint8.in_dll(lib, 'dos_memory'))
    return lib


class Differs(Exception):
    pass


def same(what, dos, host):
    if dos != host:
        raise Differs('%s: DOS %r, host %r' % (what, dos, host))


def far(rng, linear):
    """A random segment:offset form of a linear address, as (off, seg)."""
    seg = rng.randint(max(0, (linear - 0xfffe + 15) // 16), linear // 16)
    return linear - 16 * seg, seg


def linear_of(pair):
    return pair[1] * 16 + pair[0]


def u32(value):
    return value & 0xffff, value >> 16 & 0xffff


def check_pointer_normalize(m, lib, rng, name='pointer_normalize'):
    cases = 0
    for linear in [START, START + 15, START + 16, START + SIZE - 1] + [
            START + rng.randrange(SIZE) for _ in range(500)]:
        dos = m.call('_' + name, *far(rng, linear))
        host = getattr(lib, name)(lib.base + linear)
        # A wrapped segment means the same place modulo 1 MB.
        same(name, (linear_of(dos) - linear) % 0x100000, 0)
        same(name, host - lib.base, linear)
        cases += 1
    return cases


def check_pointer_alias(m, lib, rng):
    cases = check_pointer_normalize(m, lib, rng, 'pointer_alias')
    for linear in [0x10, 0xffef, 0xfff0, 0x1000f]:  # the wrap below 0FFF0h
        dos = m.call('_pointer_alias', *far(rng, linear))
        same('alias', linear_of(dos) % 0x100000, linear)
        same('alias', lib.pointer_alias(lib.base + linear) - lib.base, linear)
        cases += 1
    return cases


def check_pointer_add(m, lib, rng):
    pairs = [(0, 0), (0, 1), (15, 1), (0xffff, 1), (0x10000, -1), (0x2ffff, -0x2ffff),
             (0, 0x2ffff), (5, 0xfff0)]
    for _ in range(1000):
        a = rng.randrange(SIZE)
        pairs.append((a, rng.randrange(SIZE) - a))
    for a, d in pairs:
        dos = m.call('_pointer_add', *far(rng, START + a), *u32(d & 0xffffffff))
        host = lib.pointer_add(lib.base + START + a, d & 0xffffffff)
        same('add %x %d' % (a, d), linear_of(dos), host - lib.base)
        same('add offset below 16', dos[0] < 16, True)
    return len(pairs)


def check_pointer_difference(m, lib, rng):
    pairs = [(0, 0), (0, SIZE - 1), (SIZE - 1, 0), (16, 15)]
    pairs += [(rng.randrange(SIZE), rng.randrange(SIZE)) for _ in range(1000)]
    for a, b in pairs:
        ax, dx = m.call('_pointer_difference', *far(rng, START + a), *far(rng, START + b))
        host = lib.pointer_difference(lib.base + START + a, lib.base + START + b)
        same('difference', ax | dx << 16, host & 0xffffffff)
    return len(pairs)


def check_pointer_move(m, lib, rng):
    pattern = random.Random(5).randbytes(SIZE)
    m.write(BASE, 0, pattern)
    host_block = lib.base + START
    C.memmove(host_block, pattern, SIZE)
    cases = []
    big = 0xffe0
    lengths = [0, 1, 2, 1, 3, 4, 5, 0, 1, big - 1, big, big + 1, big + 2, 2 * big, 2 * big + 1,
               2 * big + 3]
    for length in lengths:
        room = SIZE - length
        for delta in (0, 1, 2, 3, -1, -2, -3, 0x1234, -0x1235):
            s = rng.randrange(room)
            d = min(max(s + delta, 0), room - 1)
            cases.append((d, s, length))
    for _ in range(600):
        length = rng.choice([1, 2, rng.randrange(40), rng.randrange(2000)])
        s = rng.randrange(SIZE - length - 8)
        d = rng.choice([rng.randrange(SIZE - length), min(max(s + rng.randrange(-8, 9), 0),
                                                          SIZE - length - 1)])
        cases.append((d, s, length))
    for n, (d, s, length) in enumerate(cases):
        m.call('_pointer_move', *far(rng, START + d), *far(rng, START + s), *u32(length))
        lib.pointer_move(host_block + d, host_block + s, length)
        dos, host = m.read(BASE, 0, SIZE), C.string_at(host_block, SIZE)
        if dos != host:
            at = next(i for i in range(SIZE) if dos[i] != host[i])
            raise Differs('move %d (to %x from %x, %d): byte %x' % (n, d, s, length, at))
    return len(cases)


def check_pointer_swap32(m, lib, rng):
    values = [0, 1, 0xff, 0x01020304, 0xffffffff, 0x80000000]
    values += [rng.getrandbits(32) for _ in range(500)]
    for v in values:
        ax, dx = m.call('_pointer_swap32', *u32(v))
        same('swap32', ax | dx << 16, lib.pointer_swap32(v))
    return len(values)


def check_pointer_swap16(m, lib, rng):
    values = [0, 1, 0xff, 0x100, 0x1234, 0xffff] + [rng.getrandbits(16) for _ in range(500)]
    for v in values:
        same('swap16', m.call('_pointer_swap16', v)[0], lib.pointer_swap16(v))
    return len(values)


def check_dos_segment(m, lib, rng):
    """dos_fp_seg/off are the normalized form; dos_mk_fp inverts any form."""
    cases = [START, START + 1, START + 15, START + 16, 0xa0000, 0xaffff]
    cases += [rng.randrange(1, 0x100000) for _ in range(1000)]
    for linear in cases:
        off, seg = m.call('_pointer_normalize', *far(rng, linear))
        same('fp', (seg, off), (lib.dos_fp_seg(lib.base + linear),
                                lib.dos_fp_off(lib.base + linear)))
        o, s = far(rng, linear)
        same('mk_fp', lib.dos_mk_fp(s, o) - lib.base, linear)
    same('null', (lib.dos_mk_fp(0, 0), lib.dos_fp_seg(None)), (None, 0))
    return len(cases)


CHECKS = [check_pointer_normalize, check_pointer_alias, check_pointer_add,
          check_pointer_difference, check_pointer_move, check_pointer_swap32,
          check_pointer_swap16, check_dos_segment]


def main():
    failed = False
    with tempfile.TemporaryDirectory() as directory:
        lib = build(directory, 'farptr.so')
        for check in CHECKS:
            name = check.__name__[6:]
            try:
                count = check(Machine(), lib, random.Random(name))
                print('%-20s %5d cases, identical' % (name, count))
            except Differs as error:
                failed = True
                print('%-20s FAILED: %s' % (name, error))
        broken = build(directory, 'broken.so', '-DFARPTR_BREAK')
        rejected = 0
        for check in CHECKS:
            try:
                check(Machine(), broken, random.Random(check.__name__[6:]))
                failed = True
                print('rejection: %s accepted the spoiled build' % check.__name__[6:])
            except Differs:
                rejected += 1
        print('rejection: -DFARPTR_BREAK rejected by %d of %d checks' % (rejected, len(CHECKS)))
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
