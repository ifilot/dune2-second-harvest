#!/usr/bin/env python3
"""Check of src/native/dos/engine/memory/swap.c against swap.asm.

long_swap_bytes and long_swap_words return a long (DX:AX in the original);
word_swap_bytes returns a word (AX). Each is run through the original
(tools/dune2_port_emu.py) and the C replacement on the same inputs and the
results must be equal. Cases: boundary values (0, 1, 0x7fff, 0x8000, 0xffff,
the byte patterns of each lane, negative longs), 2000 fixed-seed random
values per routine. The -DMUTATE build of long_swap_bytes (one mask
changed) must be rejected.

  python3 tests/native/dos/swap_check.py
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

SRC = ROOT / 'src/native/dos/engine/memory/swap.c'
OUT = Path(os.environ.get('DUNE2_PORT_BUILD', ROOT / 'build/port/small'))
SEED = 20261228
LONG_EDGE = [0, 1, 0x7fff, 0x8000, 0xffff, 0x10000, 0x7fffffff, 0x80000000, 0xffffffff,
             0xff, 0xff00, 0xff0000, 0xff000000, 0x01020304, 0xfedcba98, 0x00010000,
             0xffff0000, 0x0000ffff, 0x80000001]
WORD_EDGE = [0, 1, 0x7fff, 0x8000, 0xffff, 0xff, 0xff00, 0x0100, 0x00ff, 0x1234]


def build(mutate):
    OUT.mkdir(parents=True, exist_ok=True)
    so = OUT / ('swap_mutant.so' if mutate else 'swap.so')
    cmd = ['gcc', '-shared', '-fPIC', '-fsigned-char', '-O1', '-Wall', '-Wextra']
    if mutate:
        cmd.append('-DMUTATE')
    subprocess.run(cmd + ['-o', str(so), str(SRC)], check=True)
    return ctypes.CDLL(str(so))


def main():
    m = Machine()
    rng = random.Random(SEED)
    longs = LONG_EDGE + [rng.getrandbits(32) for _ in range(2000)]
    words = WORD_EDGE + [rng.getrandbits(16) for _ in range(2000)]

    def original_long(name, value):
        ax, dx = m.call(name, value & 0xffff, value >> 16)
        return (dx << 16) | ax

    ref_bytes = [original_long('_long_swap_bytes', v) for v in longs]
    ref_words = [original_long('_long_swap_words', v) for v in longs]
    ref_word = [m.call('_word_swap_bytes', v)[0] for v in words]

    def check(lib):
        lib.long_swap_bytes.restype = ctypes.c_uint32
        lib.long_swap_bytes.argtypes = [ctypes.c_uint32]
        lib.long_swap_words.restype = ctypes.c_int32
        lib.long_swap_words.argtypes = [ctypes.c_int32]
        lib.word_swap_bytes.restype = ctypes.c_uint16
        lib.word_swap_bytes.argtypes = [ctypes.c_uint16]
        result = {}
        result['long_swap_bytes'] = [
            (v, r, lib.long_swap_bytes(v)) for v, r in zip(longs, ref_bytes)
            if lib.long_swap_bytes(v) != r]
        result['long_swap_words'] = [
            (v, r, lib.long_swap_words(ctypes.c_int32(v).value) & 0xffffffff)
            for v, r in zip(longs, ref_words)
            if (lib.long_swap_words(ctypes.c_int32(v).value) & 0xffffffff) != r]
        result['word_swap_bytes'] = [
            (v, r, lib.word_swap_bytes(v)) for v, r in zip(words, ref_word)
            if lib.word_swap_bytes(v) != r]
        return result

    counts = {'long_swap_bytes': len(longs), 'long_swap_words': len(longs),
              'word_swap_bytes': len(words)}
    diffs = check(build(False))
    ok = True
    for name in ('long_swap_bytes', 'word_swap_bytes', 'long_swap_words'):
        print('%s: %d cases, %d differences' % (name, counts[name], len(diffs[name])))
        for v, r, got in diffs[name][:5]:
            print('  input %x: original %x, C %x' % (v, r, got))
        ok = ok and not diffs[name]

    mutant = check(build(True))
    n = len(mutant['long_swap_bytes'])
    print('long_swap_bytes (-DMUTATE): %d differences, %s' % (
        n, 'rejected' if n else 'NOT REJECTED'))
    ok = ok and n > 0
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main())
