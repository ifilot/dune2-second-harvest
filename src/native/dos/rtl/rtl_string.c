/* Borland's numbers, strings, memory and character classes. */
#include "dos_rtl.h"

#include <string.h>

/* _ctype of CL.LIB and the 128 bytes in front of it in DUNE2.EXE v1.0
 * (DS:6D4C..6ECC). */
const uint8_t dos__ctype_storage[128 + 257] = {
#include "rtl_ctype.inc"
};

int16_t dos_isspace(int16_t c)
{
    return dos__ctype[c + 1] & DOS_IS_SP;
}

int16_t dos_isalnum(int16_t c)
{
    return dos__ctype[c + 1] & (DOS_IS_DIG | DOS_IS_UPP | DOS_IS_LOW);
}

int16_t dos_islower(int16_t c)
{
    return dos__ctype[c + 1] & DOS_IS_LOW;
}

static int up(int c)
{
    return c >= 'a' && c <= 'z' ? c - 32 : c;
}

int16_t dos_toupper(int16_t c)
{
    if (c == -1) return -1;
    return (int16_t)up(c & 0xff);
}

int16_t dos_tolower(int16_t c)
{
    int low = c & 0xff;
    if (c == -1) return -1;
    return (int16_t)(low >= 'A' && low <= 'Z' ? low + 32 : low);
}

int32_t dos_atol(const char *text)
{
    const unsigned char *p = (const unsigned char *)text;
    uint32_t value = 0;
    int negative = 0;
    while (dos__ctype[*p + 1] & DOS_IS_SP) p++;
    if (*p == '+' || *p == '-') negative = *p++ == '-';
    while (*p >= '0' && *p <= '9') value = value * 10 + (uint32_t)(*p++ - '0');
#ifdef RTL_FAULT_ATOL
    negative = 0;
#endif
    return (int32_t)(negative ? 0u - value : value);
}

int16_t dos_atoi(const char *text)
{
    return (int16_t)dos_atol(text);
}

static int digit(int c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'z') return c - 'a' + 10;
    if (c >= 'A' && c <= 'Z') return c - 'A' + 10;
    return 99;
}

int32_t dos_strtol(const char *text, char **end, int16_t base)
{
    const unsigned char *p = (const unsigned char *)text, *stop;
    uint32_t value = 0;
    int negative = 0, overflow = 0;

    stop = p;
    while (dos__ctype[*p + 1] & DOS_IS_SP) p++;
    if (*p == '+' || *p == '-') negative = *p++ == '-';
    if ((base == 0 || base == 16) && *p == '0' &&
        (p[1] == 'x' || p[1] == 'X')) {
        base = 16;
        p += 2;
        stop = p;
    }
    if (base == 0) base = *p == '0' ? 8 : 10;
    if (base >= 2 && base <= 36) {
        while (digit(*p) < base) {
            uint32_t d = (uint32_t)digit(*p);
            if (value > (0xffffffffu - d) / (uint32_t)base)
                overflow = 1;
            else
                value = value * (uint32_t)base + d;
            /* ORIGINAL: the digit that overflows is the last one read */
            stop = ++p;
            if (overflow) break;
        }
    }
    if (end) *end = (char *)stop;
    if (value > (negative ? 0x80000000u : 0x7fffffffu)) overflow = 1;
    if (overflow) {
        dos_errno = DOS_ERANGE;
        return negative ? INT32_MIN : INT32_MAX;
    }
    return (int32_t)(negative ? 0u - value : value);
}

uint16_t dos_strlen(const char *s)
{
    return (uint16_t)strlen(s);
}

/* Forward, one byte after another, as rep movsb: overlapping copies repeat
 * bytes as they do in DOS. */
static void forward(char *to, const char *from, uint32_t count)
{
    volatile char *t = to;
    const volatile char *f = from;
    while (count--) *t++ = *f++;
}

/* rep movsw, then the odd byte. */
static void words(char *to, const char *from, uint32_t count)
{
    volatile char *t = to;
    const volatile char *f = from;
    uint32_t n;
    for (n = count >> 1; n; n--, t += 2, f += 2) {
        char low = f[0], high = f[1];
        t[0] = low;
        t[1] = high;
    }
    if (count & 1) *t = *f;
}

char *dos_strcpy(char *to, const char *from)
{
    forward(to, from, (uint32_t)dos_strlen(from) + 1);
    return to;
}

char *dos_strncpy(char *to, const char *from, uint16_t count)
{
    uint32_t n = 0;
    while (n < count && from[n++]) {
    }
    forward(to, from, n);
    memset(to + n, 0, count - n);
    return to;
}

char *dos_strcat(char *to, const char *from)
{
    char *end = to + strlen(to);
    uint32_t count = (uint32_t)strlen(from) + 1;
    if ((uintptr_t)end & 1) {   /* the destination is made even first */
        *end++ = *from++;
        count--;
    }
    words(end, from, count);
    return to;
}

int16_t dos_strcmp(const char *a, const char *b)
{
    const unsigned char *p = (const unsigned char *)a;
    const unsigned char *q = (const unsigned char *)b;
    while (*p && *p == *q) p++, q++;
    return (int16_t)(*p - *q);
}

/* ORIGINAL: when a ends, the byte of b is not folded. */
int16_t dos_stricmp(const char *a, const char *b)
{
    const unsigned char *p = (const unsigned char *)a;
    const unsigned char *q = (const unsigned char *)b;
    for (;;) {
        int x = *p++, y = *q;
        if (!x) return (int16_t)-y;
        q++;
        if (x == y) continue;
        x = up(x);
        y = up(y);
        if (x != y) return (int16_t)(x - y);
    }
}

char *dos_strchr(const char *s, int16_t c)
{
    return strchr(s, (char)c);
}

char *dos_strrchr(const char *s, int16_t c)
{
    return strrchr(s, (char)c);
}

char *dos_strstr(const char *s, const char *find)
{
    return strstr(s, find);
}

char *dos_strpbrk(const char *s, const char *set)
{
    return strpbrk(s, set);
}

uint16_t dos_strcspn(const char *s, const char *set)
{
    return (uint16_t)strcspn(s, set);
}

char *dos_strtok(char *s, const char *delimiters)
{
    static char *next;
    char *token;
    if (s) next = s;
    if (!next) return 0;
    while (*next && strchr(delimiters, *next)) next++;
    if (!*next) return 0;
    token = next;
    while (*next) {
        if (strchr(delimiters, *next)) {
            *next++ = 0;
            break;
        }
        next++;
    }
    return token;
}

/* DOS: strupr(NULL) folds the bytes from 0000:0000 on; here it does nothing
 * (file_retry calls it so). */
char *dos_strupr(char *s)
{
    char *p;
    if (s)
        for (p = s; *p; p++) *p = (char)up((unsigned char)*p);
    return s;
}

void *dos_memcpy(void *to, const void *from, uint16_t count)
{
    words(to, from, count);
    return to;
}

void *dos_memmove(void *to, const void *from, uint16_t count)
{
    memmove(to, from, count);
    return to;
}

void *dos_memset(void *to, int16_t value, uint16_t count)
{
    memset(to, value & 0xff, count);
    return to;
}

int16_t dos_memcmp(const void *a, const void *b, uint16_t count)
{
    const unsigned char *p = a, *q = b;
    for (; count; count--, p++, q++)
        if (*p != *q) return (int16_t)(*p - *q);
    return 0;
}

int16_t dos_memicmp(const void *a, const void *b, uint16_t count)
{
    const unsigned char *p = a, *q = b;
    for (; count; count--, p++, q++) {
        int difference = up(*p) - up(*q);
        if (difference) return (int16_t)difference;
    }
    return 0;
}

void *dos_memchr(const void *s, int16_t c, uint16_t count)
{
    return memchr(s, c & 0xff, count);
}
