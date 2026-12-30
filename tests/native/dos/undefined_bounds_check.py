#!/usr/bin/env python3
"""Adaptations U7, U10, U11, U12 and U24: the original lines, run by Borland
C++ on a model in which the memory behind the array holds what it holds in the
game (undefined_reads_check.py and the notes), and the replacement lines."""
import sys
from pathlib import Path

from inline_borland import compare, in_table, lines

LEVEL = r'''#include <stdio.h>
static struct { int build_priority; } unit_types[32];
int main(void)
{
    int i, best, j;
    for (i = 0; i < 27; i++) unit_types[i].build_priority = (i * 37) % 101 - 3;
    for (best = -1; best < 32; best++)
        for (i = 0; i < 32; i++) {
            j = best;
            if (best == -1 && i == 0) j = -1;
            {
                int best = j;
@BODY@                    best = i;
                printf("%d %d %d\n", j, i, best);
            }
        }
    return 0;
}
'''

EXIT = r'''#include <stdio.h>
static int table[17];
int main(void)
{
    int far *offset = table;
    int i, n, center = 1000, tile = 0;
    for (n = 0; n < 40; n++) {
        for (i = 0; i < 16; i++) table[i] = (n + i) % 5 ? i * 64 - n : 0;
        table[16] = 1;
        for (i = 0; i <= 16; i++) {
            tile = -1;
@BODY@            }
            printf("%d %d %d\n", n, i, tile);
        }
    }
    return 0;
}
'''

UPGRADE = r'''#include <stdio.h>
typedef struct { int upgrade_campaign[3]; int label_text; } Type;
static Type type;
static struct { char upgrade_level; } object;
int main(void)
{
    Type *info = &type;
    int n, campaign_level;
    for (n = 0; n < 200; n++) {
        type.upgrade_campaign[0] = n % 11;
        type.upgrade_campaign[1] = (n / 3) % 11;
        type.upgrade_campaign[2] = (n / 7) % 11;
        type.label_text = 234 + n % 35;
        for (object.upgrade_level = 0; object.upgrade_level < 4; object.upgrade_level++)
            for (campaign_level = 0; campaign_level < 10; campaign_level++) {
                int yes = 0;
                {
                    #define building (&object)
@BODY@                    yes = 1;
                    }
                }
                printf("%d %d %d %d\n", n, object.upgrade_level, campaign_level, yes);
            }
    }
    return 0;
}
'''

MAP = r'''#include <stdio.h>
#define MAP_TILES 4096
static unsigned cells[MAP_TILES + 64];
#define LAND(tile) cells[tile]
int main(void)
{
    unsigned a, b, middle, i;
    for (i = 0; i < MAP_TILES; i++) cells[i] = (i * 7) % 16;
    for (i = 0; i < 600; i++) {
        a = (i * 131) % (MAP_TILES + 64);
        b = MAP_TILES - 8 + i % 72;
        middle = i * 5 % MAP_TILES;
@BODY@        printf("%u %u %u %u\n", a, b, middle, cells[middle]);
    }
    return 0;
}
'''

CREDITS = r'''#include <stdio.h>
#define CREDITS_SAME_ROW 5
typedef struct { char end; char height; } Line;
static Line store[9];
int main(void)
{
    Line *lines = store + 1;
    int count, at, n;
    for (n = 0; n < 50; n++) {
        for (count = 1; count < 9; count++) {
            store[count].end = (n + count) % 3 ? 5 : 13;
            store[count].height = 6 + (n + count) % 11;
        }
        store[0].end = 0;   /* the high byte of the caller's DI */
        store[0].height = n;
        for (count = 0; count < 8; count++) {
            at = 100 + n;
@BODY@                at -= lines[count - 1].height + (lines[count - 1].height >> 3);
            printf("%d %d %d\n", n, count, at);
        }
    }
    return 0;
}
'''


def main():
    ok = True

    def site(name, program, path, first, last, new, mutate, expect_tail=''):
        nonlocal ok
        in_table(new)
        original = lines(path, first, last)
        # The models print after the statement, so the lines that only open or
        # end it are part of the program text above.
        ok &= compare(name, program, original, new, mutate(new), '-ml')

    new_level = ('                if (best == -1 ||\n'
                 '                    (i < 27 ? unit_types[i].build_priority : 0) >\n'
                 '                        (best < 27 ? unit_types[best].build_priority : 0))\n')
    site('level.c:566..567', LEVEL, 'game/level.c', 566, 567, new_level, lambda s: s.replace(' >\n', ' >=\n'))
    new_exit = ('        if (i < 16 ? offset[i] : 1) {\n'
                '            tile = center + (i < 16 ? offset[i] : 1);\n')
    site('structur.c:1267..1268', EXIT, 'game/structur.c', 1267, 1268, new_exit,
         lambda s: s.replace(': 1);', ': 2);'))
    new_upgrade = ('        if (building->upgrade_level < 3 &&\n'
                   '            info->upgrade_campaign[(unsigned char)building->upgrade_level] &&\n'
                   '            info->upgrade_campaign[(unsigned char)building->upgrade_level] <=\n'
                   '                campaign_level + 1) {\n')
    site('structur.c:1322..1324', UPGRADE, 'game/structur.c', 1322, 1324, new_upgrade,
         lambda s: s.replace('< 3', '< 2'))
    new_map = ('                        LAND(middle) = ((a < MAP_TILES ? LAND(a) : 0) +\n'
               '                                        (b < MAP_TILES ? LAND(b) : 0) + 1) /\n'
               '                                       2;\n')
    site('gameinit.c:229', MAP, 'game/gameinit.c', 229, 229, new_map, lambda s: s.replace('+ 1) /', '+ 0) /'))
    new_credits = '            if (count && lines[count - 1].end == CREDITS_SAME_ROW)\n'
    site('credits.c:289', CREDITS, 'scenes/credits.c', 289, 289, new_credits,
         lambda s: s.replace('count &&', 'count > 1 &&'))
    sys.exit(0 if ok else 1)


if __name__ == '__main__':
    main()
