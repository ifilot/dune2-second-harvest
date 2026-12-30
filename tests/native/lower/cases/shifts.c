/* Shifts whose count is not a constant below the width: what the code of
 * the compiler and its helpers for long give on a 386 for every count,
 * and shifts of variables by constant counts up to and past the width. */
#include <stdio.h>

unsigned shl16(unsigned x, unsigned n) { return x << n; }
unsigned shr16(unsigned x, unsigned n) { return x >> n; }
int sal16(int x, unsigned n) { return x << n; }
int sar16(int x, unsigned n) { return x >> n; }
unsigned long shl32(unsigned long x, unsigned n) { return x << n; }
unsigned long shr32(unsigned long x, unsigned n) { return x >> n; }
long sal32(long x, unsigned n) { return x << n; }
long sar32(long x, unsigned n) { return x >> n; }
unsigned char shl8(unsigned char x, unsigned n) { return x << n; }
char sar8(char x, unsigned n) { return x >> n; }
unsigned by_int(unsigned x, int n) { return x << n; }
unsigned by_long(unsigned x, long n) { return x >> n; }
unsigned by_char(unsigned x, char n) { return x << n; }
unsigned by_uchar(unsigned x, unsigned char n) { return x >> n; }
unsigned long long_by_long(unsigned long x, long n) { return x << n; }
long long_by_char(long x, char n) { return x >> n; }

#define FIXED(n) \
    printf("fixed %2d: %04x %04x %04x %04x %08lx %08lx %08lx %08lx %04x %04x\n", n, u << n, u >> n, i << n, \
           i >> n, ul << n, ul >> n, l << n, l >> n, uc << n, c >> n)

int main(void)
{
    static unsigned counts[] = { 0, 1, 2, 7, 8, 9, 14, 15, 16, 17, 18, 23, 24, 30, 31, 32, 33, 34, 39, 40, 46,
                                 47, 48, 49, 55, 56, 62, 63, 64, 65, 79, 80, 81, 95, 96, 97, 127, 128, 129,
                                 255, 256, 257, 271, 272, 287, 288, 303, 304, 511, 512, 1000, 32767, 32768u,
                                 65535u };
    unsigned k, n;
    unsigned u = 0x8421; int i = 0x8421; unsigned long ul = 0x84218421UL; long l = 0x84218421UL;
    unsigned char uc = 0x81; char c = 0x81;
    for (k = 0; k < sizeof(counts) / sizeof(counts[0]); k++) {
        n = counts[k];
        printf("%5u: %04x %04x %04x %04x %08lx %08lx %08lx %08lx %02x %02x\n", n, shl16(0x8421, n),
               shr16(0x8421, n), sal16(0x8421, n), sar16(0x8421, n), shl32(0x84218421UL, n),
               shr32(0x84218421UL, n), sal32(0x84218421UL, n), sar32(0x84218421UL, n), shl8(0x81, n),
               (unsigned char)sar8(0x81, n));
        printf("       %04x %04x %04x %04x %08lx %08lx %08lx %08lx\n", shl16(0x7bde, n), shr16(0x7bde, n),
               sal16(0x7bde, n), sar16(0x7bde, n), shl32(0x7bdef7bdUL, n), shr32(0x7bdef7bdUL, n),
               sal32(0x7bdef7bdL, n), sar32(0x7bdef7bdL, n));
        printf("       %04x %04x %04x %04x %08lx %08lx\n", by_int(0x8421, n), by_long(0x8421, n),
               by_char(0x8421, n), by_uchar(0x8421, n), long_by_long(0x84218421UL, n), long_by_char(0x84218421UL, n));
    }
    printf("negative: %04x %04x %04x %04x %08lx %08lx\n", by_int(0x8421, -1), by_int(0x8421, -31),
           by_long(0x8421, -1L), by_long(0x8421, -65535L), long_by_long(0x84218421UL, -1L),
           long_by_long(0x84218421UL, 65536L + 4));
    printf("long count: %04x %04x %08lx\n", by_long(0x8421, 65536L), by_long(0x8421, 65537L),
           long_by_long(0x84218421UL, 0x10020L));
    FIXED(0); FIXED(1); FIXED(4); FIXED(7); FIXED(8); FIXED(9); FIXED(15); FIXED(16); FIXED(17); FIXED(24);
    FIXED(31); FIXED(32); FIXED(33); FIXED(40); FIXED(47); FIXED(48); FIXED(49); FIXED(63); FIXED(64);
    u = 0x7bde; i = 0x7bde; ul = 0x7bdef7bdUL; l = 0x7bdef7bdL; uc = 0x7e; c = 0x7e;
    FIXED(1); FIXED(8); FIXED(15); FIXED(16); FIXED(17); FIXED(31); FIXED(32); FIXED(33); FIXED(48);
    u = 3; u <<= 15; printf("%04x ", u); u <<= 1; printf("%04x ", u); u = 3; u <<= 16; printf("%04x ", u);
    u = 0xc000; n = 16; u >>= n; printf("%04x ", u); u = 0xc000; n = 32; u >>= n; printf("%04x ", u);
    ul = 3; n = 32; ul <<= n; printf("%08lx ", ul); ul = 3; n = 48; ul <<= n; printf("%08lx ", ul);
    l = -8; n = 32; l >>= n; printf("%08lx ", l); l = -8; n = 33; l >>= n; printf("%08lx\n", l);
    return 0;
}
