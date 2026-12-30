#!/usr/bin/env python3
"""The use of AX in engine/text/window.c, lines 369..372, against its
replacement, both compiled by Borland C++ (DOSBox)."""
import sys

from inline_borland import compare, in_table, lines

NEW = ('    window_ink = foreground;\n'
       '    screen_windows[window_index].ink = foreground;\n'
       '    window_paper = background;\n'
       '    screen_windows[window_index].paper = background;\n')

PROGRAM = r'''#include <stdio.h>
typedef struct Window {
    int x, y, width, height;
    int ink, paper;
    int cursor_x, cursor_row;
} Window;
Window screen_windows[21];
int window_index, window_ink, window_paper;
static void run(int first, int second)
{
    int foreground, background;
    foreground = first;
    background = second;
@BODY@}
int main(void)
{
    static const int values[] = {0, 1, 12, 127, 128, 255, 256, 0x7fff, -1,
                                 -128, -32767 - 1};
    int i, j, k;
    for (i = 0; i < sizeof values / sizeof values[0]; i++)
        for (j = 0; j < sizeof values / sizeof values[0]; j++) {
            unsigned char *p = (unsigned char *)screen_windows;
            unsigned sum = 0;
            window_index = (i * 11 + j) % 21;
            for (k = 0; k < sizeof screen_windows; k++) p[k] = (unsigned char)k;
            run(values[i], values[j]);
            for (k = 0; k < sizeof screen_windows; k++) sum = sum * 31 + p[k];
            printf("%d %d %d %d %d %d %d %u\n", window_index, values[i], values[j],
                   window_ink, window_paper, screen_windows[window_index].ink,
                   screen_windows[window_index].paper, sum);
        }
    return 0;
}
'''


def main():
    in_table(NEW)
    ok = compare('window.c:369..372', PROGRAM, lines('engine/text/window.c', 369, 372), NEW,
                 NEW.replace('.paper = background', '.paper = foreground'), '-ml -y -i64 -d')
    sys.exit(0 if ok else 1)


if __name__ == '__main__':
    main()
