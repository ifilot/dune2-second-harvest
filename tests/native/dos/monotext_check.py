#!/usr/bin/env python3
"""The console of src/native/dos against monotext.asm under the 8086
emulator: after each call the 64 KiB at B000h and the bytes sent to the
ports are compared.

  python3 tests/native/dos/monotext_check.py"""
import ctypes
import random
import sys
from ctypes import c_char_p, c_int16, c_uint32
from pathlib import Path

from decode_check import NATIVE, Machine, build, differ

STUBS = Path(__file__).with_name('monotext_stubs.c')
TEXT = 0xc000


def load(name, defines=()):
    lib = build(name, [NATIVE / 'engine/text/monotext.c', STUBS], defines)
    lib.console_box.argtypes = (c_int16,) * 6
    lib.console_print_at.argtypes = (c_char_p, c_int16, c_int16, c_int16)
    lib.console_print.argtypes = (c_char_p,)
    return lib


def check(lib, quick=False):
    m = Machine()
    rng = random.Random(0x294a)
    memory = (ctypes.c_char * 0x10000).from_address(
        ctypes.addressof((ctypes.c_char * 0x110000).in_dll(lib, 'dos_memory')) + 0xb0000)
    count = c_uint32.in_dll(lib, 'port_count')
    ports = (c_uint32 * 0x100000).in_dll(lib, 'port_log')
    start = rng.randbytes(0x10000)
    ctypes.memmove(memory, start, len(start))
    m.write(0xb000, 0, start)
    done = dict(console_clear=0, console_box=0, console_print_at=0, console_print=0)

    def text():
        data = bytes(rng.choice((13, 65, rng.randrange(1, 256))) for _ in range(
            rng.choice((0, 1, rng.randrange(20), rng.randrange(300)))))
        m.write(TEXT, 0, data + b'\0')
        return data

    for i in range(60 if quick else 2000):
        kind = rng.choice(('console_print_at',) * 4 + ('console_print',) * 3 + ('console_box',) * 2
                          + ('console_clear',))
        column = rng.choice((0, 1, 79, 80, -1, rng.randrange(80), rng.randrange(-300, 300)))
        row = rng.choice((0, 1, 23, 24, 25, -1, rng.randrange(25), rng.randrange(-300, 300)))
        del m.ports_out[:]
        count.value = 0
        if kind == 'console_clear':
            lib.console_clear()
            args = ()
        elif kind == 'console_box':
            args = (column, row,
                    rng.choice((0, 1, 2, 3, 80, rng.randrange(100))),
                    rng.choice((0, 1, 2, 3, 25, rng.randrange(40))),
                    rng.randrange(-200, 300), rng.randrange(-8, 8))
            lib.console_box(*args)
        elif kind == 'console_print':
            data = text()
            args = (0, TEXT)
            lib.console_print(data)
        else:
            data = text()
            attribute = rng.randrange(300)
            if rng.random() < 0.05:
                args = (0, 0, column, row, attribute)
                lib.console_print_at(None, column, row, attribute)
            else:
                args = (0, TEXT, column, row, attribute)
                lib.console_print_at(data, column, row, attribute)
        m.call('_' + kind, *[a & 0xffff for a in args])
        label = 'case %d %s %s' % (i, kind, args)
        got = [(v >> 8, 1, v & 0xff) for v in ports[:count.value]]
        assert got == m.ports_out, (label, 'ports', got[:8], m.ports_out[:8])
        differ(label, memory.raw, m.read(0xb000, 0, 0x10000))
        done[kind] += 1
    return done


def main():
    for name, cases in check(load('monotext')).items():
        print('%s: %d calls equal, screen and ports' % (name, cases))
    try:
        check(load('monotext_mutant', ['MONO_TEXT_ROWS=24']), quick=True)
    except AssertionError:
        print('rejection: a screen of 24 rows is detected')
    else:
        sys.exit('rejection check FAILED: the mutant was accepted')


if __name__ == '__main__':
    main()
