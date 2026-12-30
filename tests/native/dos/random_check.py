#!/usr/bin/env python3
"""Check of src/native/dos/engine/time/random.c against random.asm.

Each state is run once through the original (tools/dune2_port_emu.py) and
once through the C replacement, from the same four bytes; the return value
(AX) and the whole long random_generator_state (byte 3 included) must match
after each call. Cases: boundary states, 2000 fixed-seed random states and
one chain of 5000 consecutive calls. The replacement built with -DMUTATE
(the cmc left out) must be rejected.

  python3 tests/native/dos/random_check.py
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

SRC = ROOT / 'src/native/dos/engine/time/random.c'
OUT = Path(os.environ.get('DUNE2_PORT_BUILD', ROOT / 'build/port/small'))
SEED = 20261228
BOUNDARY = [0, 1, 2, 0x7fff, 0x8000, 0xffff, 0x7fffffff, 0x80000000, 0xffffffff,
            0xfffffffe, 0xffffff, 0x1000000, 0x12349876, 0x80808080, 0xffff8000,
            0xffffff80, 0x00010000, 0x00008000]


def build(mutate):
    OUT.mkdir(parents=True, exist_ok=True)
    so = OUT / ('random_mutant.so' if mutate else 'random.so')
    cmd = ['gcc', '-shared', '-fPIC', '-fsigned-char', '-O1', '-Wall', '-Wextra']
    if mutate:
        cmd.append('-DMUTATE')
    subprocess.run(cmd + ['-o', str(so), str(SRC)], check=True)
    return ctypes.CDLL(str(so))


def reference(m, starts):
    seg, off = m.symbol('_random_generator_state')
    out = []
    for start in starts:
        m.write(seg, off, start.to_bytes(4, 'little'))
        ax, _ = m.call('_random_next')
        out.append((start, ax, m.read(seg, off, 4)))
    return out


def compare(lib, cases):
    state = ctypes.c_int32.in_dll(lib, 'random_generator_state')
    lib.random_next.restype = ctypes.c_uint16
    diffs = []
    for start, ref_ax, ref_state in cases:
        state.value = ctypes.c_int32(start).value
        ax = lib.random_next()
        got = (state.value & 0xffffffff).to_bytes(4, 'little')
        if ax != ref_ax or got != ref_state:
            diffs.append((start, ref_ax, ax, ref_state.hex(), got.hex()))
    return diffs


def main():
    m = Machine()
    rng = random.Random(SEED)
    starts = BOUNDARY + [rng.getrandbits(32) for _ in range(2000)]
    cases = reference(m, starts)
    # The chain: each call starts from the state the previous one left.
    seg, off = m.symbol('_random_generator_state')
    chain, state = [], SEED
    for _ in range(5000):
        m.write(seg, off, state.to_bytes(4, 'little'))
        ax, _ = m.call('_random_next')
        nxt = m.read(seg, off, 4)
        chain.append((state, ax, nxt))
        state = int.from_bytes(nxt, 'little')
    cases += chain

    diffs = compare(build(False), cases)
    print('random_next: %d cases, %d differences' % (len(cases), len(diffs)))
    for d in diffs[:10]:
        print('  state %08x: original AX %04x, C AX %04x, state %s vs %s' % (d[0], d[1], d[2], d[3], d[4]))
    ok = not diffs

    mutant = compare(build(True), cases)
    print('random_next (-DMUTATE): %d differences, %s' % (
        len(mutant), 'rejected' if mutant else 'NOT REJECTED'))
    ok = ok and bool(mutant)
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main())
