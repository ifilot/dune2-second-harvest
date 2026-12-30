#!/usr/bin/env python3
"""Check of src/native/dos/game/octant.c against octant.asm.

coarse_heading is run through the original (tools/dune2_port_emu.py) and
through the C replacement on the same four words; AX must match. The table
heading_table (16 bytes) must equal the original's bytes. Cases: boundary
coordinates (0, +-1, 0x7fff, 0x8000, 0xffff, the extremes), 2000 fixed-seed
random full-range quadruples, and 3000 quadruples in -40..40, which reach
the ties of the distance test. The -DMUTATE build uses large >> 1 for the
half distance; it must be rejected.

  python3 tests/native/dos/octant_check.py
"""
import ctypes
import os
import random
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / 'tools'))
from dune2_port_emu import Machine  # noqa: E402

SRC = ROOT / 'src/native/dos/game/octant.c'
OUT = Path(os.environ.get('DUNE2_PORT_BUILD', ROOT / 'build/port/small'))
SEED = 20261228
EDGE = [0, 1, -1, 2, -2, 3, -3, 0x7fff, -0x8000, 0x8000, 0xffff, 0x7ffe, 0x8001,
        100, -100, 32767, -32768]


def build(mutate):
    OUT.mkdir(parents=True, exist_ok=True)
    so = OUT / ('octant_mutant.so' if mutate else 'octant.so')
    cmd = ['gcc', '-shared', '-fPIC', '-fsigned-char', '-O1', '-Wall', '-Wextra']
    if mutate:
        cmd.append('-DMUTATE')
    subprocess.run(cmd + ['-o', str(so), str(SRC)], check=True)
    return ctypes.CDLL(str(so))


def main():
    m = Machine()
    rng = random.Random(SEED)
    quads = [(x, y, u, v) for x in EDGE[:9] for y in EDGE[:9] for u in (0, 1, -1, 0x7fff, -0x8000)
             for v in (0, 1, -1, 0x7fff, -0x8000)]
    quads += [tuple(rng.getrandbits(16) for _ in range(4)) for _ in range(2000)]
    quads += [tuple(rng.randint(-40, 40) for _ in range(4)) for _ in range(3000)]
    ref = []
    for q in quads:
        ax, _ = m.call('_coarse_heading', *q)
        ref.append(ax & 0xffff)
    table_seg, table_off = m.symbol('_heading_table')
    table_ref = m.read(table_seg, table_off, 16)

    def check(lib):
        lib.coarse_heading.restype = ctypes.c_int16
        lib.coarse_heading.argtypes = [ctypes.c_int16] * 4
        table = (ctypes.c_uint8 * 16).in_dll(lib, 'heading_table')
        diffs = []
        for q, r in zip(quads, ref):
            got = lib.coarse_heading(*[ctypes.c_int16(w).value for w in q]) & 0xffff
            if got != r:
                diffs.append((q, r, got))
        table_ok = bytes(table) == table_ref
        return diffs, table_ok

    diffs, table_ok = check(build(False))
    print('coarse_heading: %d cases, %d differences' % (len(quads), len(diffs)))
    for q, r, got in diffs[:10]:
        print('  args %s: original AX %04x, C AX %04x' % (q, r, got))
    print('heading_table: 16 bytes, %s' % ('identical' if table_ok else 'DIFFERENT'))
    ok = not diffs and table_ok

    mdiffs, _ = check(build(True))
    print('coarse_heading (-DMUTATE): %d differences, %s' % (
        len(mdiffs), 'rejected' if mdiffs else 'NOT REJECTED'))
    ok = ok and bool(mdiffs)
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main())
