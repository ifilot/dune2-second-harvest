#!/usr/bin/env python3
"""The inline assembly of game/mapview.c.

Lines 870..900 (image_for_house): the block's bytes in the reference image,
05C2:1910..193B, run under the emulator against the helper of
src/native/dos/replace/game/mapview.c.
Lines 918..934 (position_view_pixel): the original lines and the plain C
replacement, both compiled by Borland C++ (DOSBox).
"""
import ctypes
import os
import random
import subprocess
import sys
from pathlib import Path

from inline_borland import ROOT, compare, in_table, lines

sys.path.insert(0, str(ROOT / 'tools'))
from dune2_port_emu import LOAD, STACK_SEG, Machine  # noqa: E402

CALL = '        mapview_copy_house_colors(from, to, shift);\n'
PLACE = ('    x = ((unsigned)position >> 4) - ((view_wanted & 0x3f) << 4);\n'
         '    y = ((unsigned)(position >> 16) >> 4) - ((view_wanted & 0xfc0) >> 2);\n')
START, END = 0x1910, 0x193C
SEGMENT = 0x05C2

PROGRAM = r'''#include <stdio.h>
typedef unsigned long Position;
int view_wanted;
static void run(Position position)
{
    int x, y;
@BODY@    printf("%lu %d %d %d\n", position, view_wanted, x, y);
}
static unsigned long state = 7;
static unsigned word(void)
{
    static const unsigned edge[] = {0, 1, 15, 16, 0x7fff, 0x8000U, 0xffffU,
                                    0x3f00U, 0x4000U};
    state = state * 1103515245UL + 12345UL;
    if ((state >> 24) % 4 == 0) return edge[(state >> 8) % 9];
    return (unsigned)(state >> 12);
}
int main(void)
{
    int i;
    for (i = 0; i < 2000; i++) {
        unsigned low = word(), high = word();
        view_wanted = i < 1000 ? (int)(word() & 0xfff) : (int)word();
        run(((unsigned long)high << 16) | low);
    }
    return 0;
}
'''


def helper(mutate):
    out = Path(os.environ.get('DUNE2_PORT_BUILD', ROOT / 'build/dune2/rtl/inline'))
    out.mkdir(parents=True, exist_ok=True)
    library = out / ('mapview%s.so' % ('_mutate' if mutate else ''))
    cost = out / 'cost.c'           # services.c and machine.c are not linked here
    cost.write_text('unsigned dos_cycles;\n')
    subprocess.run([os.environ.get('CC', 'gcc'), '-shared', '-fPIC', '-fsigned-char', '-O1', '-Wall', '-Wextra',
                    str(cost), *(['-DMUTATE'] if mutate else []), str(ROOT / 'src/native/dos/replace/game/mapview.c'),
                    '-o', str(library)], check=True)
    function = ctypes.CDLL(str(library)).mapview_copy_house_colors
    function.argtypes = [ctypes.c_void_p, ctypes.c_void_p, ctypes.c_int16]
    function.restype = None
    return function


def original(machine, segment, source, destination, shift):
    """Run the block with the frame the function has: from at [bp-0Ah], to at
    [bp-0Eh], shift at [bp-6]."""
    bp = 0x8000
    for at, value in ((-0x0A, source), (-0x08, segment), (-0x0E, destination), (-0x0C, segment),
                      (-0x06, shift & 0xFFFF)):
        machine.set_word(STACK_SEG, bp + at, value)
    before = {'ax': 0x1111, 'bx': 0x2222, 'cx': 0x3333, 'si': 0x4444, 'di': 0x5555, 'es': 0x6666,
              'ds': machine.dgroup, 'ss': STACK_SEG, 'bp': bp, 'sp': bp - 0x40,
              'cs': LOAD + SEGMENT, 'eflags': 0x202}
    for name, value in before.items():
        machine.set_reg(name, value)
    base = (LOAD + SEGMENT) * 16
    machine.uc.emu_start(base + START, base + END, count=1000)
    if machine.reg('cs') * 16 + machine.reg('ip') != base + END:
        raise RuntimeError('the block did not reach its end')
    for name in ('ax', 'bx', 'cx', 'si', 'di', 'es', 'ds', 'bp', 'sp'):
        if machine.reg(name) != before[name]:
            raise RuntimeError('the block changed ' + name)


def cases():
    rng = random.Random(1992)
    interesting = [0x00, 0x7F, 0x80, 0x8F, 0x90, 0x91, 0x97, 0x98, 0x99, 0xFE, 0xFF]
    for shift in [0, 16, 32, 48, 64, 80, 96, 112, 0x68, 0x70, 0x100, -16, 0x7FFF, -0x8000]:
        yield bytes((interesting * 6)[:64]), 0, 40, shift
    for _ in range(3000):
        data = bytes(rng.choice(interesting) if rng.random() < .5 else rng.randrange(256) for _ in range(64))
        source = rng.randrange(0, 48)
        # one case in four overlaps source and destination
        destination = source + rng.randrange(-source, 48 - source) if rng.random() < .25 else rng.randrange(0, 48)
        shift = (rng.randrange(8) << 4) if rng.random() < .7 else rng.randrange(-32768, 32768)
        yield data, source, destination, shift


def colors(function):
    machine = Machine()
    segment = machine.alloc(8)
    count = 0
    for data, source, destination, shift in cases():
        machine.write(segment, 0, data)
        original(machine, segment, source, destination, shift)
        buffer = ctypes.create_string_buffer(data, len(data))
        address = ctypes.addressof(buffer)
        function(address + source, address + destination, shift)
        count += 1
        if machine.read(segment, 0, len(data)) != buffer.raw:
            return count, False
    return count, True


def main():
    in_table(CALL, PLACE)
    count, same = colors(helper(False))
    print('mapview_copy_house_colors (mapview.c:870..900): %d cases, %s' %
          (count, 'identical' if same else 'DIFFERENT at case %d, FAIL' % count))
    _, mutated_same = colors(helper(True))
    print('  -DMUTATE: %s' % ('NOT DETECTED, FAIL' if mutated_same else 'rejected'))
    ok = same and not mutated_same
    ok &= compare('mapview.c:918..934', PROGRAM, lines('game/mapview.c', 918, 934), PLACE,
                  PLACE.replace('0xfc0) >> 2', '0xfc0) >> 3'), '-ml -y')
    sys.exit(0 if ok else 1)


if __name__ == '__main__':
    main()
