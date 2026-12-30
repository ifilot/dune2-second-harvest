#!/usr/bin/env python3
"""Check of src/native/dos/replace/game/gameinit.c against gameinit.c's asm block.

initialize_game ([32B7:16A8]) is in the overlay stub segment, and only its
asm block (gameinit.c lines 922..931: INT 10h AX=1012h, all 256 colour
registers from palette_active) is replaced. The block is hand-assembled
with nasm -f bin (BITS 16, the same instructions; palette_active offset
from the reference map) and run in emulator memory. Its INT 10h handler
records BX, CX and the bytes at ES:DX, and checks AX=1012h. The helper
gameinit_dac_load_palette runs in a shared object whose dos_outportb
records the port writes. The expected port writes are those of the BIOS
service as the adaptation describes it: per register, port 3C8h with the
index, then 3C9h three times with the bytes. (The BIOS is not in the
emulator; this expectation is the stated model of the service.)

Compared per case: the port writes (port, value, in order) with the
expectation from the block's record; the counts of writes are printed. The
ES value after the block is checked. Cases: 2000 fixed-seed random
palettes at random offsets in a paragraph, plus all-00h and all-FFh at
offsets 0 and 15. The -DMUTATE build sets 255 registers instead of 256;
it must be rejected.

  python3 tests/native/dos/gameinit_inline_check.py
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

SRC = ROOT / 'src/native/dos/replace/game/gameinit.c'
OUT = Path(os.environ.get('DUNE2_PORT_BUILD', ROOT / 'build/port/small'))
SEED = 20261228
MAX_WRITES = 4096


class Writes(ctypes.Structure):
    _fields_ = [('n', ctypes.c_int), ('port', ctypes.c_uint16 * MAX_WRITES),
                ('value', ctypes.c_uint8 * MAX_WRITES)]


def build(mutate):
    OUT.mkdir(parents=True, exist_ok=True)
    name = 'gameinit_mutant' if mutate else 'gameinit'
    harness = OUT / (name + '_harness.c')
    harness.write_text('''#include <stdint.h>
#include "%s"
static uint16_t log_port[%d];
static uint8_t log_value[%d];
static int log_n;
void dos_outportb(uint16_t port, uint8_t value)
{
    if (log_n < %d) {
        log_port[log_n] = port;
        log_value[log_n] = value;
    }
    log_n++;
}
void test_dac(const uint8_t *rgb)
{
    log_n = 0;
    gameinit_dac_load_palette(rgb);
}
int test_log_count(void) { return log_n; }
void test_log(uint16_t *ports, uint8_t *values)
{
    int i;
    for (i = 0; i < log_n && i < %d; i++) {
        ports[i] = log_port[i];
        values[i] = log_value[i];
    }
}
''' % (SRC, MAX_WRITES, MAX_WRITES, MAX_WRITES, MAX_WRITES))
    so = OUT / (name + '.so')
    cmd = ['gcc', '-shared', '-fPIC', '-fsigned-char', '-O1', '-Wall', '-Wextra']
    if mutate:
        cmd.append('-DMUTATE')
    subprocess.run(cmd + ['-o', str(so), str(harness)], check=True)
    return ctypes.CDLL(str(so), mode=os.RTLD_LAZY)


def block_source(m):
    pal = m.publics['_palette_active'][1]
    return '''BITS 16
ORG 0
    push es
    les dx, [%#x]
    mov cx, 256
    xor bx, bx
    mov al, 12h
    mov ah, 10h
    int 10h
    pop es
    retf
''' % pal


def expected_writes(first, count, data):
    """The port writes of the BIOS service, as the adaptation describes them."""
    out = []
    for i in range(count):
        out.append((0x3c8, (first + i) & 0xff))
        for k in range(3):
            out.append((0x3c9, data[3 * i + k]))
    return out


def main():
    m = Machine()
    ok = True
    seg, off = m.symbol('_palette_active')
    assert seg == m.dgroup

    OUT.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=OUT) as tmp:
        src = Path(tmp) / 'block.asm'
        binf = Path(tmp) / 'block.bin'
        src.write_text(block_source(m))
        subprocess.run(['nasm', '-f', 'bin', '-o', str(binf), str(src)], check=True)
        code = binf.read_bytes()
    code_seg = m.alloc((len(code) + 15) // 16 + 1)
    m.write(code_seg, 0, code)
    buf_seg = m.alloc(64)

    rng = random.Random(SEED)
    cases = [(rng.randrange(0, 16), rng.randbytes(768)) for _ in range(2000)]
    cases += [(0, bytes(768)), (0, b'\xff' * 768), (15, b'\xff' * 768), (15, bytes(768))]

    def run_block(offset, palette):
        m.write(buf_seg, offset, palette)
        m.write(seg, off, offset.to_bytes(2, 'little') + buf_seg.to_bytes(2, 'little'))
        rec = {}

        def on_int(machine):
            if machine.reg('ax') != 0x1012:
                raise RuntimeError('INT 10h with AX %04x' % machine.reg('ax'))
            count = machine.reg('cx')
            rec['first'] = machine.reg('bx')
            rec['count'] = count
            rec['data'] = machine.read(machine.reg('es'), machine.reg('dx'), count * 3)

        m.on_int = {0x10: on_int}
        m.call((code_seg, 0))
        m.on_int = {}
        rec['es_ok'] = m.reg('es') == m.dgroup
        return rec

    records = [(offset, palette, run_block(offset, palette)) for offset, palette in cases]
    if any(not r['es_ok'] for _, _, r in records):
        print('block: ES not restored in some case')
        ok = False
    expect = [expected_writes(r['first'], r['count'], r['data']) for _, _, r in records]
    total_index = sum(1 for w in expect[0] if w[0] == 0x3c8)
    total_value = sum(1 for w in expect[0] if w[0] == 0x3c9)

    def check(lib):
        lib.test_dac.argtypes = [ctypes.c_void_p]
        lib.test_dac.restype = None
        lib.test_log_count.restype = ctypes.c_int
        diffs = []
        writes = 0
        for (offset, palette, rec), exp in zip(records, expect):
            buf = ctypes.create_string_buffer(palette, 768)
            lib.test_dac(buf)
            n = lib.test_log_count()
            writes = n
            ports = (ctypes.c_uint16 * MAX_WRITES)()
            values = (ctypes.c_uint8 * MAX_WRITES)()
            lib.test_log(ports, values)
            got = [(ports[i], values[i]) for i in range(n)]
            if got != exp:
                diffs.append((offset, len(exp), n))
        return diffs, writes

    diffs, writes = check(build(False))
    print('gameinit_dac_load_palette (asm block, lines 922..931): %d cases, %d differences'
          % (len(records), len(diffs)))
    print('  port writes per block (256 registers): %d to 3C8h, %d to 3C9h, total %d; C wrote %d'
          % (total_index, total_value, total_index + total_value, writes))
    for offset, want, got in diffs[:5]:
        print('  palette offset %d: expected %d writes, C %d' % (offset, want, got))
    ok = ok and not diffs

    mdiffs, _ = check(build(True))
    print('gameinit_dac_load_palette (-DMUTATE): %d differences, %s' % (
        len(mdiffs), 'rejected' if mdiffs else 'NOT REJECTED'))
    ok = ok and bool(mdiffs)
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main())
