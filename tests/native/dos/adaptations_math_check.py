#!/usr/bin/env python3
"""The two entries of adaptations.json for game/math.c (whole functions that
were assembly), against the original functions, both compiled by Borland C++
(DOSBox)."""
import sys

from adaptations_text import adapted
from inline_borland import compare, lines

PROGRAM = r'''#include <stdio.h>
@BODY@
static const unsigned edges[] = {
    0, 1, 2, 3, 127, 128, 129, 254, 255, 256, 257, 511, 512, 1000, 0x0fffU,
    0x1000U, 0x3fffU, 0x4000U, 0x7ffeU, 0x7fffU, 0x8000U, 0x8001U, 0xfefeU,
    0xfeffU, 0xff00U, 0xff01U, 0xfffeU, 0xffffU};
#define EDGES (sizeof edges / sizeof edges[0])
static void one(unsigned a, unsigned b)
{
    printf("%u %u %u %u\n", a, b, Fixed_To_Cardinal(a, b),
           Cardinal_To_Fixed(a, b));
}
int main(void)
{
    unsigned long state = 12345UL;
    int i, j;
    for (i = 0; i < EDGES; i++)
        for (j = 0; j < EDGES; j++) one(edges[i], edges[j]);
    for (i = 0; i < 6000; i++) {
        unsigned a, b;
        state = state * 1103515245UL + 12345UL;
        a = (unsigned)(state >> 16);
        state = state * 1103515245UL + 12345UL;
        b = (unsigned)(state >> 16);
        /* a third of the cases with small numbers, where the results are not
         * all FFFFh */
        if (i % 3 == 1) a >>= 8;
        if (i % 3 == 2) b >>= 8;
        one(a, b);
    }
    return 0;
}
'''


def main():
    original = lines('game/math.c', 85, 108) + lines('game/math.c', 117, 155)
    new = (adapted('game/math.c', 85, 108, 'small-9a-1') +
           adapted('game/math.c', 117, 155, 'small-9a-2'))
    mutated = new.replace('128UL', '127UL').replace('(v + 1UL) >> 1', 'v >> 1')
    assert mutated.count('127UL') == 1 and 'v >> 1' in mutated
    ok = compare('math.c:85..155', PROGRAM, original, new, mutated, '-ml -y -i64')
    sys.exit(0 if ok else 1)


if __name__ == '__main__':
    main()
