#!/usr/bin/env python3
"""The inline assembly of game/script.c, lines 96..113 and 212..213, against
its replacement, both compiled by Borland C++ (DOSBox)."""
import sys

from inline_borland import compare, in_table, lines

STORE = '    image->owns_storage = !storage;\n'
TEST = '    if (state->detour) return;\n'

PROGRAM_STORE = r'''#include <stdio.h>
#include <dos.h>
#include "script.h"
static struct { unsigned before; ScriptImage image; unsigned after; } block;
static void run(ScriptImage far *image, void far *storage)
{
@BODY@}
static unsigned long state = 1;
static unsigned word(void)
{
    static const unsigned edge[] = {0, 1, 0xffffU, 0x8000U, 0xa000U};
    state = state * 1103515245UL + 12345UL;
    if ((state >> 20) % 3 == 0) return edge[(state >> 8) % 5];
    return (unsigned)(state >> 16);
}
int main(void)
{
    int n, i;
    unsigned seg, off;
    for (n = 0; n < 600; n++) {
        unsigned char far *p = (unsigned char far *)&block;
        seg = n < 4 ? n / 2 : word();
        off = n < 4 ? n % 2 : word();
        for (i = 0; i < sizeof block; i++) p[i] = (unsigned char)(n + i * 7);
        run(&block.image, MK_FP(seg, off));
        printf("%u %u:", seg, off);
        for (i = 0; i < sizeof block; i++) printf(" %02x", p[i]);
        printf("\n");
    }
    return 0;
}
'''

PROGRAM_TEST = r'''#include <stdio.h>
#include "script.h"
static int reached;
static Script script;
static void run(Script far *state)
{
@BODY@    reached++;
}
int main(void)
{
    int n;
    for (n = 0; n < 256; n++) {
        script.detour = (char)n;
        reached = 0;
        run(&script);
        printf("%d %d %d\n", n, reached, script.detour);
    }
    return 0;
}
'''


def main():
    in_table(STORE, TEST)
    headers = ('script.h', 'types.h')
    ok = compare('script.c:96..113', PROGRAM_STORE, lines('game/script.c', 96, 113), STORE,
                 '    image->owns_storage = !FP_SEG(storage);\n', '-ml -y', headers)
    ok &= compare('script.c:212..213', PROGRAM_TEST, lines('game/script.c', 212, 213), TEST,
                  '    if (state->detour > 0) return;\n', '-ml -y', headers)
    sys.exit(0 if ok else 1)


if __name__ == '__main__':
    main()
