#!/usr/bin/env python3
"""src/native/dos/engine/video/palstep.c against palstep.asm under the
emulator: the port writes in order, the port reads of the retrace wait, the
cache and the palette. Build and memory helpers: sprite_check.py."""
import ctypes as C
import random

from sprite_check import (VIDEO, DATA, SHIM, Buffer, Difference, Machine, Writes, build, noise,
                          untouched)

PORTS = r'''
uint8_t shim_retrace[65536];    /* the answers of port 3DAh, repeating */
uint32_t shim_reads, shim_outs, shim_log[8192];
uint8_t dos_inportb(uint16_t port)
{
    if (port != 0x3da) __builtin_trap();
    return shim_retrace[shim_reads++ & 0xffff];
}
void dos_outportb(uint16_t port, uint8_t value)
{
    shim_log[shim_outs++ & 8191] = (uint32_t)port << 16 | value;
}
'''


class Palette:
    def __init__(self, defines=()):
        self.lib = lib = build([VIDEO / 'palstep.c'], defines, SHIM + PORTS, 'palstep')
        self.m = m = Machine()
        self.data = Buffer(lib, DATA)
        self.writes = Writes(m)
        lib.palette_transfer.argtypes = [C.c_void_p, C.c_int16, C.c_int16]
        lib.palette_step_color.argtypes = [C.c_void_p, C.c_int16, C.c_int16]
        lib.palette_step_color.restype = C.c_int16
        self.cache = (C.c_uint8 * 768).in_dll(lib, 'mode3_palette_cache')
        self.cache_at = m.symbol('_mode3_palette_cache')
        if bytes(self.cache) != m.read(*self.cache_at, 768):
            raise Difference('the initial cache differs')

    def transfer(self, rng, cases):
        m, data, lib = self.m, self.data, self.lib
        reads = C.c_uint32.in_dll(lib, 'shim_reads')
        outs = C.c_uint32.in_dll(lib, 'shim_outs')
        log = (C.c_uint32 * 8192).in_dll(lib, 'shim_log')
        retrace = (C.c_uint8 * 65536).in_dll(lib, 'shim_retrace')
        palette = bytearray(noise(rng, 768))
        total = 0
        for n in range(cases):
            kind = rng.randrange(6) if n > 3 else n
            if kind == 0:
                palette = bytearray(b & 63 for b in noise(rng, 768))
            elif kind == 1:         # as the cache is: nothing to send
                palette = bytearray(self.cache)
            elif kind == 2:         # one byte, often at an end
                palette[rng.choice((0, 1, 2, 767, 766, 765, rng.randrange(768)))] ^= 1
            elif kind == 3:         # a few spread bytes
                for _ in range(rng.randint(2, 8)):
                    palette[rng.randrange(768)] = rng.randrange(64)
            elif kind == 4:         # a range, about one or two chunks long
                at = rng.randrange(500)
                for i in range(at, min(768, at + rng.choice((255, 256, 258, 259, 300, 516, 517)))):
                    palette[i] ^= 1
            status = rng.randrange(0x10000)
            answers = bytes(rng.choice((0, 8, 0, 8, 1, 0xf7, 0xff)) for _ in range(251))
            answers = (answers + b'\x00\x08') * 260
            answers = answers[:65536]
            C.memmove(retrace, answers, len(answers))
            C.c_int16.in_dll(lib, 'retrace_status').value = C.c_int16(status).value
            m.set_word(*m.symbol('_retrace_status'), status)
            at = rng.randrange(0x1000)
            data.load(m, bytes(palette), at)
            position = [0]

            def on_in(port, size):
                assert port == 0x3da and size == 1
                position[0] += 1
                return answers[(position[0] - 1) & 0xffff]

            m.on_in, m.ports_out = on_in, []
            reads.value = outs.value = 0
            m.call('_palette_transfer', at, DATA, rng.randrange(256), rng.randrange(256))
            lib.palette_transfer(data.address(at), 0, 255)
            want = [p << 16 | v for p, _size, v in m.ports_out]
            got = list(log[:outs.value])
            what = 'case %d kind %d' % (n, kind)
            if got != want or reads.value != position[0]:
                raise Difference('%s: %d writes and %d reads, original %d and %d' % (
                    what, len(got), reads.value, len(want), position[0]))
            if bytes(self.cache) != m.read(*self.cache_at, 768):
                raise Difference(what + ': cache differs')
            data.compare(m, what)
            self.writes.check([(self.cache_at[0] * 16 + self.cache_at[1], 768)])
            total += len(got)
        return cases, total

    def step(self, rng, cases):
        m, data = self.m, self.data
        for n in range(cases):
            at = 0x2000 + rng.randrange(0x100)
            palette = noise(rng, 768)
            if n % 2:               # near values: all of -1, 0, +1
                palette = bytes(rng.choice((0, 1, 2, 62, 63, 255)) for _ in range(768))
            data.load(m, palette, at)
            color = rng.choice((0, 255, rng.randrange(256), rng.randrange(-20, 0) if n % 9 == 0 else 1))
            goal = rng.choice((0, 255, color, rng.randrange(256)))
            want = m.call('_palette_step_color', at, DATA, color & 0xffff, goal & 0xffff)[0]
            got = self.lib.palette_step_color(data.address(at), color, goal) & 0xffff
            what = 'color %d goal %d' % (color, goal)
            if got != want:
                raise Difference('%s: returns %d, original %d' % (what, got, want))
            data.compare(m, what)
            self.writes.check([(DATA * 16, 0x10000)])
        return cases


def main():
    p = Palette()
    print('%-22s %d cases equal (%d port writes in order, same count of 3DAh reads)' % (
        ('palette_transfer',) + p.transfer(random.Random(1), 1200)))
    print('%-22s %d cases equal' % ('palette_step_color', p.step(random.Random(2), 3000)))
    untouched(p.lib, [DATA])
    try:
        Palette(['PALSTEP_MUTATE_CHUNK=0x105']).transfer(random.Random(1), 100)
    except Difference as error:
        print('rejection: a chunk of 87 colours is rejected (%s...)' % str(error)[:50])
    else:
        raise SystemExit('rejection check failed: the mutated C passed')


if __name__ == '__main__':
    main()
