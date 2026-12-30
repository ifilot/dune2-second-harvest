/* Host side of the differential test of the lowering translator: what a
 * lowered test program needs to link and run. Not the library of the port
 * (src/native/dos/rtl): only printf, sprintf and vsprintf with the
 * conversions the test programs use, and the hooks of dos_lower.h.
 *
 * A variadic argument arrives as the lowered code passes it: int for a
 * Borland int or unsigned (16 bits kept), int32_t or uint32_t for a long,
 * a pointer for a pointer. */
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int16_t dune2_main(void);

static int format(char *to, const char *text, va_list arguments)
{
    char *out = to;
    while (*text) {
        char spec[32], piece[512];
        int n = 0, is_long = 0;
        if (*text != '%') {
            *out++ = *text++;
            continue;
        }
        spec[n++] = *text++;
        while (*text && strchr("-+ #0123456789.", *text)) spec[n++] = *text++;
        if (*text == 'l') {
            is_long = 1;
            text++;
        }
        spec[n++] = *text;
        spec[n] = 0;
        switch (*text++) {
        case '%': strcpy(piece, "%"); break;
        case 'd':
            if (is_long) sprintf(piece, spec, (int)va_arg(arguments, int32_t));
            else sprintf(piece, spec, (int)(int16_t)va_arg(arguments, int));
            break;
        case 'u': case 'x': case 'X':
            if (is_long) sprintf(piece, spec, (unsigned)va_arg(arguments, uint32_t));
            else sprintf(piece, spec, (unsigned)(uint16_t)va_arg(arguments, int));
            break;
        case 'c': sprintf(piece, spec, (int)(unsigned char)va_arg(arguments, int)); break;
        case 's': sprintf(piece, spec, va_arg(arguments, char *)); break;
        default:
            fprintf(stderr, "support.c: conversion %s\n", spec);
            exit(2);
        }
        strcpy(out, piece);
        out += strlen(piece);
    }
    *out = 0;
    return (int)(out - to);
}

int16_t dos_vsprintf(char *to, const char *text, va_list arguments)
{
    return (int16_t)format(to, text, arguments);
}

int16_t dos_sprintf(char *to, const char *text, ...)
{
    va_list arguments;
    int n;
    va_start(arguments, text);
    n = format(to, text, arguments);
    va_end(arguments);
    return (int16_t)n;
}

int16_t dos_printf(const char *text, ...)
{
    static char line[4096];
    va_list arguments;
    int n;
    va_start(arguments, text);
    n = format(line, text, arguments);
    va_end(arguments);
    fputs(line, stdout);
    return (int16_t)n;
}

uint16_t dos_strlen(const char *s) { return (uint16_t)strlen(s); }
char *dos_strcpy(char *to, const char *from) { return strcpy(to, from); }
void *dos_memset(void *to, int16_t value, uint16_t count) { return memset(to, value, count); }
void *dos_memcpy(void *to, const void *from, uint16_t count) { return memcpy(to, from, count); }

static unsigned services;
void host_service(void) { services++; }

void dos_divide_error(void)
{
    fputs("Divide error\n", stdout);
    exit(3);
}

uint16_t dos_fp_seg(const void *pointer) { (void)pointer; return 0; }
uint16_t dos_fp_off(const void *pointer) { return (uint16_t)(uintptr_t)pointer; }
void *dos_mk_fp(uint16_t segment, uint16_t offset) { (void)segment; return (void *)(uintptr_t)offset; }

int main(void)
{
    return dune2_main();
}
