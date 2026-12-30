/* Borland's formatter (VPRINTER), without floating point and %p, which the
 * program does not use. */
#include "dos_rtl.h"

#include <stdio.h>
#include <string.h>

/* Where the characters go: a string, or stdout in pieces. */
struct sink {
    char *to;
    char piece[128];
    uint32_t used;
    uint32_t count;
};

static void flush(struct sink *s)
{
    if (s->used && !s->to && dos_rtl_stdout)
        dos_rtl_stdout(s->piece, s->used);
    s->used = 0;
}

static void put(struct sink *s, char c)
{
    s->count++;
    if (s->to) {
        *s->to++ = c;
        return;
    }
    s->piece[s->used++] = c;
    if (s->used == sizeof s->piece) flush(s);
}

static void repeat(struct sink *s, char c, int32_t count)
{
    while (count-- > 0) put(s, c);
}

static void text(struct sink *s, const char *p, int32_t count)
{
    while (count-- > 0) put(s, *p++);
}

enum { LEFT = 1, PLUS = 2, BLANK = 4, ALTERNATE = 8, ZERO = 16 };

static void format_to(struct sink *s, const char *f, va_list arguments)
{
    while (*f) {
        const char *start;
        int flags = 0, stage = 0, longer = 0, bad = 0;
        int width = 0, precision = -1;
        char c;

        if (*f != '%') {
            put(s, *f++);
            continue;
        }
        start = f++;
        if (*f == '%') {
            put(s, *f++);
            continue;
        }
        /* stage: 0 flags, 1 behind the '0' flag, 2 width digits, 3 behind
         * a '*' width, 4 behind '.', 5 precision digits, 6 size letters
         * or behind a '*' precision */
        for (;;) {
            c = *f++;
            if (c == '-' || c == '+' || c == ' ' || c == '#') {
                if (stage > 0) break;
                flags |= c == '-' ? LEFT : c == '+' ? PLUS
                         : c == ' ' ? BLANK : ALTERNATE;
            } else if (c == '*') {
                int16_t value;
                if (stage <= 1) {
                    value = (int16_t)va_arg(arguments, int);
                    width = value;
                    if (width < 0) {
                        width = (int16_t)-value;
                        flags |= LEFT;
                    }
                    stage = 3;
                } else if (stage == 4 || stage == 5) {
                    value = (int16_t)va_arg(arguments, int);
                    precision = value < 0 ? -1 : value;
                    stage = 6;
                } else {
                    bad = 1;
                    break;
                }
            } else if (c >= '0' && c <= '9') {
                if (c == '0' && stage == 0) {
                    /* ORIGINAL: after '-' the '0' flag is passed over, and
                     * more flags may follow; else they may not */
                    if (!(flags & LEFT)) {
                        flags |= ZERO;
                        stage = 1;
                    }
                } else if (stage <= 2) {
                    width = (int16_t)(width * 10 + c - '0');
                    stage = 2;
                } else if (stage == 4 || stage == 5) {
                    precision = (int16_t)(precision * 10 + c - '0');
                    stage = 5;
                } else {
                    bad = 1;
                    break;
                }
            } else if (c == '.') {
                if (stage >= 4) {
                    bad = 1;
                    break;
                }
                precision = 0;
                stage = 4;
            } else if (c == 'l') {
                longer = 1;
                stage = 6;
            } else if (c == 'h') {
                longer = 0;
                stage = 6;
            } else if (c == 'F' || c == 'N' || c == 'L') {
                stage = 6;
            } else
                break;
        }
        /* c is the conversion */
        if (!bad && (c == 'd' || c == 'i' || c == 'u' || c == 'o' ||
                     c == 'x' || c == 'X')) {
            char digits[16], prefix[3];
            int count = 0, prefixed = 0, zeros = 0, signs;
            uint32_t value;
            char sign = 0;
            unsigned base = c == 'o' ? 8 : c == 'x' || c == 'X' ? 16 : 10;

            if (c == 'd' || c == 'i') {
                int32_t v = longer ? va_arg(arguments, int32_t)
                                   : (int16_t)va_arg(arguments, int);
                if (v < 0) {
                    sign = '-';
                    value = 0u - (uint32_t)v;
#ifdef RTL_FAULT_FORMAT
                    value = (uint32_t)v;
#endif
                } else
                    value = (uint32_t)v;
            } else
                value = longer ? va_arg(arguments, uint32_t)
                               : (uint16_t)va_arg(arguments, int);
            /* ORIGINAL: '+' and ' ' count for %u too */
            if (!sign && base == 10) {
                if (flags & PLUS) sign = '+';
                else if (flags & BLANK) sign = ' ';
            }

            if (value && (flags & ALTERNATE)) {
                if (base == 8) prefix[prefixed++] = '0';
                if (base == 16) {
                    prefix[prefixed++] = '0';
                    prefix[prefixed++] = c;
                }
            }
            if (value || precision != 0) {
                uint32_t v = value;
                do {
                    unsigned d = v % base;
                    digits[count++] = (char)(d < 10 ? '0' + d
                        : (c == 'X' ? 'A' : 'a') + d - 10);
                    v /= base;
                } while (v);
            }
            signs = sign != 0;
            if (precision >= 0)
                zeros = precision - count - prefixed;
            else if (flags & ZERO)   /* also when '*' was negative */
                zeros = width - count - prefixed - signs;
            if (zeros < 0) zeros = 0;
            width -= signs + prefixed + zeros + count;
            if (!(flags & LEFT)) repeat(s, ' ', width);
            if (sign) put(s, sign);
            text(s, prefix, prefixed);
            repeat(s, '0', zeros);
            while (count) put(s, digits[--count]);
            if (flags & LEFT) repeat(s, ' ', width);
        } else if (!bad && (c == 'c' || c == 's')) {
            char one;
            const char *p;
            int32_t length;
            if (c == 'c') {
                one = (char)va_arg(arguments, int);
                p = &one;
                length = 1;
            } else {
                p = va_arg(arguments, const char *);
                if (!p) p = "(null)";
                length = (uint16_t)strlen(p);
                if (precision >= 0 && length > precision) length = precision;
            }
            width -= length;
            if (!(flags & LEFT)) repeat(s, ' ', width);
            text(s, p, length);
            if (flags & LEFT) repeat(s, ' ', width);
        } else if (!bad && c == 'n') {
            int16_t *to = va_arg(arguments, int16_t *);
            *to = (int16_t)s->count;
        } else {
            /* not understood: the rest of the format as it stands */
            text(s, start, (int32_t)strlen(start));
            break;
        }
    }
}

int16_t dos_vsprintf(char *to, const char *format, va_list arguments)
{
    struct sink s;
    va_list copy;
    s.to = to;
    s.used = s.count = 0;
    va_copy(copy, arguments);
    format_to(&s, format, copy);
    va_end(copy);
    *s.to = 0;
    return (int16_t)s.count;
}

int16_t dos_sprintf(char *to, const char *format, ...)
{
    va_list arguments;
    int16_t count;
    va_start(arguments, format);
    count = dos_vsprintf(to, format, arguments);
    va_end(arguments);
    return count;
}

int16_t dos_printf(const char *format, ...)
{
    struct sink s;
    va_list arguments;
    s.to = 0;
    s.used = s.count = 0;
    va_start(arguments, format);
    format_to(&s, format, arguments);
    va_end(arguments);
    flush(&s);
    return (int16_t)s.count;
}
