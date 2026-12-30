/* Borland's sscanf (SCANNER), without floating point and %p. */
#include "dos_rtl.h"

#include <string.h>

struct source {
    const unsigned char *start, *at;
    int ended;                  /* the end of the text has been read */
};

static int get(struct source *s)
{
    if (!*s->at) {
        s->ended = 1;
        return -1;
    }
    return *s->at++;
}

static void unget(struct source *s, int c)
{
    if (c >= 0) s->at--;
}

static int blank(int c)
{
    return c >= 0 && dos_isspace((int16_t)c);
}

static int digit(int c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'z') return c - 'a' + 10;
    if (c >= 'A' && c <= 'Z') return c - 'A' + 10;
    return 99;
}

/* A number of at most `width` characters; 0 if there is none. */
static int number(struct source *s, int width, int base, uint32_t *value)
{
    int c, sign = 0, any = 0, over = 0;
    uint32_t v = 0;

    c = get(s);
    if ((c == '+' || c == '-') && width > 0) {
        sign = c == '-';
        width--;
        c = width ? get(s) : -2;
    }
    if (c == '0' && width > 0 && (base == 0 || base == 16)) {
        any = 1;
        width--;
        c = width ? get(s) : -2;
        if ((c == 'x' || c == 'X') && width > 0) {
            base = 16;
            width--;
            c = width ? get(s) : -2;
        } else if (base == 0)
            base = 8;
    }
    if (base == 0) base = 10;
#ifdef RTL_FAULT_SCAN
    sign = 0;
#endif
    while (width > 0 && c >= 0 && digit(c) < base) {
        uint32_t d = (uint32_t)digit(c);
        if (v > (0xffffffffu - d) / (uint32_t)base)
            over = 1;
        else
            v = v * (uint32_t)base + d;
        any = 1;
        width--;
        /* ORIGINAL: as strtol, the number ends with the digit that
         * overflows 32 bits; the value is then the limit of a long on the
         * side of the sign.  Below that the value wraps. */
        if (over) {
            v = sign ? 0x80000000u : 0x7fffffffu;
            sign = 0;
            c = -2;
            break;
        }
        c = width ? get(s) : -2;
    }
    unget(s, c);
    if (!any) return 0;
    *value = sign ? 0u - v : v;
    return 1;
}

int16_t dos_sscanf(const char *text, const char *format, ...)
{
    struct source s;
    const unsigned char *f = (const unsigned char *)format;
    va_list arguments;
    int assigned = 0;

    s.start = s.at = (const unsigned char *)text;
    s.ended = 0;
    va_start(arguments, format);
    while (*f) {
        int c, skip = 0, longer = 0, width = 0, have_width = 0;

        if (blank(*f)) {
            f++;
            while (blank(c = get(&s))) {
            }
            unget(&s, c);
            continue;
        }
        if (*f != '%' || f[1] == '%') {
            if (*f == '%') f++;
            c = get(&s);
            if (c != *f) {
                unget(&s, c);
                break;
            }
            f++;
            continue;
        }
        f++;
        for (;; f++) {
            if (*f == '*')
                skip = 1;
            else if (*f >= '0' && *f <= '9') {
                width = width * 10 + *f - '0';
                have_width = 1;
            } else if (*f == 'l')
                longer = 1;
            else if (*f != 'h' && *f != 'F' && *f != 'N' && *f != 'L')
                break;
        }
        if (!have_width) width = 0x7fff;
        if (!*f) break;
        c = *f++;
        if (c == 'n') {
            if (!skip)
                *va_arg(arguments, int16_t *) = (int16_t)(s.at - s.start);
            continue;
        }
        if (c != 'c' && c != '[') {
            int next;
            while (blank(next = get(&s))) {
            }
            unget(&s, next);
        }
        if (c == 'd' || c == 'i' || c == 'u' || c == 'o' || c == 'x' ||
            c == 'X') {
            uint32_t value = 0;
            int base = c == 'i' ? 0 : c == 'o' ? 8
                       : c == 'x' || c == 'X' ? 16 : 10;
            if (!number(&s, width, base, &value)) break;
            if (!skip) {
                if (longer)
                    *va_arg(arguments, int32_t *) = (int32_t)value;
                else
                    *va_arg(arguments, int16_t *) = (int16_t)value;
                assigned++;
            }
        } else if (c == 's' || c == 'c' || c == '[') {
            unsigned char set[32];
            char *to = skip ? 0 : va_arg(arguments, char *);
            int inverted = 0, count = 0, next;
            memset(set, 0, sizeof set);
            if (c == '[') {
                int first = 1, previous = -1;
                if (*f == '^') {
                    inverted = 1;
                    f++;
                }
                while (*f && (*f != ']' || first)) {
                    int from = *f, last = *f;
                    if (*f == '-' && previous >= 0 && f[1] && f[1] != ']') {
                        from = previous;
                        last = f[1];
                        f++;
                        previous = -1;
                    } else
                        previous = *f;
                    for (; from <= last; from++)
                        set[from >> 3] |= (unsigned char)(1 << (from & 7));
                    f++;
                    first = 0;
                }
                if (*f) f++;
            }
            if (c == 'c' && !have_width) width = 1;
            while (count < width) {
                next = get(&s);
                if (next < 0) break;
                if (c == 's' && blank(next)) {
                    unget(&s, next);
                    break;
                }
                if (c == '[' &&
                    !(((set[next >> 3] >> (next & 7)) & 1) ^ inverted)) {
                    unget(&s, next);
                    break;
                }
                if (to) to[count] = (char)next;
                count++;
            }
            /* nothing is stored if the text had ended already */
            if (c != 'c' && to && (count || !s.ended)) to[count] = 0;
            if (!count) break;
            if (!skip) assigned++;
        } else
            break;
    }
    va_end(arguments);
    return (int16_t)(!assigned && s.ended ? -1 : assigned);
}
