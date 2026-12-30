#!/usr/bin/env python3
"""src/native/dos/ui/stiprect.c against stiprect.asm under the emulator.
Build and memory helpers: sprite_check.py."""
import ctypes as C
import random

import slots
from sprite_check import (ROOT, PAGE, Difference, Machine, Writes, build, noise, setup, signed, untouched)


class Stipple:
    def __init__(self, defines=()):
        self.lib = lib = build([ROOT / 'src/native/dos/ui/stiprect.c'], defines, name='stiprect')
        self.m = Machine()
        self.b = setup(self.m, lib)
        self.writes = Writes(self.m)
        lib.stipple.argtypes = [C.c_int16] * 4 + [C.c_uint16]

    def one(self, color, x, y, width, height, mode=3, page=2):
        m = self.m
        C.c_int16.in_dll(self.lib, 'graphics_mode').value = mode
        C.c_int16.in_dll(self.lib, 'page_selected').value = page
        m.set_word(*m.symbol('_graphics_mode'), mode)
        m.set_word(*m.symbol('_page_selected'), page)
        m.call('_stipple', x & 0xffff, y & 0xffff, width & 0xffff, height & 0xffff, color,
               limit=80_000_000)
        self.lib.stipple(x, y, width, height, color)
        self.b[PAGE].compare(m, 'x %d y %d %dx%d mode %d page %d' % (x, y, width, height, mode, page))
        self.writes.check([(PAGE * 16, 0x10000)])

    def run(self, rng, cases, part=0, parts=1):
        """All cases, or of the groups of 32, each with a page of its own,
        every one that is `part` of `parts`: the random numbers of the
        others are drawn all the same, so each case is the same as in one run."""
        def value(limit):
            return signed(rng.choice((0, 1, -1, 2, limit - 1, limit, limit + 1, -limit,
                                      rng.randrange(-40, limit + 40), 32767, -32768)) & 0xffff)

        done = 0
        for n in range(cases):
            mine = n // 32 % parts == part
            if n % 32 == 0:
                page = noise(rng, 0x10000)
                if mine:
                    self.b[PAGE].load(self.m, page)
            x, width = value(320), value(320)
            y, height = value(200), value(200)
            if 200 <= y < 320 and height > 0:       # the defect: run apart
                y = 199
            if y >= 0 and height > 0 and y + height > 32767:
                height = 200                        # wraps: in defect()
            mode, page, color = rng.choice((3, 3, 3, 3, 3, 2, 0)), rng.choice((2, 3, 18)), rng.randrange(0x10000)
            if mine:
                self.one(color, x, y, width, height, mode, page)
                done += 1
        return done

    def defect(self, rng):
        cases = ((0, 200, 320, 1), (5, 200, 7, 10), (10, 201, 8, 1), (-3, 250, 30, 4),
                 (319, 319, 1, 1), (300, 207, 100, 300), (10, 100, 3, 32767))
        for x, y, width, height in cases:
            self.b[PAGE].load(self.m, noise(rng, 0x10000))
            self.one(rng.randrange(0x10000), x, y, width, height)
        return len(cases)


PARTS = 8


def part(number):
    s = Stipple()
    cases = s.run(random.Random(1), 2000, number, PARTS)
    untouched(s.lib, s.b)
    return cases


def main():
    print('%-22s %d cases equal' % ('stipple', sum(slots.each([(part, number) for number in range(PARTS)]))))
    s = Stipple()
    print('%-22s %d cases of y 200..319 or y + height past 32767 equal' % ('stipple',
                                                                    s.defect(random.Random(2))))
    untouched(s.lib, s.b)
    try:
        Stipple(['STIPRECT_MUTATE_LIMIT=200']).defect(random.Random(2))
    except Difference as error:
        print('rejection: a y limit of 200 is rejected (%s...)' % str(error)[:50])
    else:
        raise SystemExit('rejection check failed: the mutated C passed')


if __name__ == '__main__':
    main()
