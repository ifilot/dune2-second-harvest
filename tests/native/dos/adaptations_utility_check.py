#!/usr/bin/env python3
"""Entries of adaptations.json for engine/files/utility.c (X1, X2, X3 and
small-9b-3) and game/main.c (X4): whole functions, original and adapted,
compiled by Borland C++ (DOSBox) over stand-ins of the routines they call.
The stand-ins write every call and its arguments to a trace; no file is
opened.  The helpers utility_interpolate_half and utility_text_char are
written here in Borland C; the host functions are compared with the asm by
utility_check.py."""
import sys

from adaptations_text import adapted
from inline_borland import compare, lines

U = 'engine/files/utility.c'

PROGRAM = r'''#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <dos.h>
#define O_RDONLY 1
#define O_RDWR 4
#define O_CREAT 0x100
#define O_TRUNC 0x200
#define O_APPEND 0x800
#define O_BINARY 0x8000U
#define S_IREAD 0x100
#define S_IWRITE 0x80

int whole_file_error_state = 0;
int interpolate_needs_setup = 1;
char number_digits[] = "0123456789ABCDEF";
int interpolate_remaining;
int interpolate_maximum;
int far *interpolate_directions;
int far *interpolate_deltas;
int far *interpolate_errors;
@ENUM@
/* what the stand-ins answer */
static int fail_open, fail_alloc, short_at, short_by, calls, blocks;
static long length;
static unsigned long core;
static char trace[600], *at;
static int tables[3][8];

static int my_open(const char far *name, unsigned mode, ...)
{
    at += sprintf(at, " o%u", mode);
    return fail_open ? -1 : 5;
}
static long my_filelength(int d) { at += sprintf(at, " l%d", d); return length; }
static int my_close(int d) { at += sprintf(at, " c%d", d); return 0; }
static int transfer(char what, int d, const void far *p, unsigned n)
{
    at += sprintf(at, " %c%d,%Fp,%u", what, d, p, n);
    if (++calls == short_at) return short_by < 0 ? -1 : (int)n - short_by;
    return n;
}
static int my_read(int d, void far *p, unsigned n) { return transfer('r', d, p, n); }
static int my_write(int d, const void far *p, unsigned n) { return transfer('w', d, p, n); }
static void far *my_farmalloc(unsigned long n)
{
    at += sprintf(at, " m%lu", n);
    return fail_alloc ? (void far *)0 : MK_FP(0x6000, 8);
}
/* the data segment lies where the program's size puts it: a table is named
 * by its place among the tables */
static void my_free(void far *p)
{
    if (FP_SEG(p) == FP_SEG((void far *)tables))
        at += sprintf(at, " f+%u", FP_OFF(p) - FP_OFF((void far *)tables));
    else
        at += sprintf(at, " f%Fp", p);
}
static unsigned long my_farcoreleft(void) { at += sprintf(at, " L"); return core; }
static void far *my_malloc(unsigned n)
{
    at += sprintf(at, " M%u", n);
    return (void far *)tables[blocks++ % 3];
}
void far *far pointer_add(const void far *p, long n)
{
    at += sprintf(at, " p%ld", n);
    return (char far *)p + (unsigned)n;
}
int far utility_interpolate_half(int maximum) { return maximum / 2; }
int far utility_text_char(const char far *text, unsigned index)
{
    return (signed char)text[index];
}
#define open my_open
#define filelength my_filelength
#define close my_close
#define read my_read
#define write my_write
#define farmalloc my_farmalloc
#define free my_free
#define farcoreleft my_farcoreleft
#define malloc my_malloc

@BODY@

static void start(void) { at = trace; *at = 0; calls = 0; }
static void done(const char *what, long result)
{
    printf("%s %ld e%d%s\n", what, result, whole_file_error_state, trace);
}

static void files(void)
{
    static const long lengths[] = {-1, 0, 1, 4095, 4096, 4097, 9000, 70000L};
    int l, o, a, k, s;
    for (l = 0; l < 8; l++)
    for (o = 0; o < 2; o++)
    for (a = 0; a < 2; a++)
    for (k = 0; k < 4; k++)
    for (s = -1; s < 2; s++) {
        void far *p;
        length = lengths[l];
        fail_open = o;
        fail_alloc = a;
        short_at = k;
        short_by = s;
        core = k & 1 ? 100 : 100000L;
        start(); done("size", whole_file_size("A"));
        start(); p = whole_file_load("A", 0); done("load", (long)p);
        start(); p = whole_file_load("A", MK_FP(0x7000, 0)); done("into", (long)p);
        /* the length -1 makes this one ask for 15 bytes: left as it is */
        start(); p = whole_file_load_aligned("A"); done("aligned", (long)p);
        if (lengths[l] >= 0) {
            start(); done("save", whole_file_save("A", MK_FP(0x7000, 4), lengths[l]));
            start(); done("append", whole_file_append("A", MK_FP(0x7000, 4), lengths[l]));
        }
    }
}

static void numbers(void)
{
    static const char *texts[] = {"", "0", "1", "10", "2", "9", "a", "A", "f",
        "F", "g", "z", "7FFFFFFF", "80000000", "ffffffff", "123456789",
        "0000000001", "-1", " 1", "1 ", "12a", "\x80", "1\xe1", "\xff",
        "10101010101010101010101010101010101", "zzz", "0x10", "DEADbeef"};
    int t, base;
    for (t = 0; t < sizeof texts / sizeof texts[0]; t++)
        for (base = 0; base <= 17; base++) {
            start();
            sprintf(trace, " t%d b%d", t, base);
            done("parse", number_parse((char far *)texts[t], base > 16 ? 16 : base));
        }
}

static void steps(void)
{
    int c, i, round, values[8], target[8], result;
    unsigned long state = 7;
    for (c = 0; c < 200; c++) {
        for (i = 0; i < 8; i++) {
            state = state * 1103515245UL + 12345UL;
            values[i] = (int)(state >> 16) % (c % 3 ? 64 : 4);
            state = state * 1103515245UL + 12345UL;
            target[i] = (int)(state >> 16) % (c % 3 ? 64 : 4);
        }
        interpolate_needs_setup = 1;
        for (round = 0; round < 200; round++) {
            start(); blocks = 0;
            result = interpolate_step(values, target, 1 + c % 8);
            printf("step %d %d %d %d%s:", result, interpolate_remaining,
                   interpolate_maximum, interpolate_needs_setup, trace);
            for (i = 0; i < 8; i++) printf(" %d", values[i]);
            printf("\n");
            if (!result) break;
        }
    }
}

int main(void)
{
    files();
    numbers();
    steps();
    return 0;
}
'''

MAIN = r'''#include <stdio.h>
#define MEMORY_EXTENDED 0x20
static struct { int extended, voice; } game_config;
static void far *answer;
static char trace[80], *at;
void far *memory_allocate(unsigned long size, int flags)
{
    at += sprintf(at, " a%lu,%d", size, flags);
    return answer;
}
void memory_release(void far *block) { at += sprintf(at, " r%Fp", block); }
static void run(void)
{
    long value = 0;
@BODY@}
int main(void)
{
    static const unsigned long answers[] = {0, 1, 0x10000UL, 0x60000000UL,
                                            0xf0010000UL, 0xffffffffUL};
    int e, v, a;
    for (e = 0; e < 2; e++)
        for (v = 0; v < 2; v++)
            for (a = 0; a < 6; a++) {
                game_config.extended = e;
                game_config.voice = v;
                answer = (void far *)answers[a];
                at = trace;
                *at = 0;
                run();
                printf("%d %d %d -> %d%s\n", e, v, a, game_config.voice, trace);
            }
    return 0;
}
'''


def main():
    original = (lines(U, 36, 38) + lines(U, 85, 137) + lines(U, 142, 169) +
                lines(U, 179, 362))
    new = (adapted(U, 36, 38, 'X1') + adapted(U, 85, 137, 'small-9b-3') +
           adapted(U, 142, 169, 'X2', 'X3') + lines(U, 179, 362))
    mutated = new.replace('return -1;', 'return -2;')
    assert mutated != new
    program = PROGRAM.replace('@ENUM@', lines(U, 62, 73))
    ok = compare('utility.c', program, original, new, mutated, '-ml -y -i64')

    new = adapted('game/main.c', 101, 109, 'X4')
    mutated = new.replace('voice = 0;', 'voice = 1;', 1)
    ok &= compare('main.c:101..109', MAIN, lines('game/main.c', 101, 109), new,
                  mutated, '-ml -y -i64')
    sys.exit(0 if ok else 1)


if __name__ == '__main__':
    main()
