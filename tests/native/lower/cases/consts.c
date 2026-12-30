/* Types and values of constants and of constant expressions, which the
 * compiler folds: size, whether the type is signed, value. */
#include <stdio.h>

void show(char *text, unsigned size, int is_signed, long value)
{
    printf("%-26s %u %c %08lx\n", text, size, is_signed ? 's' : 'u', value);
}

#define T(e) show(#e, sizeof(e), ((e) * 0 - 1) < 0, (long)(e))

enum Small { E_ZERO, E_ONE, E_FOLD = 60 * 600, E_NEXT, E_TOP = 0x7fff, E_BIG = 40000u, E_AFTER,
             E_NEG = -1, E_CHAR = 'A' };

char sized[(60 * 600 + 29600) / 2 + (0x8000 > 0) + (-1 < 0u) + (40000 > 0)];
char sized_by_long[(100000L * 3) / 100000L];
char sized_by_sizeof[sizeof(long) * 3 + sizeof(char)];

int i_from_long = 40000;
unsigned u_from_negative = -1;
unsigned char b_from_negative = -1;
char c_from_large = 200;
long l_from_int_product = 60 * 600;
long l_from_long_product = 60L * 600;
long l_from_unsigned = 0x8000;
long l_from_hex = 0xffff;
long l_from_negative_unsigned = -1u;
unsigned long ul_from_negative = -1;
int table[] = { 60 * 600, 40000u, -32768, 0xffff, 'a', '\377', 1 << 15, 1L << 15 };

int main(void)
{
    int i;
    T(0); T(1); T(32767); T(32768); T(40000); T(65535); T(65536); T(2147483647); T(2147483648);
    T(4294967295);
    T(0x7fff); T(0x8000); T(0xffff); T(0x10000); T(0x7fffffff); T(0x80000000); T(0xffffffff);
    T(077777); T(0100000); T(0177777); T(0200000);
    T(1u); T(65535u); T(65536u); T(1U); T(1l); T(1L); T(1ul); T(1UL); T(1lu); T(0x8000L); T(0xffffffffL);
    T(2147483648L); T(32768u); T(0x8000u);
    T(-1); T(-32767); T(-32768); T(-32769); T(-2147483647); T(-2147483648); T(-0x8000); T(-0xffff);
    T(-1u); T(-1L); T(-1UL); T(~0); T(~0u); T(~0L); T(~0UL); T(~0x8000); T(~32768); T(!0); T(!5);
    T('a'); T('\0'); T('\377'); T('\xff'); T('\x7f'); T('\200'); T('ab'); T('\n'); T('\\'); T('\'');
    T(E_ZERO); T(E_ONE); T(E_FOLD); T(E_NEXT); T(E_TOP); T(E_BIG); T(E_AFTER); T(E_NEG); T(E_CHAR);
    T(sizeof(int)); T(sizeof(long)); T(sizeof(char)); T(sizeof(sizeof(int))); T(sizeof(int) - 3);
    T(sizeof 'a'); T(sizeof "abc"); T(sizeof(40000)); T(sizeof(0x8000)); T(sizeof(1L));
    T(60 * 600); T(60L * 600); T(60u * 600); T(300 * 300); T(30000 + 30000); T(-30000 - 30000);
    T(40000u * 2 / 2); T(40000 * 2 / 2); T(-1 / 2u); T(-1 / 2); T(-7 / 2); T(-7 % 2); T(7 / -2);
    T(7 % -2); T(-7L / 2); T(-7L % 2); T(0x8000 / 2); T(-32768 / 2); T(65535u % 7); T(0xffffffff / 3);
    T(32767 + 1); T(32767 + 1u); T(32767 + 1L); T(0xffff + 1); T(0xffff + 1L); T(-32767 - 2);
    T(1 << 14); T(1 << 15); T(1 << 16); T(1 << 17); T(1 << 31); T(1 << 32); T(1u << 15); T(1u << 16);
    T(1L << 16); T(1L << 31); T(1L << 32); T(1L << 33); T(1UL << 31); T(1UL << 32);
    T(-1 >> 1); T(-1 >> 15); T(-1 >> 16); T(-1 >> 40); T(0x8000 >> 15); T(0x8000 >> 16); T(-1u >> 1);
    T(-1L >> 31); T(-1L >> 32); T(-1UL >> 31); T(-1UL >> 32); T(0x80000000 >> 31); T(-32768 >> 20);
    T(1 << 1L); T(1L << 1); T(1 << 1u); T((char)1 << 15); T((unsigned char)255 << 8);
    T(1 < 2); T(-1 < 0u); T(-1 < 0L); T(-1L < 0u); T(-1 < 1u); T(-1L < 1u); T(-1L < 1UL); T(0x8000 > 0);
    T(32768 > 0); T(-32768 < 0); T(40000 > 0); T(65535 == -1); T(0xffff == -1); T(65535u == -1);
    T(-1 == 0xffffffff); T(-1L == 0xffff); T((char)255 == 255); T((char)255 == -1);
    T((unsigned char)255 == 255); T((int)40000); T((unsigned)-1); T((long)-1); T((unsigned long)-1);
    T((char)200); T((unsigned char)-56); T((char)0x1234); T((int)0x12345678); T((unsigned)0x12345678);
    T((long)(int)40000); T((long)(unsigned)40000); T((long)(char)200); T((unsigned long)(char)200);
    T((unsigned)(char)200); T((int)(unsigned char)200); T((long)40000u); T((unsigned long)-1L);
    T(1 ? 1 : 2u); T(1 ? -1 : 2u); T(0 ? 1L : 2); T(1 ? (char)1 : (char)2); T(1 ? -1 : 2L);
    T(1 ? 0xffff : 1); T(0 ? 1UL : -1); T(1 && 0); T(2 || 0); T(!(2 && 3)); T((1, 2L));
    T(60 * 600 > 0); T(60 * 600 == -29536); T(0x8000 * 2); T(0x8000 * 2L); T(255 * 255); T(255u * 255u);
    T(256 * 256); T(256L * 256); T(65535u * 65535u); T(0xffffffff * 0xffffffff);
    T(~0x7fff); T(-0x7fff - 1); T(- -32768); T(-(-32767 - 1));
    T(5 & 3); T(5 | 3); T(5 ^ 3); T(-1 & 0xff); T(-1 & 0xffffL); T(-1 ^ 1u); T(0x8000 | 1); T(0xff00 & 0x0ff0);
    printf("sized %u %u %u\n", sizeof(sized), sizeof(sized_by_long), sizeof(sized_by_sizeof));
    printf("init %d %u %u %d %ld %ld %ld %ld %ld %lu\n", i_from_long, u_from_negative, b_from_negative,
           c_from_large, l_from_int_product, l_from_long_product, l_from_unsigned, l_from_hex,
           l_from_negative_unsigned, ul_from_negative);
    for (i = 0; i < sizeof(table) / sizeof(table[0]); i++) printf("table %d %d\n", i, table[i]);
    for (i = -2; i < 4; i++) {
        switch (i * 14768) {
        case 60 * 600: printf("case 60*600 for %d\n", i); break;
        case 0x39b0: printf("case 0x39b0 for %d\n", i); break;
        case E_ZERO: printf("case 0 for %d\n", i); break;
        case 44304u: printf("case 44304u for %d\n", i); break;
        default: printf("default for %d\n", i); break;
        }
    }
    return 0;
}
