#!/usr/bin/env python3
"""ui/factory.c, lines 1060..1061 and 1064 (segment and offset of a pointer
printed by a debug dump): the original lines and the replacement, compiled by
Borland C++ (DOSBox)."""
import sys

from inline_borland import compare, in_table, lines

FIRST = ('            sprintf(text, "%04x:%04x ", FP_SEG(ptr),\n'
         '                    FP_OFF(ptr)); /* segment and offset */\n')
NEXT = '            sprintf(text, "%04x-%04x ", rowbase, FP_OFF(ptr));\n'

PROGRAM = r'''#include <stdio.h>
#include <dos.h>
static void run(unsigned char far *ptr, int rowbase)
{
    char text[80];
@BODY@    puts(text);
}
int main(void)
{
    static const unsigned words[] = {0, 1, 15, 16, 0x1234, 0x7fff, 0x8000U, 0xa000U, 0xffffU};
    int i, j;
    for (i = 0; i < 9; i++)
        for (j = 0; j < 9; j++)
            run(MK_FP(words[i], words[j]), i * 16 + j);
    return 0;
}
'''


def main():
    in_table(FIRST, NEXT)
    ok = compare('factory.c:1060..1061', PROGRAM, lines('ui/factory.c', 1060, 1061), FIRST,
                 FIRST.replace('FP_OFF', 'FP_SEG'), '-ml -y')
    ok &= compare('factory.c:1064', PROGRAM, lines('ui/factory.c', 1064, 1064), NEXT,
                  NEXT.replace('FP_OFF', 'FP_SEG'), '-ml -y')
    sys.exit(0 if ok else 1)


if __name__ == '__main__':
    main()
