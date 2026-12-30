/* Conversions by assignment, argument, return and initializer; ++ and --
 * and compound assignment on narrow types; the conditional operator;
 * switch. All on variables: the compiler computes at run time. */
#include <stdio.h>

void show(char *text, unsigned size, int is_signed, long value)
{
    printf("%-34s %u %c %08lx\n", text, size, is_signed ? 's' : 'u', value);
}

#define T(e) show(#e, sizeof(e), ((e) * 0 - 1) < 0, (long)(e))
#define V(e) printf("%-34s %08lx\n", #e, (long)(e))

char gc; unsigned char guc; int gi; unsigned gu; long gl; unsigned long gul;

char take_char(char v) { return v; }
unsigned char take_uchar(unsigned char v) { return v; }
int take_int(int v) { return v; }
unsigned take_unsigned(unsigned v) { return v; }
long take_long(long v) { return v; }
unsigned long take_ulong(unsigned long v) { return v; }
char give_char(long v) { return v; }
unsigned char give_uchar(long v) { return v; }
int give_int(long v) { return v; }
unsigned give_unsigned(long v) { return v; }
long give_long_from_int(int v) { return v; }
long give_long_from_unsigned(unsigned v) { return v; }
long give_long_from_product(int a, int b) { return a * b; }
unsigned long give_ulong_from_int(int v) { return v; }
unsigned half_difference(unsigned a, unsigned b) { return (a - b) / 2; }

int sw_char(char v)
{
    switch (v) {
    case -1: return 1;
    case 127: return 2;
    case 'a': return 3;
    case -128: return 4;
    }
    return 0;
}

int sw_unsigned(unsigned v)
{
    switch (v) {
    case -1: return 1;
    case 32768u: return 2;
    case 1: return 3;
    }
    return 0;
}

int sw_int(int v)
{
    switch (v) {
    case 65535u: return 1;
    case 0x8000: return 2;
    case 40000u: return 3;
    }
    return 0;
}

int sw_long(long v)
{
    switch (v) {
    case 1: return 1;
    case 65537L: return 2;
    case -1: return 3;
    case 0x80000000: return 4;
    }
    return 0;
}

int sw_uchar(unsigned char v)
{
    switch (v) {
    case 255: return 1;
    case -1: return 2;
    case 0: return 3;
    }
    return 0;
}

int main(void)
{
    char c; unsigned char uc; int i; unsigned u; long l; unsigned long ul;
    int a, b;
    unsigned ua, ub;
    char local_c = 300;
    unsigned char local_uc = -2;
    int local_i = 70000L;
    unsigned local_u = -3L;
    long local_l = -5;
    unsigned long local_ul = -7;
    int values[3] = { 100000L, -1, 'x' };

    V(local_c); V(local_uc); V(local_i); V(local_u); V(local_l); V(local_ul);
    V(values[0]); V(values[1]); V(values[2]);

    /* assignment */
    l = 0x12345678L; c = l; uc = l; i = l; u = l; ul = l;
    V(c); V(uc); V(i); V(u); V(ul);
    l = -2; c = l; uc = l; i = l; u = l; ul = l;
    V(c); V(uc); V(i); V(u); V(ul);
    u = 40000u; i = u; l = u; c = u; ul = u; V(i); V(l); V(c); V(ul);
    i = -25536; u = i; l = i; ul = i; uc = i; V(u); V(l); V(ul); V(uc);
    c = -3; i = c; u = c; l = c; ul = c; uc = c; V(i); V(u); V(l); V(ul); V(uc);
    uc = 253; i = uc; u = uc; l = uc; c = uc; V(i); V(u); V(l); V(c);
    ul = 0xfedcba98UL; l = ul; i = ul; u = ul; c = ul; V(l); V(i); V(u); V(c);
    V(c = 300); V(uc = -1); V(i = 70000L); V(u = -1L); V(l = u); V(l = i); V(ul = i); V(ul = c);
    T(c = 300); T(uc = 300); T(i = 70000L); T(u = 70000L); T(l = i);

    /* arguments and returns */
    V(take_char(300)); V(take_char(-129)); V(take_uchar(-1)); V(take_uchar(256 + 7));
    V(take_int(70000L)); V(take_int(40000u)); V(take_unsigned(-1)); V(take_unsigned(-1L));
    V(take_long(-1)); V(take_long(40000u)); V(take_long(65535u)); V(take_long((char)-1));
    V(take_ulong(-1)); V(take_ulong(40000u)); V(take_ulong((char)-1)); V(take_ulong((unsigned char)255));
    V(give_char(0x1234ffL)); V(give_uchar(-1)); V(give_int(0x18000L)); V(give_unsigned(-2));
    V(give_long_from_int(-7)); V(give_long_from_unsigned(65529u)); V(give_long_from_product(300, 300));
    V(give_ulong_from_int(-7)); V(half_difference(1, 2)); V(half_difference(2, 1));
    T(take_char(1)); T(take_uchar(1)); T(take_unsigned(1)); T(take_long(1)); T(take_ulong(1));

    /* the examples of the task */
    V(60 * 600); a = 60; b = 600; V(a * b); l = a * b; V(l); l = (long)a * b; V(l);
    ua = 3; ub = 5; V((ua - ub) / 2); V((ua - ub) / 2 > 0); a = 3; b = 5; V((a - b) / 2);
    T(ua - ub); T(a - b); T(ua - b); T(a - ub); T((long)ua - ub); T(ua * ub); T(ua + 1L);

    /* ++ and -- */
    c = 127; c++; V(c); c = -128; c--; V(c); c = 127; V(c++); V(c); c = 127; V(++c);
    uc = 255; uc++; V(uc); uc = 0; uc--; V(uc); uc = 255; V(uc++); V(uc); uc = 0; V(--uc);
    i = 32767; i++; V(i); i = -32768; i--; V(i); i = 32767; V(i++); V(++i); V(i--); V(--i);
    u = 65535u; u++; V(u); u = 0; u--; V(u); u = 65535u; V(u++); V(++u); V(--u); V(u--);
    l = 2147483647L; l++; V(l); l--; V(l); V(l++); V(++l); V(l--); V(--l);
    l = 65535L; l++; V(l); l = -65536L; l--; V(l); l = 65535L; V(l++); V(l); V(--l);
    ul = 0xffffffffUL; ul++; V(ul); ul--; V(ul); V(ul++); V(ul--); V(++ul); V(--ul);
    T(c++); T(uc++); T(i++); T(u++); T(l++); T(ul++); T(++c); T(--uc);
    gc = 127; gc++; V(gc); guc = 0; guc--; V(guc); gi = 32767; ++gi; V(gi); gu = 0; --gu; V(gu);
    gl = 0x7fffffffL; gl++; V(gl); gul = 0; gul--; V(gul);

    /* compound assignment */
    c = 100; c += 100; V(c); c = -100; c -= 100; V(c); c = 64; c *= 2; V(c); c = -128; c /= -1; V(c);
    c = 1; c <<= 7; V(c); c = -128; c >>= 3; V(c); c = 100; c += 1000L; V(c); c = -1; c &= 0x7f; V(c);
    uc = 200; uc += 100; V(uc); uc = 10; uc -= 20; V(uc); uc = 16; uc *= 16; V(uc); uc = 255; uc >>= 4; V(uc);
    uc = 255; uc <<= 4; V(uc); uc = 200; uc /= 3; V(uc); uc = 200; uc %= 7; V(uc); uc = 1; uc |= 0x180; V(uc);
    uc = 200; uc += -1; V(uc); uc = 200; uc /= -1; V(uc); uc = 0x80; uc >>= 7; V(uc); uc = 7; uc ^= -1; V(uc);
    i = 30000; i += 30000; V(i); i = -30000; i -= 30000; V(i); i = 300; i *= 300; V(i); i = 300; i *= 300L; V(i);
    i = -7; i /= 2; V(i); i = -7; i %= 2; V(i); i = -7; i /= 2u; V(i); i = -7; i %= 2u; V(i);
    i = -7; i >>= 1; V(i); i = 1; i <<= 15; V(i); i = -1; i <<= 15; V(i); i = 100; i += 100000L; V(i);
    i = -1; i /= 65535u; V(i); i = -1; i *= 65535u; V(i); i = 5; i -= 6u; V(i); i = 5; i &= ~4u; V(i);
    u = 65535u; u += 2; V(u); u = 1; u -= 2; V(u); u = 256; u *= 256; V(u); u = 40000u; u /= 2; V(u);
    u = 40000u; u /= -2; V(u); u = 40000u; u %= 7; V(u); u = 40000u; u >>= 1; V(u); u = 40000u; u <<= 1; V(u);
    u = 40000u; u /= 2L; V(u); u = 40000u; u *= 2L; V(u); u = 40000u; u += -40001L; V(u); u = 1; u -= 2L; V(u);
    l = 2000000000L; l += 2000000000L; V(l); l = 65536L; l *= 65536L; V(l); l = -7; l /= 2; V(l); l = -7; l %= 2; V(l);
    l = -7; l /= 2u; V(l); l = -7; l >>= 1; V(l); l = 1; l <<= 31; V(l); l = 40000L; l *= 40000u; V(l);
    l = -1; l /= 1UL; V(l); l = -1; l %= 10UL; V(l); l = 100000L; l -= 100001u; V(l); l = 5; l *= -1; V(l);
    ul = 0xffffffffUL; ul += 2; V(ul); ul = 1; ul -= 2; V(ul); ul = 0x80000000UL; ul /= 2; V(ul);
    ul = 0x80000000UL; ul >>= 31; V(ul); ul = 1; ul <<= 31; V(ul); ul = 10; ul /= -1; V(ul); ul = 10; ul *= -1; V(ul);
    T(c += 1); T(uc += 1); T(i += 1L); T(u += 1L); T(l += 1); T(ul += 1); T(c <<= 1); T(uc >>= 1L);
    i = 3; V(i += i += 4); V(i);

    /* the conditional operator */
    i = 1; a = -1; ua = 2; l = 3; c = -1; uc = 255; ul = 5;
    T(i ? a : ua); T(i ? a : l); T(i ? ua : l); T(i ? c : uc); T(i ? c : c); T(i ? uc : uc);
    T(i ? a : ul); T(i ? l : ul); T(i ? c : ua); T(i ? c : l); T(i ? uc : ul); T(i ? a : 1u);
    T(i ? -1 : ua); T(i ? a : 40000); T(!i ? a : ua); T(!i ? l : a); T(i ? ua : -1L);
    V((i ? a : ua) < 0); V((i ? a : l) < 0); V((i ? c : uc) < 0); V((i ? a : ua) / 2);

    /* switch */
    V(sw_char(-1)); V(sw_char(127)); V(sw_char('a')); V(sw_char(-128)); V(sw_char(255)); V(sw_char(128));
    V(sw_unsigned(65535u)); V(sw_unsigned(32768u)); V(sw_unsigned(1)); V(sw_unsigned(-1));
    V(sw_int(-1)); V(sw_int(-32768)); V(sw_int(-25536)); V(sw_int(1));
    V(sw_long(1)); V(sw_long(65537L)); V(sw_long(65536L + 65537L)); V(sw_long(-1)); V(sw_long(65535L));
    V(sw_long(0x80000000)); V(sw_long(-2147483647L - 1)); V(sw_uchar(255)); V(sw_uchar(0)); V(sw_uchar(-1));

    /* unary operators and logic */
    c = -128; uc = 128; i = -32768; u = 32768u; l = -2147483647L - 1; ul = 0x80000000UL;
    T(-c); T(-uc); T(-i); T(-u); T(-l); T(-ul); T(~c); T(~uc); T(~i); T(~u); T(~l); T(~ul);
    T(+c); T(+uc); T(+u); T(!c); T(!ul); T(!l); T(c && uc); T(l || ul); T((c, ul)); T((ul, c));
    T(~uc >> 4); T(-uc >> 4); T(uc << 8); T(uc << 9); T(c << 8); T(uc * uc); T(uc * 256 + uc);
    T(c * c); T(c - uc); T(uc - c); T(u * u); T(i * i); T(l * l); T(i * 2L); T(u * 2L); T(u * 65537UL);

    /* comparisons of mixed types */
    i = -1; u = 1; l = -1; ul = 1; c = -1; uc = 255;
    V(i < u); V(i < ul); V(l < u); V(l < ul); V(c < uc); V(c < u); V(i == 65535u); V(l == 65535u);
    V(c == uc); V(c == 255); V(uc == -1); V(i < 0); V(u < 0); V((unsigned char)c == uc); V(u > i);
    V(l < (long)u); V(i > l); V(i >= u); V(l > ul); V((char)uc < 0); V(sizeof(int) - 3 > 0);
    V(sizeof(int) > -1); V(-1 < sizeof(long));
    return 0;
}
