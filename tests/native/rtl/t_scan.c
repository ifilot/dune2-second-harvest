/* sscanf, atoi, atol, strtol. */
#include "rtltest.h"

static I16 d[9];
static I32 big[2];
static char s1[80], s2[80];

static void reset(void)
{
    int i;
    for (i = 0; i < 9; i++) d[i] = 111;
    big[0] = big[1] = 222L;
    memset(s1, 0, sizeof s1);
    memset(s2, 0, sizeof s2);
    s1[0] = '?';
    s2[0] = '?';
}

static void scan(int format, const char *text)
{
    int n;
    int i;
    reset();
    n = -99;
    switch (format) {
    case 0:
        n = sscanf(text, "%d,%d,%d,%d,%d,%d,%d,%d", &d[0], &d[1], &d[2],
                   &d[3], &d[4], &d[5], &d[6], &d[7]);
        break;
    case 1: n = sscanf(text, "%29[^=;]s", s1); break;
    case 2: n = sscanf(text, "%d", &d[0]); break;
    case 3: n = sscanf(text, "%d,%d,%d,%d", &d[0], &d[1], &d[2], &d[3]); break;
    case 4: n = sscanf(text, "%d,%d", &d[0], &d[1]); break;
    case 5: n = sscanf(text, "%x %u %i", &d[0], &d[1], &d[2]); break;
    case 6: n = sscanf(text, "%ld %lx", &big[0], &big[1]); break;
    case 7: n = sscanf(text, "%s %s", s1, s2); break;
    case 8: n = sscanf(text, "%c%c%d", s1, s2, &d[0]); break;
    case 9: n = sscanf(text, "%*d %d%n", &d[0], &d[1]); break;
    case 10: n = sscanf(text, "a=%3d;%[0-9]", &d[0], s1); break;
    case 11: n = sscanf(text, " %2s%2d", s1, &d[0]); break;
    }
    out_value("f", format);
    out_str(text);
    out_value(" n", n);
    for (i = 0; i < 8; i++) {
        out_l(d[i]);
        out_c(',');
    }
    out_value(" L0", big[0]);
    out_value("L1", big[1]);
    out_str(s1);
    out_str(s2);
    out_nl();
}

static void numbers(const char *text)
{
    char *end;
    I32 value;
    int base;
    static const I16 bases[] = {0, 8, 10, 16, 36, 2};
    int i;

    out_str(text);
    out_value(" atoi", atoi(text));
    out_value("atol", atol(text));
    for (i = 0; i < 6; i++) {
        base = bases[i];
        errno = 0;
        value = strtol(text, &end, base);
        out_value("b", base);
        out_value("v", value);
        out_value("end", (I32)(end - text));
        out_value("e", errno);
    }
    out_nl();
}

int main(void)
{
    static const char *texts[] = {
        "", " ", "0", "1", "-1", "+5", "  42", "\t\n7x", "32767", "32768",
        "-32768", "-32769", "65535", "65536", "99999", "2147483647",
        "2147483648", "-2147483648", "-2147483649", "4294967295",
        "4294967296", "99999999999999999999", "-", "+", "- 1", "--1", "abc",
        "0x", "0x1f", "0X220", "220", "017", "09", "1,2,3,4,5,6,7,8",
        "1, 2 ,3", "10,,3", "name = value ; x", "=x", ";", "a=12;345",
        "a= 1234;9", "a=x", "  hello  world ", "5", "ab", "300,500,3,7,9",
        "-2147483648 -2147483648", "-4294967296 4294967296", "100000000 -100000000",
        "-99999999999 5", "99999999999 6", "-80000001 9", "12abc,4", "7 8", "0000000000001", "\r\n9", "zz"};
    static const char alphabet[] = " \t\n,-+0123456789abx=;[]F";
    static const char digits[] = "0123456789999ff -x,";
    char text[20];
    int i, j, n;

    for (i = 0; i < sizeof texts / sizeof texts[0]; i++) {
        numbers(texts[i]);
        for (j = 0; j < 12; j++) scan(j, texts[i]);
    }
    for (i = 0; i < 300; i++) {
        n = 1 + fuzz(18);
        for (j = 0; j < n; j++) text[j] = digits[fuzz(sizeof digits - 1)];
        text[n] = 0;
        numbers(text);
        scan(5, text);
        scan(6, text);
        scan(2, text);
    }
    for (i = 0; i < 600; i++) {
        n = fuzz(14);
        for (j = 0; j < n; j++) text[j] = alphabet[fuzz(sizeof alphabet - 1)];
        text[n] = 0;
        scan(fuzz(12), text);
        if (i % 3 == 0) numbers(text);
    }
    return 0;
}
