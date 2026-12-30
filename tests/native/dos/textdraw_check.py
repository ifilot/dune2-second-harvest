#!/usr/bin/env python3
"""text_draw_backend of src/native/dos against textdraw.asm under the 8086
emulator. The two driver routines it calls are replaced on both sides by
stubs that write down their arguments; these calls and the two colour bytes
are compared.

  python3 tests/native/dos/textdraw_check.py"""
import ctypes
import random
import sys
from ctypes import c_char_p, c_int16, c_int32, c_uint32, c_void_p
from pathlib import Path

from decode_check import NATIVE, Machine, build, members

STUBS = Path(__file__).with_name('textdraw_stubs.c')
FONT, TEXT, CODE = 0xa000, 0xb000, 0xc000


def load(name, defines=()):
    lib = build(name, [NATIVE / 'engine/text/textdraw.c', STUBS], defines)
    lib.text_draw_backend.argtypes = (c_char_p, c_int16, c_int16, c_int16, c_int16)
    return lib


def check(lib, fonts, quick=False):
    m = Machine()
    rng = random.Random(0x29ee)
    log = []

    def stack(i):
        return m.word(m.reg('ss'), m.reg('sp') + 4 + 2 * i)

    def on_colors(_m):
        off, seg = stack(0), stack(1)
        log.extend((1, m.word(seg, off), stack(2), stack(3)))

    m.on_int = {0x60: on_colors, 0x61: lambda _m: log.extend((2, stack(0), stack(1), stack(2)))}
    m.write(CODE, 0, b'\xcd\x60\xcb\xcd\x61\xcb')
    for name, offset in (('_glyph_colors_range_set', 0), ('_glyph_draw', 3)):
        seg, off = m.symbol(name)
        m.write(seg, off, bytes((offset, 0, CODE & 0xff, CODE >> 8)))

    memory = ctypes.create_string_buffer(0x20000)
    pointer = c_void_p.in_dll(lib, 'font_current')
    count = c_uint32.in_dll(lib, 'call_count')
    calls = (c_int32 * 0x40000).in_dll(lib, 'call_log')
    colors = (ctypes.c_uint8 * 2).in_dll(lib, 'text_draw_colors')
    cases = glyphs = 0
    for i in range(100 if quick else 3000):
        font = rng.choice(fonts)
        at = rng.choice((0, rng.randrange(64)))
        block = (bytes(at) + font).ljust(0x10000, b'\0')
        ctypes.memmove(memory, block, 0x10000)
        m.write(FONT, 0, block)
        present = rng.random() > 0.02
        pointer.value = ctypes.addressof(memory) + at if present else None
        far = (at, FONT) if present else (0, 0)
        seg, off = m.symbol('_font_current')
        m.set_word(seg, off, far[0])
        m.set_word(seg, off + 2, far[1])
        base = rng.choice((-2, -1, 0, 0, 1, 7, 320, -40))
        spacing = rng.choice((-2, 0, 0, 1, 3, 50, -20))
        for name, value in (('width_base', base), ('font_line_spacing', spacing)):
            c_int16.in_dll(lib, name).value = value
            m.set_word(*m.symbol('_' + name), value)
        length = rng.choice((0, 1, rng.randrange(30), rng.randrange(400)))
        text = bytes(rng.choice((13, rng.randrange(32, 127), rng.randrange(1, 256),
                                 rng.randrange(32, 127))) for _ in range(length))
        x, y = (rng.choice((-5, 0, 1, 100, 319, 320, 30000, -32768, rng.randrange(-10, 330))),
                rng.choice((-5, 0, 1, 100, 199, 200, 30000, -32768, rng.randrange(-10, 210))))
        fg, bg = rng.randrange(-300, 300), rng.randrange(256)
        m.write(TEXT, 5, text + b'\0')
        del log[:]
        count.value = 0
        lib.text_draw_backend(text, x, y, fg, bg)
        m.call('_text_draw_backend', 5, TEXT, x & 0xffff, y & 0xffff, fg & 0xffff, bg)
        label = 'case %d: %r at %d,%d' % (i, text, x, y)
        got = calls[:count.value]
        assert got == log, (label, got[:16], log[:16])
        assert bytes(colors) == m.read(*m.symbol('_text_draw_colors'), 2), (label, 'colours')
        cases += 1
        glyphs += sum(1 for k in log[::4] if k == 2)
    return cases, glyphs


def main():
    fonts = [body for _name, body in members('FNT')]
    cases, glyphs = check(load('textdraw'), fonts)
    print('text_draw_backend: %d cases with the %d fonts of the game equal, %d glyph calls' % (
        cases, len(fonts), glyphs))
    try:
        check(load('textdraw_mutant', ['TEXTDRAW_SCREEN_WIDTH=319']), fonts, quick=True)
    except AssertionError:
        print('rejection: a screen of 319 pixels is detected')
    else:
        sys.exit('rejection check FAILED: the mutant was accepted')


if __name__ == '__main__':
    main()
