/* Operands of 8 bits: what Borland does in 8 bits where C promotes to
 * int. & | ^ and the comparisons of two 8-bit operands, ?: with two
 * 8-bit arms, unsigned char /= char, and a char compared with a constant
 * of type unsigned char. */
#include <stdio.h>

/* Borland stops at a hundred warnings. */
#pragma warn -rng
#pragma warn -sig

void show(char *text, unsigned size, int is_signed, long value)
{
    printf("%-34s %u %c %08lx\n", text, size, is_signed ? 's' : 'u', value);
}

#define T(e) show(#e, sizeof(e), ((e) * 0 - 1) < 0, (long)(e))
#define V(e) printf("%-34s %08lx\n", #e, (long)(e))

char c, c2; unsigned char uc, uc2; int i; unsigned u; long l;
char cs[8] = { -128, -127, -2, -1, 0, 1, 126, 127 };
unsigned char us[8] = { 0, 1, 126, 127, 128, 129, 254, 255 };

char fc(int v) { return v; }
unsigned char fu(int v) { return v; }

/* A char against a constant of type unsigned char, every comparison in
 * both directions, for eight values of the char. */
#define KU(K) \
    for (r1 = r2 = r3 = 0, k = 0; k < 8; k++) { \
        c = cs[k]; i = cs[k]; \
        r1 = r1 << 4 | (c < (unsigned char)K) << 3 | (c > (unsigned char)K) << 2 | (c <= (unsigned char)K) << 1 | (c >= (unsigned char)K); \
        r2 = r2 << 4 | ((unsigned char)K < c) << 3 | ((unsigned char)K > c) << 2 | ((unsigned char)K <= c) << 1 | ((unsigned char)K >= c); \
        r3 = r3 << 4 | ((c | c) < (unsigned char)K) << 3 | (fc(i) > (unsigned char)K) << 2 | ((unsigned char)K <= (char)i) << 1 | (c == (unsigned char)K); \
    } \
    printf("char, (unsigned char)%-4s %08lx %08lx %08lx\n", #K, r1, r2, r3)

/* An unsigned char against a constant of type char. */
#define KC(K) \
    for (r1 = r2 = r3 = 0, k = 0; k < 8; k++) { \
        uc = us[k]; i = us[k]; \
        r1 = r1 << 4 | (uc < (char)K) << 3 | (uc > (char)K) << 2 | (uc <= (char)K) << 1 | (uc >= (char)K); \
        r2 = r2 << 4 | ((char)K < uc) << 3 | ((char)K > uc) << 2 | ((char)K <= uc) << 1 | ((char)K >= uc); \
        r3 = r3 << 4 | ((uc | uc) < (char)K) << 3 | (fu(i) > (char)K) << 2 | ((char)K <= (unsigned char)i) << 1 | (uc == (char)K); \
    } \
    printf("unsigned char, (char)%-4s %08lx %08lx %08lx\n", #K, r1, r2, r3)

/* The same against constants of type int: nothing special. */
#define KI(K) \
    for (r1 = r2 = 0, k = 0; k < 8; k++) { \
        c = cs[k]; uc = us[k]; \
        r1 = r1 << 4 | (c < K) << 3 | (c > K) << 2 | (c == K) << 1 | (K >= c); \
        r2 = r2 << 4 | (uc < K) << 3 | (uc > K) << 2 | (uc == K) << 1 | (K >= uc); \
    } \
    printf("int constant %-4s %08lx %08lx\n", #K, r1, r2)

int main(void)
{
    unsigned long r1, r2, r3; int k, a, b;
    unsigned char y; char x; int z;

    KU(0); KU(1); KU(126); KU(127); KU(128); KU(129); KU(254); KU(255);
    KU((100 + 27)); KU((100 + 28)); KU(sizeof(long)); KU('\177'); KU(0x80);
    KC(-128); KC(-127); KC(-2); KC(-1); KC(0); KC(1); KC(126); KC(127);
    KI(-129); KI(-128); KI(-1); KI(0); KI(127); KI(128); KI(255); KI(256); KI('\377'); KI(255u); KI(-1L);

    /* Two variables, an expression and a call on either side. */
    for (a = 0; a < 8; a++) {
        r1 = r2 = r3 = 0;
        for (b = 0; b < 8; b++) {
            c = cs[a]; uc = us[b]; i = cs[a]; u = us[b];
            r1 = r1 << 4 | (c < uc) << 3 | (uc < c) << 2 | (c == uc) << 1 | (c >= uc);
            r2 = r2 << 4 | ((c | c) < fu(u)) << 3 | (fu(u) < (char)i) << 2 | (fc(i) == (unsigned char)u) << 1 | ((c & c) >= (uc | uc));
            r3 = r3 << 4 | ((c & uc) == (c | uc)) << 3 | ((c ^ uc) < c) << 2 | ((i ? c : uc) < 0) << 1 | ((c | uc) > (unsigned char)127);
        }
        printf("char %4d: %08lx %08lx %08lx\n", cs[a], r1, r2, r3);
    }

    c = -1; c2 = 3; uc = 255; uc2 = 0x81; i = -1; u = 255;
    T(c & uc); T(c | uc); T(c ^ c); T(uc & uc2); T(c & c2); T(c & (unsigned char)0x7f); T(c | (unsigned char)0x80);
    T(uc & (char)-2); T(c & 0x7f); T(uc | 0x100); T(c & 'a'); T(uc ^ '\377'); T(c & 255u); T(uc & 1L);
    T((c & uc) + 0); T((c & uc) == 255); T((c & uc) == -1); T((c | 0x80) == c); T((uc & c2) < 0); T(~(c & uc)); T(-(c & uc));
    T((c & uc) + (c & uc)); T((c & uc) & 0x1ff); T((c & uc) & (c | uc)); T((c & uc) << 4); T((c & uc) * 2); T(!(c ^ uc));
    T(i ? c : uc); T(i ? c : c2); T(i ? uc : uc2); T(i ? c : 255); T(i ? uc : -1); T(i ? c : 'a'); T(i ? uc : (unsigned char)1);
    T(i ? c : (char)1); T(0 ? c : uc); T((i ? c : uc) + 1); T(i ? (c & uc) : c); T(i ? c & uc : 300);
    T(c == uc); T(c != uc); T(c < uc); T(uc > c); T(c == 255); T(uc == -1); T(c == '\377'); T(uc == '\377');
    T(c == (unsigned char)255); T(uc == (char)-1); T(uc < (char)-1); T(c < (unsigned char)1); T(c > (unsigned char)127);
    T(c + uc); T(c - uc); T(c * uc); T(uc / c2); T(uc % c2); T(c << 1); T(uc >> 1); T(c >> c2); T(-c); T(~uc); T(+c); T(!c);
    i = c & uc; l = c & uc; u = c | c2; V(i); V(l); V(u);
    switch (c & uc) { case 255: printf("switch 255\n"); break; case -1: printf("switch -1\n"); break; default: printf("switch other\n"); }
    printf("variadic %d %d %d %d\n", c & uc, c & c, i ? c : uc, c == uc);

    /* Division: only unsigned char /= char and %= are done in 8 bits. */
    for (a = 0; a < 8; a++) {
        r1 = r2 = r3 = 0;
        for (b = 0; b < 8; b++) {
            if (cs[b] == 0) continue;
            c = cs[b];
            y = us[a]; y /= c; r1 = r1 * 3 + y;
            y = us[a]; y %= c; r1 = r1 * 5 + y;
            y = us[a]; y = y / c; r2 = r2 * 3 + y;
            y = us[a]; y = y % c; r2 = r2 * 5 + y;
            y = us[a]; z = y / c; r3 = r3 * 3 + z;
            y = us[a]; y /= (c | c); r3 = r3 * 5 + y;
            y = us[a]; y /= fc(cs[b]); r3 = r3 * 7 + y;
            y = us[a]; y /= c + 0; r3 = r3 * 3 + y;
            if (!(cs[a] == -128 && c == -1)) { x = cs[a]; x /= c; r2 = r2 * 3 + x; }
            if (us[b]) { x = cs[a]; x /= us[b]; r1 = r1 * 3 + x; x = cs[a]; x %= us[b]; r1 = r1 * 3 + x; }
        }
        printf("divide %3d: %08lx %08lx %08lx\n", us[a], r1, r2, r3);
    }
    y = 200; y /= (char)-2; V(y); y = 200; y %= (char)-3; V(y); y = 200; y = y / (char)-2; V(y);
    y = 200; y *= (char)-2; V(y); y = 200; y >>= (char)1; V(y); y = 200; y += (char)-1; V(y); y = 200; y -= (char)-100; V(y);
    x = -100; x /= (unsigned char)200; V(x); x = -100; x %= (unsigned char)7; V(x); x = 127; x += (char)1; V(x);
    return 0;
}
