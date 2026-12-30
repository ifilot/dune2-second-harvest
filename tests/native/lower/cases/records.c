/* Records: sizes and offsets as Borland packs them (no -a), enumeration
 * fields of 16 bits, unions, arrays, records in records; copies by
 * assignment, argument and return. */
#include <stdio.h>

enum Kind { KIND_A, KIND_B = 300, KIND_C };

struct Plain { char c; int i; char d; long l; unsigned char e; };
struct Inner { char tag; long value; };
struct Outer { char first; struct Inner inner; char mid; struct Inner list[3]; int last; };
struct WithEnum { enum Kind kind; char c; enum Kind other; };
union Either { char c; long l; int pair[3]; struct Inner inner; };
struct Odd { char a[3]; int b; char c[5]; long d[2]; };
struct One { char c; };
typedef struct { int x, y; } Point;
typedef struct Box { Point low, high; unsigned char colour; } Box;
struct Words { unsigned low, high; };
union Long { long whole; struct Words half; unsigned char byte[4]; };

#define SIZE(type) printf("sizeof %-18s %u\n", #type, sizeof(type))
#define AT(type, field) printf("offset %-10s %-10s %u\n", #type, #field, at((char *)&probe_##type, (char *)&probe_##type.field))

struct Plain probe_Plain; struct Outer probe_Outer; struct WithEnum probe_WithEnum;
union Either probe_Either; struct Odd probe_Odd; Box probe_Box;

unsigned at(char *base, char *field)
{
    return (unsigned)(field - base);
}

Point make(int x, int y)
{
    Point p;
    p.x = x;
    p.y = y;
    return p;
}

long area(Box box)
{
    box.high.x -= box.low.x;
    box.high.y -= box.low.y;
    return (long)box.high.x * box.high.y;
}

Box grow(Box box, int by)
{
    box.low.x -= by; box.low.y -= by; box.high.x += by; box.high.y += by;
    return box;
}

int main(void)
{
    Box box, other;
    union Long value;
    struct Outer outer, copy;
    struct Plain table[3];
    int i;
    SIZE(struct Plain); SIZE(struct Inner); SIZE(struct Outer); SIZE(struct WithEnum); SIZE(union Either);
    SIZE(struct Odd); SIZE(struct One); SIZE(Point); SIZE(Box); SIZE(union Long); SIZE(enum Kind);
    SIZE(struct Plain[3]); SIZE(char[7]); SIZE(long[3][5]);
    printf("sizeof table %u element %u count %u\n", sizeof(table), sizeof(table[0]), sizeof(table) / sizeof(table[0]));
    AT(Plain, c); AT(Plain, i); AT(Plain, d); AT(Plain, l); AT(Plain, e);
    AT(Outer, first); AT(Outer, inner); AT(Outer, inner.value); AT(Outer, mid); AT(Outer, list);
    AT(Outer, list[1]); AT(Outer, list[2].value); AT(Outer, last);
    AT(WithEnum, kind); AT(WithEnum, c); AT(WithEnum, other);
    AT(Either, c); AT(Either, l); AT(Either, pair[2]); AT(Either, inner.value);
    AT(Odd, a); AT(Odd, b); AT(Odd, c); AT(Odd, d); AT(Odd, d[1]);
    AT(Box, low); AT(Box, low.y); AT(Box, high); AT(Box, high.y); AT(Box, colour);
    printf("pointer steps %ld %ld %ld\n", (long)((char *)(&table[2]) - (char *)table),
           (long)(&table[2] - &table[0]), (long)(&table[0] - &table[2]));

    value.whole = 0x12345678L;
    printf("union %04x %04x %02x %02x %02x %02x\n", value.half.low, value.half.high, value.byte[0],
           value.byte[1], value.byte[2], value.byte[3]);
    value.half.high = 0xffff;
    printf("union %ld\n", value.whole);
    value.byte[3] = 0x7f;
    printf("union %ld\n", value.whole);

    box.low = make(-3, 4);
    box.high = make(300, 304);
    box.colour = 200;
    other = grow(box, 2);
    printf("box %d %d %d %d %u area %ld %ld\n", other.low.x, other.low.y, other.high.x, other.high.y,
           other.colour, area(box), area(grow(other, 1000)));
    for (i = 0; i < sizeof(outer); i++) ((char *)&outer)[i] = i;
    copy = outer;
    copy.list[1].value++;
    printf("outer %d %ld %d %ld %ld %d\n", copy.first, copy.inner.value, copy.mid, copy.list[1].value,
           copy.list[2].value, copy.last);
    probe_WithEnum.kind = KIND_C;
    probe_WithEnum.other = 70000L;
    printf("enum %d %d %u %u\n", probe_WithEnum.kind, probe_WithEnum.other, sizeof(probe_WithEnum.kind), sizeof(KIND_B));
    return 0;
}
