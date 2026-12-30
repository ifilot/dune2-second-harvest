#!/usr/bin/env python3
"""src/native/dos/engine/video/remap.c against remap.asm under the
emulator. Build and memory helpers: sprite_check.py."""
import ctypes as C
import random
import struct

from sprite_check import (VIDEO, DATA, PAGE, SHADOW, Buffer, Difference, Machine, Writes,
                          build, noise, setup, signed, untouched)


class Remap:
    def __init__(self, defines=()):
        self.lib = lib = build([VIDEO / 'remap.c'], defines, name='remap')
        self.m = Machine()
        self.b = setup(self.m, lib)
        self.writes = Writes(self.m)
        lib.sprite_colors_remap.argtypes = [C.c_void_p, C.c_void_p]
        lib.page_rect_remap.argtypes = [C.c_int16] * 5 + [C.c_void_p]

    def colours(self, rng, cases):
        m, data = self.m, self.b[DATA]
        data.load(m, noise(rng, 0x10000))
        for n in range(cases):
            sprite, table = rng.randrange(0x2000), rng.choice((0x3000, 0x2000))
            if n % 7 == 0:          # the table overlaps the colours
                table = sprite + rng.randrange(-200, 20) & 0xffff
                table = min(table, 0xff00)
            data.load(m, bytes((rng.randrange(256),)) + noise(rng, 29), sprite)
            null = rng.choice((0, 0, 0, 0, 1, 2))
            m.call('_sprite_colors_remap', *((0, 0) if null == 1 else (sprite, DATA)),
                   *((0, 0) if null == 2 else (table, DATA)))
            self.lib.sprite_colors_remap(None if null == 1 else data.address(sprite),
                                         None if null == 2 else data.address(table))
            data.compare(m, 'data, sprite %04X table %04X null %d' % (sprite, table, null))
        self.writes.check([(DATA * 16, 0x10000)])
        return cases

    def rect(self, rng, cases):
        m, b = self.m, self.b
        for n in range(cases):
            if n % 32 == 0:
                for seg in (DATA, SHADOW, PAGE):
                    b[seg].load(m, noise(rng, 0x10000))
            x = rng.choice((0, 1, 319, -1, rng.randrange(320)))
            y = rng.choice((0, 1, 199, 200, rng.randrange(200)))
            width = rng.choice((1, 2, 320, 321, rng.randint(1, 100)))
            height = rng.choice((1, 2, rng.randint(1, 30)))
            if n in (5, 6):         # 0 counts as 65536
                width, height = (0, 1) if n == 5 else (1, 0)
            # an odd or even slot of the pair: both give the odd one
            slot = rng.choice((2, 3, 18, 19))
            table = rng.randrange(0x100)
            target = DATA
            if n % 5 == 0:          # the table lies in the page
                target, table = SHADOW, rng.randrange(0x2000)
            null = n % 11 == 0
            m.call('_page_rect_remap', x & 0xffff, y, width, height, slot,
                   *((0, 0) if null else (table, target)))
            self.lib.page_rect_remap(x, y, signed(width), signed(height), slot,
                                     None if null else b[target].address(table))
            what = 'x %d y %d %dx%d slot %d table %04X:%04X null %d' % (
                x, y, width, height, slot, target, table, null)
            for seg in (SHADOW, PAGE, DATA):
                b[seg].compare(m, what)
            self.writes.check([(SHADOW * 16, 0x10000)])
        return cases


def main():
    r = Remap()
    print('%-22s %d cases equal' % ('sprite_colors_remap', r.colours(random.Random(1), 2000)))
    print('%-22s %d cases equal' % ('page_rect_remap', r.rect(random.Random(2), 1500)))
    untouched(r.lib, r.b)
    try:
        Remap(['REMAP_MUTATE_COUNT=15']).colours(random.Random(1), 100)
    except Difference as error:
        print('rejection: 15 colours in place of 16 are rejected (%s...)' % str(error)[:50])
    else:
        raise SystemExit('rejection check failed: the mutated C passed')


if __name__ == '__main__':
    main()
