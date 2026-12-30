#!/usr/bin/env python3
"""The overlays as tools/dune2_port_emu_overlay.py loads them.

  python3 tests/native/dos/overlay_emu_check.py [math.c]

math.c is src/native/dos/replace/game/math.c of the port; without an
argument it is taken from this tree.

1. The loaded bytes of every overlay against an expectation built from the
   reference file with tools/dune2_structure.py, and against the map: code
   lengths, stub entries, and what every relocated far call points at.
2. Calls: functions of game/math.c against their C replacements, a resident
   function that calls an overlay, an overlay function that calls resident
   code and a second overlay.
3. Rejection: one relocation left out is detected by 1."""
import ctypes
import random
import re
import struct
import subprocess
import sys
from ctypes import c_uint16
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / 'tools'))
import dune2_reference  # noqa: E402
import dune2_structure  # noqa: E402
from dune2_port_emu_overlay import OverlayMachine  # noqa: E402

DATA = Path(dune2_reference.reference_file(dune2_reference.DEFAULT)).read_bytes()
MAP = ROOT / 'build/original/v100/DUNE2.MAP'


def check_bytes(m):
    """Returns (overlays, bytes, relocations, far calls)."""
    structure = dune2_structure.parse(DATA)
    mz, fbov = structure['mz'], structure['fbov']
    directory = fbov['directory_entries']
    mz_relocated = {r['load_image_linear_offset'] for r in mz['relocations']}
    lengths = [int(n, 16) for n in re.findall(r' ([0-9A-F]{4}) C=:OVY ', MAP.read_text(errors='replace'))]
    expected = [e for e in directory if 'overlay_metadata' in e]
    assert sorted(m.overlays) == [e['index'] for e in expected], 'the set of overlays'
    assert lengths == [e['overlay_metadata']['code_size'] for e in expected], 'code lengths of the map'
    stubs = {m.load + e['overlay_metadata']['segment_paragraph']: e['overlay_metadata'] for e in expected}
    publics = {(m.load + seg, off) for seg, off in m.publics.values()}
    total = relocations = calls = 0
    end = m.load * 16 + m.image_size
    for entry in expected:
        row, meta = entry['index'], entry['overlay_metadata']
        overlay = m.overlays[row]
        first, last = meta['code_file_range']
        code = bytearray(DATA[first:last])
        for place in meta['relocation_offsets_in_code']:
            selector = struct.unpack_from('<H', code, place)[0]
            target = directory[selector // 8]
            assert selector % 8 == 0 and fbov['directory_load_image_offset'] + selector in mz_relocated
            struct.pack_into('<H', code, place, (target['word0'] + m.load) & 0xffff)
        got = m.read(overlay.code_seg, 0, len(code))
        if got != code:
            at = next(i for i, (a, b) in enumerate(zip(got, code)) if a != b)
            raise AssertionError('row %d: loaded code differs at %04X' % (row, at))
        # Far calls that the list relocates must reach a public or a stub.
        for place in meta['relocation_offsets_in_code']:
            if place >= 3 and code[place - 3] == 0x9a:
                off, seg = struct.unpack_from('<HH', code, place - 2)
                if seg in stubs:
                    assert 32 <= off < stubs[seg]['stub_size'] and (off - 32) % 5 == 0, (row, place, 'not a stub')
                else:
                    assert (seg, off) in publics, (row, place, 'no public at %04X:%04X' % (seg, off))
                calls += 1
        for ordinal, stub in enumerate(meta['dispatch_stubs']):
            jump = m.read(overlay.stub_seg, 32 + 5 * ordinal, 5)
            assert jump == struct.pack('<BHH', 0xea, stub['target_code_offset'], overlay.code_seg), (row, ordinal)
        assert overlay.code_seg * 16 >= end, 'row %d overlaps what is before it' % row
        end = overlay.code_seg * 16 + len(code)
        total += len(code)
        relocations += len(meta['relocation_offsets_in_code'])
    assert end <= 0x80000, 'the overlays reach the stack'
    # Every public of a stub segment has its entry.
    for name, (seg, off) in m.publics.items():
        if m.load + seg in stubs:
            m.stub_address(name)
    return len(expected), total, relocations, calls


def build_math(source):
    out = ROOT / 'build/dune2/port-codec/overlay_math.so'
    out.parent.mkdir(parents=True, exist_ok=True)
    subprocess.run(['gcc', '-shared', '-fPIC', '-fsigned-char', '-O1', str(source), '-o', str(out)], check=True)
    lib = ctypes.CDLL(str(out))
    for name in ('Fixed_To_Cardinal', 'Cardinal_To_Fixed'):
        function = getattr(lib, name)
        function.argtypes, function.restype = (c_uint16, c_uint16), c_uint16
    return lib


def heading(x1, y1, x2, y2):
    """Desired_Facing256 as math.c has it, for points of the map."""
    text = (ROOT / 'src/dune2/game/math.c').read_text()
    quadrants, slopes = ([int(v) for v in re.search(name + r'\[\d+\] = \{(.*?)\}', text, re.S).group(1).split(',')]
                         for name in ('quadrants', 'slopes'))
    dx, dy, quadrant, vertical, ratio = x2 - x1, y2 - y1, 0, False, 32767
    if dy <= 0:
        quadrant, dy = 2, -dy
    if dx < 0:
        quadrant, dx = quadrant | 1, -dx
    if dx >= dy:
        if dy:
            ratio = (dx << 8) // dy
    else:
        vertical = True
        if dx:
            ratio = (dy << 8) // dx
    i = next((i for i in range(32) if not slopes[i] > ratio), 32)
    if not vertical:
        i = 64 - i
    base = quadrants[quadrant]
    return (base + 64 - i if quadrant in (0, 3) else base + i) & 255


def check_calls(m, lib):
    rng = random.Random(0x32c0)
    edges = (0, 1, 2, 79, 80, 255, 256, 0x7fff, 0x8000, 0xffff)
    pairs = [(a, b) for a in edges for b in edges]
    pairs += [(rng.randrange(0x10000), rng.randrange(0x10000)) for _ in range(3000)]
    pairs += [(rng.randrange(600), rng.randrange(600)) for _ in range(1000)]
    for name in ('Fixed_To_Cardinal', 'Cardinal_To_Fixed'):
        stub = m.stub_address('_' + name)
        for i, (a, b) in enumerate(pairs):
            # Half through the stub entry, which the loader turned into a jump.
            want = m.call(stub if i & 1 else '_' + name, a, b)[0]
            got = getattr(lib, name)(a, b)
            assert got == want, (name, a, b, got, want)
    print('Fixed_To_Cardinal, Cardinal_To_Fixed: %d cases each equal the C (direct and through the stub)'
          % len(pairs))

    # Resident into overlay: position_heading calls Desired_Facing256 (row 195).
    cases = 2000
    for i in range(cases):
        x1, y1, x2, y2 = (rng.randrange(0x4000) for _ in range(4))
        if i % 10 == 0:
            x2, y2 = x1, y1
        want = heading(x1, y1, x2, y2)
        got = m.call('_position_heading', x1, y1, x2, y2)[0]
        assert got == want, ('heading', x1, y1, x2, y2, got, want)
    print('position_heading (resident, calls row 195): %d cases equal a Python model of Desired_Facing256' % cases)

    # Overlay, resident, second overlay: audio_effect_play (row 180) calls
    # position_tile and tile_distance (resident), then the two of row 195, and
    # hands the volume to driver_sequence_volume (resident), which is replaced
    # here by an interrupt that writes down its arguments.
    sent = []
    m.on_int[0x60] = lambda mm: sent.append(tuple(mm.word(mm.reg('ss'), mm.reg('sp') + 4 + 2 * n)
                                                  for n in range(2)))
    seg, off = m.symbol('_driver_sequence_volume')
    saved = m.read(seg, off, 3)
    m.write(seg, off, b'\xcd\x60\xcb')
    m.set_word(*m.symbol('_effects_enabled'), 1)
    m.set_word(*m.symbol('_driver_selected_sample'), 0)
    cases = 600
    for i in range(cases):
        index = rng.randrange(20)
        x, y = rng.randrange(0x4000), rng.randrange(0x4000)
        if i % 20 == 0:
            x = y = 0                       # no position: full volume
        view = rng.randrange(0x1000)
        m.set_word(*m.symbol('_view_origin'), view)
        volume = 255
        if x or y:
            tile = m.call('_position_tile', x, y)[0]
            distance = min(m.call('_tile_distance', tile, view)[0], 64)
            volume = lib.Fixed_To_Cardinal(255, lib.Cardinal_To_Fixed(80, distance)) ^ 255
        del sent[:]
        m.call('_audio_effect_play', index, x, y)
        assert sent == [(index, volume)], ('effect', index, x, y, view, sent, volume)
    m.write(seg, off, saved)
    print('audio_effect_play (row 180, resident code and row 195): %d cases, the volume equals the one '
          'computed with the C of math.c' % cases)


def main():
    source = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / 'src/native/dos/replace/game/math.c'
    m = OverlayMachine()
    print('loaded bytes: %d overlays, %d bytes, %d relocations, %d far calls all land on a public or a '
          'stub entry' % check_bytes(m))
    check_calls(m, build_math(source))
    for omit in ((180, 5), (214, 0)):
        try:
            check_bytes(OverlayMachine(omit=omit))
        except AssertionError as error:
            print('rejection: relocation %d of row %d left out: %s' % (omit[1], omit[0], error))
        else:
            sys.exit('rejection check FAILED: the missing relocation was accepted')


if __name__ == '__main__':
    main()
