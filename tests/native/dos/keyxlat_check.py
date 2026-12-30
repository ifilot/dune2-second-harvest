#!/usr/bin/env python3
"""Check of src/native/dos/engine/input/keyxlat.c against keyxlat.asm.

ui_shortcut_translate is run through the original (tools/dune2_port_emu.py)
and through the C replacement; AX must match. The 256-byte table
ui_shortcut_keys must equal the bytes of the original at [2806:0004]
(characters CEh..FFh are read past the table; the C holds those bytes).
Cases: every low byte with five high bytes (00, 01, 7f, 80, ff), 2000
fixed-seed random 16-bit characters, and boundary values. The -DMUTATE
build reads the table one entry off; it must be rejected.

  python3 tests/native/dos/keyxlat_check.py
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

SRC = ROOT / 'src/native/dos/engine/input/keyxlat.c'
OUT = Path(os.environ.get('DUNE2_PORT_BUILD', ROOT / 'build/port/small'))
SEED = 20261228
EDGE = [0x0000, 0x0001, 0x007f, 0x0080, 0x00ff, 0x0100, 0x7fff, 0x8000, 0xffff,
        0x0041, 0x0061, 0x003f, 0x00ce, 0x00e1, 0x00ff, 0x1b00, 0x1bff]


def build(mutate):
    OUT.mkdir(parents=True, exist_ok=True)
    so = OUT / ('keyxlat_mutant.so' if mutate else 'keyxlat.so')
    cmd = ['gcc', '-shared', '-fPIC', '-fsigned-char', '-O1', '-Wall', '-Wextra']
    if mutate:
        cmd.append('-DMUTATE')
    subprocess.run(cmd + ['-o', str(so), str(SRC)], check=True)
    return ctypes.CDLL(str(so))


def main():
    m = Machine()
    rng = random.Random(SEED)
    chars = [lo | (hi << 8) for hi in (0x00, 0x01, 0x7f, 0x80, 0xff) for lo in range(256)]
    chars += EDGE + [rng.getrandbits(16) for _ in range(2000)]
    ref = [m.call('_ui_shortcut_translate', c)[0] & 0xffff for c in chars]
    seg, off = m.symbol('_ui_shortcut_keys')
    table_ref = m.read(seg, off, 256)

    def check(lib):
        lib.ui_shortcut_translate.restype = ctypes.c_int16
        lib.ui_shortcut_translate.argtypes = [ctypes.c_int16]
        table = bytes((ctypes.c_uint8 * 256).in_dll(lib, 'ui_shortcut_keys'))
        diffs = []
        for c, r in zip(chars, ref):
            got = lib.ui_shortcut_translate(ctypes.c_int16(c).value) & 0xffff
            if got != r:
                diffs.append((c, r, got))
        return diffs, table == table_ref, [i for i in range(256) if table[i] != table_ref[i]]

    diffs, table_ok, bad = check(build(False))
    print('ui_shortcut_translate: %d cases, %d differences' % (len(chars), len(diffs)))
    for c, r, got in diffs[:10]:
        print('  character %04x: original AX %04x, C AX %04x' % (c, r, got))
    print('ui_shortcut_keys: 256 bytes, %s' % ('identical' if table_ok else 'DIFFERENT at %s' % bad[:10]))
    ok = not diffs and table_ok

    mdiffs, _, _ = check(build(True))
    print('ui_shortcut_translate (-DMUTATE): %d differences, %s' % (
        len(mdiffs), 'rejected' if mdiffs else 'NOT REJECTED'))
    ok = ok and bool(mdiffs)
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main())
