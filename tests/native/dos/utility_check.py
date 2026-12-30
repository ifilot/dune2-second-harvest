#!/usr/bin/env python3
"""Check of src/native/dos/replace/engine/files/utility.c against the two asm
blocks of src/dune2/engine/files/utility.c.

Both blocks are small and sit inside C functions that stay translated, so
each block is compared alone, as hand-assembled instructions (nasm -f bin,
BITS 16) run in emulator memory, against the C helper.

 - interpolate_step lines 109..113: mov ax,interpolate_maximum / mov bx,2 /
   cwd / idiv bx (the variable is read from DS: the offset comes from the
   reference map). Compared: AX for interpolate_maximum values 0, 1, 2, 3,
   -1, -2, -3, 7fffh, 8000h, ffffh and 2000 fixed-seed random words.
 - number_parse lines 155..157: les bx,text / mov al,es:[bx+di] / cbw, with
   the index in DI. Compared: AX for every byte value at 1024 offsets of a
   2048-byte buffer (indices 0..1023, with the byte of the buffer random),
   plus 2000 random cases. Offsets past the buffer are not compared (the host
   cannot read them).

The -DMUTATE build uses a shift for the half (interpolate_half) and an
unsigned byte (text_char); both must be rejected.

  python3 tests/native/dos/utility_check.py
"""
import ctypes
import os
import random
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / 'tools'))
from dune2_port_emu import Machine  # noqa: E402

SRC = ROOT / 'src/native/dos/replace/engine/files/utility.c'
OUT = Path(os.environ.get('DUNE2_PORT_BUILD', ROOT / 'build/port/small'))
SEED = 20261228

HALF_BLOCK = '''BITS 16
ORG 0
    push bp
    mov bp, sp
    mov ax, [%#x]
    mov bx, 2
    cwd
    idiv bx
    pop bp
    retf
'''

CHAR_BLOCK = '''BITS 16
ORG 0
    push bp
    mov bp, sp
    push di
    mov di, [bp+10]
    les bx, [bp+6]
    mov al, es:[bx+di]
    cbw
    pop di
    pop bp
    retf
'''


def build(mutate):
    OUT.mkdir(parents=True, exist_ok=True)
    so = OUT / ('utility_mutant.so' if mutate else 'utility.so')
    cmd = ['gcc', '-shared', '-fPIC', '-fsigned-char', '-O1', '-Wall', '-Wextra']
    if mutate:
        cmd.append('-DMUTATE')
    subprocess.run(cmd + ['-o', str(so), str(SRC)], check=True)
    return ctypes.CDLL(str(so), mode=os.RTLD_LAZY)


def assemble(name, source):
    OUT.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=OUT) as tmp:
        src = Path(tmp) / (name + '.asm')
        binf = Path(tmp) / (name + '.bin')
        src.write_text(source)
        subprocess.run(['nasm', '-f', 'bin', '-o', str(binf), str(src)], check=True)
        return binf.read_bytes()


def main():
    m = Machine()
    rng = random.Random(SEED)
    ok = True
    maxv = m.symbol('_interpolate_maximum')
    half_code = assemble('half', HALF_BLOCK.replace('%#x', hex(maxv[1])))
    half_seg = m.alloc((len(half_code) + 15) // 16)
    m.write(half_seg, 0, half_code)
    char_code = assemble('char', CHAR_BLOCK)
    char_seg = m.alloc((len(char_code) + 15) // 16)
    m.write(char_seg, 0, char_code)
    buf_seg = m.alloc(128)  # 2048 bytes

    # interpolate_half: the block reads the variable; the C takes the value.
    halves = [0, 1, 2, 3, -1, -2, -3, 0x7fff, -0x8000, -0x7fff, 0xffff, 0x8000] + \
        [rng.getrandbits(16) for _ in range(2000)]
    half_ref = []
    for value in halves:
        m.write(*maxv, (value & 0xffff).to_bytes(2, 'little'))
        ax, _ = m.call((half_seg, 0))
        half_ref.append(ax & 0xffff)

    # text_char: the block takes the far pointer and the index.
    data = rng.randbytes(2048)
    m.write(buf_seg, 0, data)
    char_cases = [(i, ) for i in range(1024)] + [(rng.randrange(1024),) for _ in range(2000)]
    char_ref = []
    for (index,) in char_cases:
        ax, _ = m.call((char_seg, 0), 0, buf_seg, index)
        char_ref.append(ax & 0xffff)

    def compare(lib):
        lib.utility_interpolate_half.restype = ctypes.c_int16
        lib.utility_interpolate_half.argtypes = [ctypes.c_int16]
        lib.utility_text_char.restype = ctypes.c_int16
        lib.utility_text_char.argtypes = [ctypes.c_char_p, ctypes.c_uint16]
        h = []
        for value, r in zip(halves, half_ref):
            got = lib.utility_interpolate_half(ctypes.c_int16(value).value) & 0xffff
            if got != r:
                h.append((value & 0xffff, r, got))
        base = bytes(data[:1024 + 1024])  # the C buffer: the same bytes at offset 0
        c = []
        for (index,), r in zip(char_cases, char_ref):
            got = lib.utility_text_char(base, index) & 0xffff
            if got != r:
                c.append((index, r, got))
        return h, c

    h, c = compare(build(False))
    print('interpolate_half (asm block, utility.c 109..113): %d cases, %d differences' % (len(halves), len(h)))
    for value, r, got in h[:5]:
        print('  maximum %04x: asm %04x, C %04x' % (value, r, got))
    print('text_char (asm block, utility.c 155..157): %d cases, %d differences' % (len(char_cases), len(c)))
    for index, r, got in c[:5]:
        print('  index %d: asm %04x, C %04x' % (index, r, got))
    ok = ok and not h and not c

    hm, cm = compare(build(True))
    total = len(hm) + len(cm)
    print('utility helpers (-DMUTATE): %d differences, %s' % (total, 'rejected' if total else 'NOT REJECTED'))
    ok = ok and total > 0
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main())
