/* The formatter: sprintf, vsprintf, printf. */
#include "rtltest.h"

static char buf[600];

static void show(I16 n)
{
    out_value("n", n);
    out_bytes(buf, (int)strlen(buf));
    out_nl();
}

#define CASE(call) { memset(buf, 0, sizeof buf); n = call; show(n); }

static void fixed_cases(void)
{
    static const I16 words[] = {0, 1, -1, 5, -5, 100, 255, 256, 4096, 32767,
                                -32767 - 1, -1234};
    static const I32 longs[] = {0L, 1L, -1L, 65535L, 65536L, -65537L,
                                2147483647L, -2147483647L - 1, 305419896L};
    static const char *formats[] = {
        "%d", "%i", "%u", "%x", "%X", "%o", "%c", "%5d", "%-5d|", "%05d",
        "%+d", "% d", "%+05d", "%-05d|", "%.3d", "%.0d", "%8.3d", "%-8.3d|",
        "%08.3d", "%#x", "%#X", "%#o", "%#08x", "%#.4x", "%+.3d", "% 05d",
        "%#d", "%+u", "% x", "%.d", "%1d", "%12d", "%#5x", "%-#7x|", "%hd"};
    static const char *lformats[] = {
        "%ld", "%li", "%lu", "%lx", "%lX", "%lo", "%08lx", "%12ld", "%-12ld|",
        "%+.7ld", "%#lx", "%.0ld", "%05ld", "%Ld"};
    static const char *strings[] = {"", "a", "hello", "0123456789abcdef"};
    static const char *sformats[] = {
        "%s", "%8s|", "%-8s|", "%.3s|", "%8.3s|", "%-8.3s|", "%.0s|", "%08s|",
        "%+s|", "%#s|", "%2s|", "%.s|", "%Fs", "%Ns"};
    I16 n;
    int i, j;

    for (i = 0; i < sizeof formats / sizeof formats[0]; i++)
        for (j = 0; j < sizeof words / sizeof words[0]; j++) {
            out_s(formats[i]);
            out_c(' ');
            CASE(sprintf(buf, formats[i], words[j]))
        }
    for (i = 0; i < sizeof lformats / sizeof lformats[0]; i++)
        for (j = 0; j < sizeof longs / sizeof longs[0]; j++) {
            out_s(lformats[i]);
            out_c(' ');
            CASE(sprintf(buf, lformats[i], longs[j]))
        }
    for (i = 0; i < sizeof sformats / sizeof sformats[0]; i++)
        for (j = 0; j < sizeof strings / sizeof strings[0]; j++) {
            out_s(sformats[i]);
            out_c(' ');
            CASE(sprintf(buf, sformats[i], strings[j]))
        }
    CASE(sprintf(buf, "%s|%8.3s|", (char *)0, (char *)0))
    /* long and short neighbours */
    CASE(sprintf(buf, "%d %ld %d %lu %u", (I16)-2, -100000L, (I16)3,
                 4000000000UL, (U16)65535U))
    CASE(sprintf(buf, "%c%c%c%3c|%-3c|", 'a', (I16)0x141, (I16)-1, 'x', 'y'))
    CASE(sprintf(buf, "%%|%5%|%-5%|"))
    CASE(sprintf(buf, "abc %q def %d", (I16)1))
    CASE(sprintf(buf, "abc %-+ q|%d", (I16)1))
    CASE(sprintf(buf, "50%"))
    CASE(sprintf(buf, "%*d|%*d|", (I16)6, (I16)42, (I16)-6, (I16)42))
    CASE(sprintf(buf, "%.*d|%.*d|", (I16)4, (I16)7, (I16)-4, (I16)7))
    CASE(sprintf(buf, "%*.*s|", (I16)7, (I16)2, "abcdef"))
    CASE(sprintf(buf, "%400d|", (I16)7))
    CASE(sprintf(buf, "%.45d|", (I16)-7))
    CASE(sprintf(buf, "%#.45x|", (I16)7))
    /* odd orders of the flags, the width and the size letters */
    {
        static const char *odd[] = {
            "%0-5d|", "%-05d|", "%0+5d|", "%0 -5d|", "%00d|", "%-00d|",
            "%5-d|", "%5*d|", "%**d|", "%l5d|", "%5.3.2d|",
            "%00 5d|", "%5l.3d|", "%.-3d|", "%#+-05d|", "%.03d|",
            "%h5d|", "%F5d|", "%5.3+d|", "%.3*d|", "%05*d|", "%0*d|",
            "%-*d|", "%.*-d|"};
        static const char *odds[] = {"%hs|", "%lc|", "%ls|", "%05c|",
                                     "%.3c|", "%+c|", "%0-5s|"};
        for (i = 0; i < sizeof odd / sizeof odd[0]; i++)
            for (j = 0; j < 2; j++) {
                out_s(odd[i]);
                out_c(' ');
                CASE(sprintf(buf, odd[i], (I16)(j ? -7 : 7), (I16)9, (I16)11))
            }
        {
            static const char *oddl[] = {"%llx|", "%hld|", "%lhd|", "%Fld|",
                                         "%lld|"};
            for (i = 0; i < sizeof oddl / sizeof oddl[0]; i++) {
                out_s(oddl[i]);
                out_c(' ');
                CASE(sprintf(buf, oddl[i], 0x00090007L, (I16)11))
            }
        }
        for (i = 0; i < sizeof odds / sizeof odds[0]; i++) {
            out_s(odds[i]);
            out_c(' ');
            if (i == 0 || i == 2 || i == 6) {
                CASE(sprintf(buf, odds[i], "ab"))
            } else {
                CASE(sprintf(buf, odds[i], (I16)'k'))
            }
        }
    }
    /* the program's own formats */
    CASE(sprintf(buf, "SCEN%c%03d.INI", 'A', (I16)7))
    CASE(sprintf(buf, "%*s%4d,%4d", (I16)(15 - strlen("Barracks")), "",
                 (I16)300, (I16)-1))
    CASE(sprintf(buf, "%*s%4d|", (I16)(15 - strlen("a name longer than 15")),
                 "", (I16)3))
    CASE(sprintf(buf, "%s,%s,%d,%u,%d,%s", "Atreides", "Tank", (I16)256,
                 (U16)40000U, (I16)-1, "Guard"))
    CASE(sprintf(buf, "%02d %5d", (I16)3, (I16)700))
    CASE(sprintf(buf, "Sound1 for %08lx", 0x1a2b3c4dUL))
    CASE(sprintf(buf, "%04x:%04x %02X ", (U16)0xabcd, (U16)1, (I16)-1))
    CASE(sprintf(buf, "_SAVE%03d.DAT", (I16)5))
    CASE(sprintf(buf, "Program in memory: %ld\rSpare RAM: %ld\r", 458752L,
                 -5L))
}

static void fuzz_one(int number)
{
    static const char flags[] = "-+ #0";
    static const char conversions[] = "diuxXocsd";
    static const char *strings[] = {"", "Q", "dune", "Arrakis spice"};
    char format[40];
    int n, i, wstar, pstar, size, type;
    char conv;
    I16 w, p, word;
    I32 value;
    const char *string;
    I16 count;

    n = 0;
    format[n++] = '<';
    format[n++] = '%';
    for (i = fuzz(4); i; i--) format[n++] = flags[fuzz(5)];
    wstar = pstar = 0;
    w = p = 0;
    switch (fuzz(4)) {
    case 0: break;
    case 1:
        wstar = 1;
        w = (I16)(fuzz(25) - 12);
        format[n++] = '*';
        break;
    default:
        i = fuzz(14);
        if (i > 9) format[n++] = '1';
        format[n++] = (char)('0' + i % 10);
    }
    switch (fuzz(5)) {
    case 0:
        format[n++] = '.';
        break;
    case 1:
        format[n++] = '.';
        format[n++] = (char)('0' + fuzz(10));
        break;
    case 2:
        pstar = 1;
        p = (I16)(fuzz(14) - 3);
        format[n++] = '.';
        format[n++] = '*';
        break;
    }
    conv = conversions[fuzz(10)];
    size = fuzz(3) == 0;
    if (size && conv != 's' && conv != 'c') format[n++] = 'l';
    else size = 0;
    format[n++] = conv;
    format[n++] = '>';
    format[n] = 0;

    word = (I16)(fuzz(3) == 0 ? fuzz(3) - 1 : (I16)fuzz(65535U));
    value = ((I32)fuzz(65535U) << 16) | fuzz(65535U);
    if (fuzz(4) == 0) value = (I32)fuzz(3) - 1;
    string = strings[fuzz(4)];
    type = conv == 's' ? 2 : size;

    memset(buf, 0, sizeof buf);
#define PRINT(argument)                                                       \
    (wstar ? (pstar ? sprintf(buf, format, w, p, argument)                    \
                    : sprintf(buf, format, w, argument))                      \
           : (pstar ? sprintf(buf, format, p, argument)                       \
                    : sprintf(buf, format, argument)))
    if (type == 2)
        count = PRINT(string);
    else if (type == 1)
        count = PRINT(value);
    else
        count = PRINT(word);

    out_u((U32)number);
    out_c(' ');
    out_str(format);
    out_value(" w", w);
    out_value("p", p);
    out_value("a", type == 2 ? (I32)strlen(string) : type ? value : (I32)word);
    show(count);
}

static I16 through(const char *format, ...)
{
    va_list list;
    I16 n;
    va_start(list, format);
    n = vsprintf(buf, format, list);
    va_end(list);
    return n;
}

int main(void)
{
    int i;
    I16 n;
    fixed_cases();
    for (i = 0; i < 3000; i++) fuzz_one(i);
    CASE(through("%s %d %ld %c %u", "v", (I16)-3, 70000L, 'z', (U16)50000U))
    n = printf("printf %d %ld %s|\r\n", (I16)-7, 123456L, "ok");
    out_value("n", n);
    out_nl();
    return 0;
}
