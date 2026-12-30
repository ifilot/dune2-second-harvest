#!/usr/bin/env python3
"""What tile_draw gets as its fourth argument from ui_widget_draw (widget.c),
kind WIDGET_DRAW_TILE: the routine's bytes in the reference file (overlay,
image 4049:0729) run under the emulator, with a stub in place of tile_draw.
Also: no source file stores kind 3 in a widget."""
import random
import re
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / 'tools'))
import dune2_reference  # noqa: E402
from dune2_port_emu import LOAD, STACK_SEG, STUB_SEG, Machine  # noqa: E402

OVERLAY, START, SIZE = 0x4049, 0x0729, 0x0A30
CODE_SEG = 0x7000           # where the overlay is placed for the run
BLITTER_SEG = 0x06B8        # the image segment that holds the tile_draw pointer
STUB = 0x10


def overlay_code():
    data = Path(dune2_reference.reference_file(dune2_reference.DEFAULT)).read_bytes()
    header = struct.unpack_from('<H', data, 8)[0] * 16
    code = bytearray(data[header + OVERLAY * 16:header + OVERLAY * 16 + SIZE])
    for at in (0x9C4, 0x0A01):      # mov ax, 06B8h: a segment to relocate
        if code[at:at + 3] != b'\xb8\xb8\x06':
            raise SystemExit('FAIL: not the expected instruction at %04X' % at)
        struct.pack_into('<H', code, at + 1, BLITTER_SEG + LOAD)
    return bytes(code)


def run(machine, rng, di, mutate):
    ds = machine.dgroup
    widget = bytearray(rng.randrange(256) for _ in range(0x40))
    x, y = rng.randrange(0, 300), rng.randrange(0, 180)
    number = rng.randrange(512)
    struct.pack_into('<H', widget, 0x0E, 0)         # flags: not disabled
    struct.pack_into('<H', widget, 0x2E, 0)         # state: normal
    widget[0x0A] = 3 if not mutate else 5           # kind: tile (5: border)
    struct.pack_into('<H', widget, 0x10, number)    # image[0]
    struct.pack_into('<HH', widget, 0x1C, 0, x)     # parent window, x
    struct.pack_into('<H', widget, 0x20, y)
    segment = 0x9200
    machine.write(segment, 0, widget)
    machine.write(ds, 0x3BFE, struct.pack('<HHHH', 0, 0, 40, 200))  # window 0
    machine.set_word(ds, 0x637B, 2)                 # page_selected: no mouse calls
    machine.write(BLITTER_SEG + LOAD, 0x5D46, struct.pack('<HH', STUB, STUB_SEG))
    machine.write(STUB_SEG, STUB, b'\xf4')
    sp = 0xF000
    for word in (segment, 0, 0, STUB_SEG):          # widget, return address
        sp -= 2
        machine.set_word(STACK_SEG, sp, word)
    for name, value in (('ss', STACK_SEG), ('sp', sp), ('ds', ds), ('cs', CODE_SEG), ('eflags', 0x202),
                        ('di', di), ('si', rng.randrange(65536)), ('bp', 0x1234)):
        machine.set_reg(name, value)
    until = STUB_SEG * 16 + STUB
    machine.uc.emu_start(CODE_SEG * 16 + START, until, count=2000)
    if machine.reg('cs') * 16 + machine.reg('ip') != until:
        return None                                  # tile_draw was not reached
    top = machine.reg('sp')
    args = [machine.word(STACK_SEG, top + 4 + 2 * i) for i in range(4)]
    return args, [number, x >> 3, y]


def stores_of_kind():
    """Every value the C source stores in Widget.normal/selected/pressed."""
    values = set()
    for path in (ROOT / 'src/dune2').rglob('*.c'):
        if path.name == 'menulist.c':   # its `selected` is a line of a text menu (MenuList)
            continue
        text = path.read_text(encoding='latin1')
        values.update(m.strip() for m in re.findall(r'(?:->|\.)(?:normal|selected|pressed)\s*=\s*([^;=]+);', text))
    return values


def main():
    machine = Machine()
    machine.write(CODE_SEG, 0, overlay_code())
    rng = random.Random(7)
    cases = 0
    for di in [0, 1, 0xF, 0x10, 0xFFFF] + [rng.randrange(65536) for _ in range(995)]:
        result = run(machine, rng, di, False)
        if result is None or result[0][:3] != result[1] or result[0][3] != di:
            sys.exit('FAIL: case %d, DI %04X: %r' % (cases, di, result))
        cases += 1
    print('ui_widget_draw kind 3 (4049:0729): %d cases, the fourth argument is the DI of the caller' % cases)
    mutated = run(machine, rng, 5, True)
    print('  another kind of widget: tile_draw %s' % ('not reached, rejected' if mutated is None
                                                     else 'REACHED, FAIL'))
    allowed = {'WIDGET_DRAW_SPRITE', 'WIDGET_DRAW_ROUTINE', 'WIDGET_DRAW_TEXT', 'WIDGET_DRAW_NONE', 'mode'}
    values = stores_of_kind()
    print('  kinds stored by the source: %s; %s' % (', '.join(sorted(values)),
          'none is the tile kind' if values <= allowed else 'UNEXPECTED, FAIL'))
    sys.exit(0 if mutated is None and values <= allowed else 1)


if __name__ == '__main__':
    main()
