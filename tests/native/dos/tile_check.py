#!/usr/bin/env python3
"""Check of src/native/dos/replace/game/tile.c against tile.c's asm functions.

The fifteen functions of src/dune2/game/tile.c that contain inline assembly
are called through the original (tools/dune2_port_emu.py, resident segment
0D17) and through the C replacement with the same arguments. A Position
argument is two words, low word first; a Position result is DX:AX; the
16-bit results are compared in AX. Cases per function: boundary words
(0, 1, 7fh, 80h, ffh, 7fffh, 8000h, ffffh), the map edges (3fffh, 4000h,
4001h on each coordinate), and 2000 fixed-seed random arguments (positions
on the map and anywhere). The -DMUTATE build changes the compare in
approx_distance to an unsigned one; position_distance must be rejected.

  python3 tests/native/dos/tile_check.py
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

SRC = ROOT / 'src/native/dos/replace/game/tile.c'
OUT = Path(os.environ.get('DUNE2_PORT_BUILD', ROOT / 'build/port/small'))
SEED = 20261228
WORD_EDGE = [0, 1, 0x7f, 0x80, 0xff, 0x7fff, 0x8000, 0xffff, 0x3fff, 0x4000, 0x4001, 0x100, 0x3f00]
TILE_EDGE = [0, 1, 0x3f, 0x40, 0x7f, 0x80, 0xff, 0x100, 0xfff, 0x1000, 0x1001, 0x3fff, 0x7fff, 0x8000, 0xffff]
POS_NONE = 0xffffffff

# name: (kind, argument kinds, result kind)
#   P = Position (two words), W = word
FUNCS = {
    'position_make': ('P', ['W', 'W'], 'P'),
    'position_swap_bytes': ('P', ['W', 'W'], 'P'),
    'position_tile_x': ('W', ['P'], 'W'),
    'position_tile_y': ('W', ['P'], 'W'),
    'position_pixel_x': ('W', ['P'], 'W'),
    'position_pixel_y': ('W', ['P'], 'W'),
    'position_x': ('W', ['P'], 'W'),
    'position_y': ('W', ['P'], 'W'),
    'position_tile': ('W', ['P'], 'W'),
    'tile_center': ('P', ['T'], 'P'),
    'position_distance': ('W', ['P', 'P'], 'W'),
    'position_midpoint': ('P', ['P', 'P'], 'P'),
    'position_add': ('P', ['P', 'P'], 'P'),
    'position_center': ('P', ['P'], 'P'),
    'tile_distance': ('W', ['T', 'T'], 'W'),
}


def build(mutate):
    OUT.mkdir(parents=True, exist_ok=True)
    so = OUT / ('tile_mutant.so' if mutate else 'tile.so')
    cmd = ['gcc', '-shared', '-fPIC', '-fsigned-char', '-O1', '-Wall', '-Wextra']
    if mutate:
        cmd.append('-DMUTATE')
    subprocess.run(cmd + ['-o', str(so), str(SRC)], check=True)
    return ctypes.CDLL(str(so))


def positions(rng):
    """Positions: map edges and boundary words in every combination, then random."""
    out = []
    for x in WORD_EDGE:
        for y in WORD_EDGE:
            out.append(x | (y << 16))
    out += [rng.randrange(0, 0x4000) | (rng.randrange(0, 0x4000) << 16) for _ in range(1000)]
    out += [rng.getrandbits(32) for _ in range(1000)]
    return out


def cases_for(name, rng):
    _, args, _ = FUNCS[name]
    pos = positions(rng)
    if name in ('position_make', 'position_swap_bytes'):
        vals = [(x, y) for x in WORD_EDGE for y in WORD_EDGE]
        vals += [(rng.getrandbits(16), rng.getrandbits(16)) for _ in range(2000)]
        return [tuple(v) for v in vals]
    if name in ('tile_center', 'tile_distance'):
        if name == 'tile_center':
            vals = [(t,) for t in TILE_EDGE]
            vals += [(rng.getrandbits(16),) for _ in range(2000)]
            return vals
        vals = [(a, b) for a in TILE_EDGE for b in TILE_EDGE]
        vals += [(rng.getrandbits(16), rng.getrandbits(16)) for _ in range(2000)]
        vals += [(rng.randrange(0, 4096), rng.randrange(0, 4096)) for _ in range(500)]
        return vals
    if len(args) == 1:
        return [(p,) for p in pos]
    # two positions: random pairs plus the edge positions against each other
    pairs = [(a, b) for a in pos[:169] for b in pos[:169]]
    pairs += [(rng.getrandbits(32), rng.getrandbits(32)) for _ in range(2000)]
    return pairs


def word_args(args, values):
    """Flatten the arguments into words, low word first for a Position."""
    words = []
    for kind, value in zip(args, values):
        if kind == 'P':
            words += [value & 0xffff, value >> 16]
        else:
            words.append(value & 0xffff)
    return words


def compare(lib, name, cases, ref):
    kind, args, result = FUNCS[name]
    fn = getattr(lib, name)
    fn.restype = ctypes.c_uint32 if result == 'P' else ctypes.c_uint16
    argtypes = []
    for a in args:
        argtypes.append(ctypes.c_uint32 if a == 'P' else ctypes.c_uint16)
    fn.argtypes = argtypes
    diffs = []
    for values, r in zip(cases, ref):
        got = fn(*values)
        if got != r:
            diffs.append((values, r, got))
    return diffs


def main():
    m = Machine()
    rng = random.Random(SEED)
    ok = True
    lib = build(False)
    mutant = build(True)
    for name, (kind, args, result) in FUNCS.items():
        cases = cases_for(name, rng)
        ref = []
        for values in cases:
            words = word_args(args, values)
            ax, dx = m.call('_' + name, *words)
            ref.append((dx << 16 | ax) if result == 'P' else ax)
        diffs = compare(lib, name, cases, ref)
        print('%s: %d cases, %d differences' % (name, len(cases), len(diffs)))
        for values, r, got in diffs[:5]:
            print('  args %s: original %x, C %x' % (values, r, got))
        ok = ok and not diffs
        if name == 'position_distance':
            mdiffs = compare(mutant, name, cases, ref)
            print('position_distance (-DMUTATE): %d differences, %s' % (
                len(mdiffs), 'rejected' if mdiffs else 'NOT REJECTED'))
            ok = ok and bool(mdiffs)
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main())
