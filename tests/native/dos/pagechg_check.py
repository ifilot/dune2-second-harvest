#!/usr/bin/env python3
"""src/native/dos/engine/video/pagechg.c against pagechg.asm under the
emulator. Build and memory helpers: sprite_check.py."""
import ctypes as C
import random

from sprite_check import (VIDEO, COVER, DATA, PAGE, PRIORITY, SCREEN, SHADOW, Difference, Machine, Writes,
                          build, noise, setup, untouched)


class Pages:
    def __init__(self, defines=()):
        self.lib = lib = build([VIDEO / 'pagechg.c'], defines, name='pagechg')
        self.m = Machine()
        self.b = setup(self.m, lib)
        self.writes = Writes(self.m)
        lib.page_show_changes.argtypes = [C.c_int16] * 3 + [C.c_void_p]

    def run(self, rng, cases):
        m, b = self.m, self.b
        for n in range(cases):
            y = rng.choice((0, 1, 199, rng.randrange(200)))
            height = rng.choice((0, 1, 2, 200 - y, rng.randint(0, 200 - y)))
            page = rng.choice((0, 2, 2, 3, 5, 7))
            at = rng.randrange(0x400)
            base = noise(rng, 0x10000)
            b[SCREEN].load(m, noise(rng, 0x10000))
            for seg in (PAGE, SHADOW, DATA, PRIORITY, COVER):
                b[seg].load(m, base)
            source = {0: SCREEN, 2: PAGE, 3: SHADOW, 5: PRIORITY, 7: COVER}[page]
            if page == 0:
                b[SCREEN].load(m, base)
            # a shadow of its own that differs from the page in some words
            shadow = bytearray(base[y * 320:y * 320 + height * 320])
            changes = rng.choice((0, 1, 3, 200, len(shadow)))
            for _ in range(changes if shadow else 0):
                shadow[rng.randrange(len(shadow))] ^= rng.randrange(1, 256)
            if shadow and n % 4 == 0:       # only the last word differs
                shadow = bytearray(base[y * 320:y * 320 + height * 320])
                shadow[-rng.randint(1, 2)] ^= 1
            b[DATA].load(m, bytes(shadow), at)
            m.call('_page_show_changes', y, height, page, at, DATA)
            self.lib.page_show_changes(y, height, page, b[DATA].address(at))
            what = 'y %d height %d page %d' % (y, height, page)
            for seg in (SCREEN, source, DATA):
                b[seg].compare(m, what)
            self.writes.check([(SCREEN * 16, 0x10000), (DATA * 16, 0x10000)])
        return cases


def main():
    p = Pages()
    print('%-22s %d cases equal' % ('page_show_changes', p.run(random.Random(1), 1200)))
    untouched(p.lib, p.b)
    try:
        Pages(['PAGECHG_MUTATE_LAST=1']).run(random.Random(1), 100)
    except Difference as error:
        print('rejection: copying a difference in the last word is rejected (%s...)' % str(error)[:50])
    else:
        raise SystemExit('rejection check failed: the mutated C passed')


if __name__ == '__main__':
    main()
