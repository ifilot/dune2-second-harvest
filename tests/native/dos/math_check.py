#!/usr/bin/env python3
"""Check of src/native/dos/replace/game/math.c against math.c's asm functions.

math.c is in the overlay stub segment 32C0: the resident image holds no body
for these functions, so the original cannot be called through Machine. Each
function's six asm blocks (lines 90..151) are the whole function; they are
written here as NASM source with the same instructions in the same order
(BITS 16, far cdecl frame, args at [bp+6] and [bp+8]), assembled with
nasm -f bin, placed in emulator memory and called with Machine.call. The C
replacement runs in a shared object on the same arguments; results (AX) must
match. Cases per function: a grid of boundary words (0, 1, 2, 7fh, 80h, ffh,
100h, 7fffh, 8000h, ffffh), 2000 fixed-seed random pairs, and for the
divisor a set of numerators above 255 (where the halving runs). The -DMUTATE
build changes one operation in each function (Fixed_To_Cardinal: the top-byte
test is a shift too few; Cardinal_To_Fixed: the divisor is halved without
rounding up); the mutant must be rejected.

  python3 tests/native/dos/math_check.py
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

SRC = ROOT / 'src/native/dos/replace/game/math.c'
OUT = Path(os.environ.get('DUNE2_PORT_BUILD', ROOT / 'build/port/small'))
SEED = 20261228
EDGE = [0, 1, 2, 0x7f, 0x80, 0xff, 0x100, 0x7fff, 0x8000, 0xffff, 0x0101, 0x3fff, 0x4000]

# The instructions of the six asm blocks, in order (Fixed_To_Cardinal: lines
# 91..101 and 104; Cardinal_To_Fixed: lines 123..129, 132..140, 144..148).
FIXED_TO_CARDINAL = '''BITS 16
ORG 0
    push bp
    mov bp, sp
    mov dx, [bp+6]
    mov ax, [bp+8]
    mul dx
    add ax, 128
    adc dx, 0
    mov al, ah
    mov ah, dl
    cmp dh, 0
    je done
    mov ax, 0ffffh
done:
    pop bp
    retf
'''

CARDINAL_TO_FIXED = '''BITS 16
ORG 0
    push bp
    mov bp, sp
    mov ax, [bp+8]
    xor dh, dh
    mov dl, ah
    mov ah, al
    xor al, al
    mov bx, [bp+6]
reduce:
    cmp dx, 0
    je ready
    add ax, 1
    adc dx, 0
    shr dx, 1
    rcr ax, 1
    add bx, 1
    shr bx, 1
    jmp reduce
ready:
    mov cx, 0ffffh
    cmp bx, 0
    je done
    div bx
    mov cx, ax
done:
    mov ax, cx
    pop bp
    retf
'''


def build(mutate):
    OUT.mkdir(parents=True, exist_ok=True)
    so = OUT / ('math_mutant.so' if mutate else 'math.so')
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
    functions = {}
    for name, source in (('Fixed_To_Cardinal', FIXED_TO_CARDINAL),
                         ('Cardinal_To_Fixed', CARDINAL_TO_FIXED)):
        code = assemble(name, source)
        seg = m.alloc((len(code) + 15) // 16 + 1)
        m.write(seg, 0, code)
        functions[name] = seg

    grid = [(a, b) for a in EDGE for b in EDGE]
    rand = [(rng.getrandbits(16), rng.getrandbits(16)) for _ in range(2000)]
    numer = [(rng.getrandbits(16), rng.randrange(256, 0x10000)) for _ in range(2000)]
    cases = {
        'Fixed_To_Cardinal': grid + rand,
        'Cardinal_To_Fixed': grid + [(d, n) for d, n in numer] + rand,
    }

    refs = {}
    for name in cases:
        refs[name] = []
        for a, b in cases[name]:
            refs[name].append(m.call((functions[name], 0), a, b)[0] & 0xffff)

    def compare(lib):
        out = {}
        for name in cases:
            fn = getattr(lib, name)
            fn.restype = ctypes.c_uint16
            fn.argtypes = [ctypes.c_uint16, ctypes.c_uint16]
            diffs = []
            for (a, b), r in zip(cases[name], refs[name]):
                got = fn(a, b)
                if got != r:
                    diffs.append((a, b, r, got))
            out[name] = diffs
        return out

    result = compare(build(False))
    for name in cases:
        print('%s (asm copy, overlay): %d cases, %d differences' % (
            name, len(cases[name]), len(result[name])))
        for a, b, r, got in result[name][:5]:
            print('  args %04x %04x: asm %04x, C %04x' % (a, b, r, got))
        ok = ok and not result[name]

    mutant = compare(build(True))
    total = sum(len(v) for v in mutant.values())
    print('math.c (-DMUTATE): %d differences in all functions, %s' % (
        total, 'rejected' if total else 'NOT REJECTED'))
    ok = ok and total > 0
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main())
