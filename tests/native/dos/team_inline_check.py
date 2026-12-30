#!/usr/bin/env python3
"""The pseudo-registers of game/team.c, lines 368..374, against their
replacement, both compiled by Borland C++ (DOSBox)."""
import sys

from inline_borland import compare, in_table, lines

NEW = ('                angle = (int)position_heading(goal, unit->position) - 64;\n'
       '                angle += random_range(0, 127);\n')

PROGRAM = r'''#include <stdio.h>
typedef unsigned long Position;
typedef struct { int index; Position position; } Unit;
static unsigned heading, chance;
static char trace[80], *at;
unsigned far position_heading(Position from, Position to)
{
    at += sprintf(at, " H%lu,%lu", from, to);
    return heading;
}
unsigned far random_range(unsigned low, unsigned high)
{
    at += sprintf(at, " R%u,%u", low, high);
    /* what a callee may change, changed */
    asm mov bx,5a5ah
    asm mov cx,0a5a5h
    asm mov dx,0c3c3h
    asm mov es,dx
    return chance;
}
static Unit the_unit;
static int run(Unit far *unit, Position goal)
{
    register int angle;
@BODY@    return angle;
}
int main(void)
{
    static const unsigned headings[] = {0, 1, 63, 64, 65, 127, 128, 192, 255,
                                        256, 0x7fff, 0x8000U, 0x8040U, 0xffffU};
    static const unsigned chances[] = {0, 1, 63, 64, 126, 127, 0x7fff, 0xffffU};
    int i, j, angle;
    for (i = 0; i < sizeof headings / sizeof headings[0]; i++)
        for (j = 0; j < sizeof chances / sizeof chances[0]; j++) {
            heading = headings[i];
            chance = chances[j];
            the_unit.position = 0x12340000UL + i;
            at = trace;
            angle = run(&the_unit, 0xabcd0000UL + j);
            printf("%u %u %d%s\n", heading, chance, angle, trace);
        }
    return 0;
}
'''


def main():
    in_table(NEW)
    ok = compare('team.c:368..374', PROGRAM, lines('game/team.c', 368, 374), NEW,
                 NEW.replace('- 64', '- 63'), '-ml -y -i64')
    sys.exit(0 if ok else 1)


if __name__ == '__main__':
    main()
