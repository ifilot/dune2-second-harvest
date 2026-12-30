/* Common part of the programs that are compiled by Borland C++ 3.1 and by
 * the host compiler against src/native/dos/rtl; both must print the same.
 * I16, U16, I32 and U32 are Borland's int, unsigned, long, unsigned long. */
#ifdef __TURBOC__
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <mem.h>
#include <ctype.h>
#include <dir.h>
#include <dos.h>
#include <errno.h>
#include <io.h>
#include <fcntl.h>
#include <sys\stat.h>
#include <stdarg.h>
typedef int I16;
typedef unsigned int U16;
typedef long I32;
typedef unsigned long U32;
#else
#include "rtlhost.h"
#endif

/* Output without the formatter under test. */
static void out_c(int c)
{
    putchar(c);
}

static void out_s(const char *s)
{
    while (*s) out_c(*s++);
}

static void out_u(U32 value)
{
    char digits[12];
    int n;
    n = 0;
    do {
        digits[n++] = (char)('0' + (int)(value % 10));
        value /= 10;
    } while (value);
    while (n) out_c(digits[--n]);
}

static void out_l(I32 value)
{
    if (value < 0) {
        out_c('-');
        out_u(0UL - (U32)value);
    } else
        out_u((U32)value);
}

/* count bytes, with the unprintable ones as \xx */
static void out_bytes(const char *p, int count)
{
    static const char hex[] = "0123456789abcdef";
    out_c('[');
    while (count-- > 0) {
        unsigned char c = (unsigned char)*p++;
        if (c >= 32 && c < 127 && c != '\\')
            out_c(c);
        else {
            out_c('\\');
            out_c(hex[c >> 4]);
            out_c(hex[c & 15]);
        }
    }
    out_c(']');
}

static void out_str(const char *p)
{
    if (!p)
        out_s("null");
    else
        out_bytes(p, (int)strlen(p));
}

static void out_nl(void)
{
    out_c('\n');
}

static void out_value(const char *label, I32 value)
{
    out_s(label);
    out_c('=');
    out_l(value);
    out_c(' ');
}

/* The fuzz generator of the tests, the same in both builds. */
static U32 fuzz_state = 12345UL;

static U16 fuzz(U16 limit)
{
    fuzz_state = fuzz_state * 1103515245UL + 12345UL;
    return (U16)((fuzz_state >> 16) % limit);
}
