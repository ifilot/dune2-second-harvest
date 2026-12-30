/* Bit-fields: where Borland puts them, how they promote, what an
 * assignment to one yields. */
#include <stdio.h>

void show(char *text, unsigned size, int is_signed, long value)
{
    printf("%-30s %u %c %08lx\n", text, size, is_signed ? 's' : 'u', value);
}

#define T(e) show(#e, sizeof(e), ((e) * 0 - 1) < 0, (long)(e))
/* sizeof may not be applied to a bit-field: B shows it promoted. */
#define B(e) show(#e, sizeof((e) + 0), (((e) + 0) * 0 - 1) < 0, (long)(e))
#define V(e) printf("%-30s %08lx\n", #e, (long)(e))

struct Tile { unsigned ground:9; unsigned overlay:7; unsigned char flags; unsigned char index; };
struct Mixed { int a:3; unsigned b:5; char c; };
struct Nibbles { unsigned a:4; unsigned b:4; unsigned c:8; };
struct Three { unsigned a:3; unsigned b:10; unsigned c:3; };
struct Middle { char x; unsigned a:4; unsigned b:4; unsigned c:8; char y; };
struct Signed { int a:1; int b:7; int c:8; };
struct Single { unsigned a:1; unsigned b:1; unsigned c:1; unsigned d:13; };
struct Short { unsigned a:3; char tail; };
struct Twelve { unsigned a:12; unsigned b:4; long tail; };
struct Bytes { unsigned char a:3; unsigned char b:5; char c:4; char d:4; };

void dump(char *name, void *record, unsigned size)
{
    unsigned i;
    printf("%-12s", name);
    for (i = 0; i < size; i++) printf(" %02x", ((unsigned char *)record)[i]);
    printf("\n");
}

void clear(void *record, unsigned size)
{
    unsigned i;
    for (i = 0; i < size; i++) ((unsigned char *)record)[i] = 0;
}

#define PLACE(type, field, name) \
    { type r; clear(&r, sizeof(r)); r.field = -1; dump(name, &r, sizeof(r)); }

int main(void)
{
    struct Tile t; struct Mixed m; struct Signed s; struct Single o; struct Bytes b;
    int i; long l;
    printf("sizes %u %u %u %u %u %u %u %u %u %u\n", sizeof(struct Tile), sizeof(struct Mixed),
           sizeof(struct Nibbles), sizeof(struct Three), sizeof(struct Middle), sizeof(struct Signed),
           sizeof(struct Single), sizeof(struct Short), sizeof(struct Twelve), sizeof(struct Bytes));
    PLACE(struct Tile, ground, "Tile.ground"); PLACE(struct Tile, overlay, "Tile.overlay");
    PLACE(struct Tile, flags, "Tile.flags"); PLACE(struct Tile, index, "Tile.index");
    PLACE(struct Mixed, a, "Mixed.a"); PLACE(struct Mixed, b, "Mixed.b"); PLACE(struct Mixed, c, "Mixed.c");
    PLACE(struct Nibbles, a, "Nibbles.a"); PLACE(struct Nibbles, b, "Nibbles.b"); PLACE(struct Nibbles, c, "Nibbles.c");
    PLACE(struct Three, a, "Three.a"); PLACE(struct Three, b, "Three.b"); PLACE(struct Three, c, "Three.c");
    PLACE(struct Middle, x, "Middle.x"); PLACE(struct Middle, a, "Middle.a"); PLACE(struct Middle, b, "Middle.b");
    PLACE(struct Middle, c, "Middle.c"); PLACE(struct Middle, y, "Middle.y");
    PLACE(struct Signed, a, "Signed.a"); PLACE(struct Signed, b, "Signed.b"); PLACE(struct Signed, c, "Signed.c");
    PLACE(struct Single, a, "Single.a"); PLACE(struct Single, b, "Single.b"); PLACE(struct Single, c, "Single.c");
    PLACE(struct Single, d, "Single.d"); PLACE(struct Short, a, "Short.a"); PLACE(struct Short, tail, "Short.tail");
    PLACE(struct Twelve, a, "Twelve.a"); PLACE(struct Twelve, b, "Twelve.b"); PLACE(struct Twelve, tail, "Twelve.tail");
    PLACE(struct Bytes, a, "Bytes.a"); PLACE(struct Bytes, b, "Bytes.b"); PLACE(struct Bytes, c, "Bytes.c");
    PLACE(struct Bytes, d, "Bytes.d");

    clear(&t, sizeof(t));
    t.ground = 5; t.overlay = 3; t.flags = 0x81; t.index = 7;
    dump("Tile set", &t, sizeof(t));
    B(t.ground); B(t.overlay); T(t.ground - 6); T(t.ground + t.overlay); T(-t.ground); T(~t.overlay);
    T(t.ground << 8); T(t.ground * 20000); T(t.overlay - 4L); T(t.ground > -1); T(t.ground - 6 < 0);
    V(t.ground = 0x3ff); V(t.ground); V(t.overlay = 200); V(t.overlay); V(t.ground = -1); V(t.overlay = -1);
    t.ground = 511; t.ground++; V(t.ground); t.ground--; V(t.ground); t.overlay = 0; t.overlay--; V(t.overlay);
    t.ground = 500; t.ground += 20; V(t.ground); t.ground = 3; t.ground -= 5; V(t.ground);
    t.ground = 1; t.ground <<= 8; V(t.ground); t.ground <<= 1; V(t.ground); t.overlay = 127; t.overlay >>= 3; V(t.overlay);
    t.ground = 300; t.overlay = 100; V(t.ground++); V(++t.ground); V(t.overlay--); V(--t.overlay);
    B(t.ground++); B(t.ground = 1); B(t.ground += 1);
    dump("Tile after", &t, sizeof(t));
    i = 0x1234; t.ground = i; t.overlay = i; V(t.ground); V(t.overlay); l = 0x12345678L; t.ground = l; V(t.ground);

    clear(&m, sizeof(m));
    m.a = 7; m.b = 31; m.c = -1; V(m.a); V(m.b); B(m.a); B(m.b); T(m.a < 0); T(m.b - 32); T(m.a + m.b);
    m.a = 3; m.a++; V(m.a); m.a = -4; m.a--; V(m.a); m.a = 3; V(m.a++); ++m.a; V(m.a); m.a = 5; V(m.a); m.a = -5; V(m.a);
    m.b = 31; m.b++; V(m.b); m.b += 33; V(m.b); V(m.b = 40); m.a = 2; m.a *= 3; V(m.a);
    dump("Mixed", &m, sizeof(m));

    clear(&s, sizeof(s));
    s.a = 1; s.b = 64; s.c = 200; V(s.a); V(s.b); V(s.c); B(s.a); B(s.c); s.b = 63; s.b++; V(s.b);
    s.c = 127; s.c++; V(s.c); V(s.a == 1); V(s.a == -1); V(s.c < 0);
    clear(&o, sizeof(o));
    o.a = 1; o.c = 3; o.d = 0x1fff; V(o.a); V(o.b); V(o.c); V(o.d); o.d++; V(o.d); B(o.a); B(o.d); T(o.a - 2);
    V(o.b = 2); V(o.b); o.a ^= 1; V(o.a); o.a ^= 1; V(o.a); o.b |= 1; V(o.b); V(!o.a);
    dump("Single", &o, sizeof(o));
    clear(&b, sizeof(b));
    b.a = 7; b.b = 31; b.c = 15; b.d = 7; V(b.a); V(b.b); V(b.c); V(b.d); B(b.a); B(b.c); T(b.a - 8); T(b.b + b.a);
    b.a++; V(b.a); b.d++; V(b.d);
    dump("Bytes", &b, sizeof(b));
    return 0;
}
