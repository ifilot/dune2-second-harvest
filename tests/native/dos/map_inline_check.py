#!/usr/bin/env python3
"""Check of src/native/dos/replace/game/map.c against map.c's asm block.

Refresh_Cell (src/dune2/game/map.c, [32CC:0000]) is in an overlay: the
resident image holds only a stub for it, so the emulator cannot run its body
and the whole function is NOT compared (the run below reports the error).
Its asm loop, lines 136..162 of map.c, is compared alone: the block is
hand-assembled with nasm -f bin (BITS 16, the same instructions, the
addresses of tile_neighbors, tile_dirty, tile_repaint, tile_selected and
selection_frame_redraw taken from the map of the reference), placed in
emulator memory and called with the index as its argument. The C helper
mark_neighbors (the same file) runs on the same state. Compared: the
arrays tile_dirty and tile_repaint and selection_frame_redraw after the
call. Cases: 2000 fixed-seed random states and indices, boundary indices
(0, 1, 63, 64, 4032, 4095, 4096, 7fffh, 8000h, ffffh, the wrap at the last
row). The -DMUTATE build does not mask selected bytes with the bit; it
must be rejected.

  python3 tests/native/dos/map_inline_check.py
"""
import ctypes
import os
import random
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / 'tools'))
from dune2_port_emu import Machine  # noqa: E402

SRC = ROOT / 'src/native/dos/replace/game/map.c'
OUT = Path(os.environ.get('DUNE2_PORT_BUILD', ROOT / 'build/port/small'))
SEED = 20261228
INDICES = [0, 1, 63, 64, 4032, 4095, 4096, 0x7fff, 0x8000, 0xffff, 0x0fff, 0x1000, 0x40, 0x3f]


def build(mutate, neighbors):
    """A harness that includes the replacement, defines the game's data, and
    exposes mark_neighbors through a wrapper that takes the arrays."""
    OUT.mkdir(parents=True, exist_ok=True)
    name = 'map_mutant' if mutate else 'map'
    harness = OUT / (name + '_harness.c')
    values = ', '.join(str(v) for v in neighbors)
    harness.write_text('''
#include <stdint.h>
#include "%s"
uint32_t dos_cycles;
int16_t tile_neighbors[9] = {%s};
uint8_t tile_dirty[512], tile_repaint[512], tile_selected[512];
int16_t selection_frame_redraw;
void test_mark(int16_t index, uint8_t *dirty, uint8_t *repaint, uint8_t *selected, int16_t *sfr)
{
    int i;
    for (i = 0; i < 512; i++) {
        tile_dirty[i] = dirty[i];
        tile_repaint[i] = repaint[i];
        tile_selected[i] = selected[i];
    }
    selection_frame_redraw = *sfr;
    map_refresh_mark_neighbors(index);
    for (i = 0; i < 512; i++) dirty[i] = tile_dirty[i];
    for (i = 0; i < 512; i++) repaint[i] = tile_repaint[i];
    *sfr = selection_frame_redraw;
}
''' % (SRC, values))
    so = OUT / (name + '.so')
    cmd = ['gcc', '-shared', '-fPIC', '-fsigned-char', '-O1', '-Wall', '-Wextra']
    if mutate:
        cmd.append('-DMUTATE')
    subprocess.run(cmd + ['-o', str(so), str(harness)], check=True)
    return ctypes.CDLL(str(so))


def block_source(m):
    """The asm loop of Refresh_Cell as NASM source, with the offsets of the
    reference's data (DS-relative; DGROUP is the segment of _DATA)."""
    off = {n: m.publics[n][1] for n in ('_tile_neighbors', '_tile_dirty', '_tile_repaint',
                                        '_tile_selected', '_selection_frame_redraw')}
    return '''BITS 16
ORG 0
    push bp
    mov bp, sp
    push si
    mov si, %#x
    mov cx, 9
neighbor:
    push cx
    lodsw
    add ax, [bp+6]
    and ax, 0fffh
    mov bx, ax
    mov cl, 3
    shr bx, cl
    mov cl, al
    and cl, 7
    mov dx, 1
    shl dx, cl
    mov ax, dx
    or [bx+%#x], dl
    and dl, [bx+%#x]
    or [%#x], dx
    pop cx
    loop neighbor
    or [bx+%#x], al
    pop si
    pop bp
    retf
''' % (off['_tile_neighbors'], off['_tile_dirty'], off['_tile_selected'],
       off['_selection_frame_redraw'], off['_tile_repaint'])


def assemble(m):
    OUT.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=OUT) as tmp:
        src = Path(tmp) / 'block.asm'
        binf = Path(tmp) / 'block.bin'
        src.write_text(block_source(m))
        subprocess.run(['nasm', '-f', 'bin', '-o', str(binf), str(src)], check=True)
        return binf.read_bytes()


def main():
    m = Machine()
    ok = True
    neighbors = list(struct.unpack('<9h', m.read(*m.symbol('_tile_neighbors'), 18)))
    print('tile_neighbors (reference): %s' % neighbors)

    code = assemble(m)
    code_seg = m.alloc((len(code) + 15) // 16 + 1)
    m.write(code_seg, 0, code)
    dgroup = m.symbol('_tile_dirty')[0]
    addr = {n: m.symbol(n) for n in ('_tile_dirty', '_tile_repaint', '_tile_selected',
                                     '_selection_frame_redraw')}

    rng = random.Random(SEED)
    # 2000 random indices (16-bit) with random state, then the boundary indices.
    cases = [(rng.getrandbits(16), rng.randbytes(512), rng.randbytes(512), rng.randbytes(512),
              rng.getrandbits(16)) for _ in range(2000)]
    cases += [(i, rng.randbytes(512), rng.randbytes(512), rng.randbytes(512),
               rng.getrandbits(16)) for i in INDICES]

    def reference(index, dirty, repaint, selected, sfr):
        seg, off = addr['_tile_dirty']
        m.write(seg, off, dirty)
        m.write(*addr['_tile_repaint'], repaint)
        m.write(*addr['_tile_selected'], selected)
        m.write(*addr['_selection_frame_redraw'], struct.pack('<H', sfr))
        m.call((code_seg, 0), index)
        return (m.read(*addr['_tile_dirty'], 512), m.read(*addr['_tile_repaint'], 512),
                struct.unpack('<H', m.read(*addr['_selection_frame_redraw'], 2))[0])

    ref = []
    for index, dirty, repaint, selected, sfr in cases:
        ref.append(reference(index & 0xffff, dirty, repaint, selected, sfr))

    def compare(lib):
        test = lib.test_mark
        test.restype = None
        test.argtypes = [ctypes.c_int16, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_void_p,
                         ctypes.POINTER(ctypes.c_int16)]
        diffs = []
        for (index, dirty, repaint, selected, sfr), (rd, rr, rs) in zip(cases, ref):
            d = ctypes.create_string_buffer(dirty, 512)
            r = ctypes.create_string_buffer(repaint, 512)
            s = ctypes.create_string_buffer(selected, 512)
            f = ctypes.c_int16(sfr)
            test(ctypes.c_int16(index & 0xffff).value, d, r, s, ctypes.byref(f))
            got = (d.raw, r.raw, f.value & 0xffff)
            if got != (rd, rr, rs):
                diffs.append(index & 0xffff)
        return diffs

    diffs = compare(build(False, neighbors))
    print('map_refresh_mark_neighbors (asm loop of Refresh_Cell): %d cases, %d differences'
          % (len(cases), len(diffs)))
    for index in diffs[:5]:
        print('  index %04x differs' % index)
    ok = ok and not diffs

    mdiffs = compare(build(True, neighbors))
    print('map_refresh_mark_neighbors (-DMUTATE): %d differences, %s' % (
        len(mdiffs), 'rejected' if mdiffs else 'NOT REJECTED'))
    ok = ok and bool(mdiffs)

    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main())
