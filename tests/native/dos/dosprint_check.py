#!/usr/bin/env python3
"""dos_print of src/native/dos against dosprint.asm under the 8086 emulator:
the bytes handed to INT 21h function 06h are compared with those handed to
dos_direct_console.

  python3 tests/native/dos/dosprint_check.py"""
import ctypes
import random
import sys
from ctypes import c_char_p, c_uint32
from pathlib import Path

from decode_check import NATIVE, Machine, build

STUBS = Path(__file__).with_name('dosprint_stubs.c')
TEXT = 0xc000


def load(name, defines=()):
    lib = build(name, [NATIVE / 'engine/text/dosprint.c', STUBS], defines)
    lib.dos_print.argtypes = (c_char_p,)
    return lib


def check(lib, quick=False):
    m = Machine()
    rng = random.Random(0x2719)
    sent = []

    def int21(machine):
        assert machine.reg('ah') == 6, 'function %02X' % machine.reg('ah')
        sent.append(machine.reg('dl'))

    m.on_int = {0x21: int21}
    count = c_uint32.in_dll(lib, 'printed_count')
    printed = (ctypes.c_uint8 * 0x20000).in_dll(lib, 'printed')
    texts = [b'', b'\xff', bytes(range(1, 256)), b'A' * 40000]
    texts += [bytes(rng.randrange(1, 256) for _ in range(rng.randrange(200))) for _ in range(20 if quick else 1000)]
    for i, text in enumerate(texts):
        at = rng.randrange(16)
        m.write(TEXT, at, text + b'\0')
        del sent[:]
        count.value = 0
        lib.dos_print(text)
        m.call('_dos_print', at, TEXT)
        assert list(printed[:count.value]) == sent, ('case', i)
    return len(texts), sum(map(len, texts))


def main():
    print('dos_print: %d texts, %d bytes, equal' % check(load('dosprint')))
    try:
        check(load('dosprint_mutant', ['DOSPRINT_END=13']), quick=True)
    except AssertionError:
        print('rejection: a text that ends at a carriage return is detected')
    else:
        sys.exit('rejection check FAILED: the mutant was accepted')


if __name__ == '__main__':
    main()
