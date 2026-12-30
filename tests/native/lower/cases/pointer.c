/* Pointers on the host: differences (a long in the large model), sizes
 * of what they point to, indexing with every integer type, arrays,
 * strings and their bytes, pointers to functions. */
#include <stdio.h>

void show(char *text, unsigned size, int is_signed, long value)
{
    printf("%-34s %u %c %08lx\n", text, size, is_signed ? 's' : 'u', value);
}

#define T(e) show(#e, sizeof(e), ((e) * 0 - 1) < 0, (long)(e))
#define V(e) printf("%-34s %08lx\n", #e, (long)(e))

struct Item { char tag; long value; int more; };

int numbers[10] = { 0, 10, 20, 30, 40, 50, 60, 70, 80, 90 };
struct Item items[6];
char text[] = "abc\0def\3x\377\\\"\r\n";
char *words[] = { "one", "two", "three" "four", "" };
char square[3][4] = { "ab", "cde", { 'f', 'g', 'h', 'i' } };
long far_longs[4] = { 1, 70000L, -1, 0x12345678L };

int twice(int v) { return v * 2; }
int negate(int v) { return -v; }
int (*operations[2])(int) = { twice, negate };
int apply(int (*operation)(int), int v) { return operation(v); }

unsigned length(const char far *s)
{
    const char far *start = s;
    while (*s) s++;
    return s - start;
}

int main(void)
{
    int *p, *q; struct Item *item; char *s; unsigned char *bytes;
    char c; unsigned char uc; int i; unsigned u; long l; unsigned long ul;
    unsigned n;

    p = &numbers[2]; q = &numbers[9];
    T(p - q); T(q - p); V(p < q); V(p == q); V(p != q); V(q > p); V(p + 7 == q); V(q - 7 == p);
    T(&items[5] - &items[0]); T(&items[0] - &items[5]); T((char *)&items[5] - (char *)&items[0]);
    T(sizeof(numbers)); T(sizeof(numbers) / sizeof(numbers[0])); T(sizeof(items)); T(sizeof(*item));
    T(sizeof(item->value)); T(sizeof(text)); T(sizeof(words) / sizeof(words[0]) + 0L); T(sizeof(square));
    T(sizeof(square[0])); T(sizeof("abc")); T(sizeof("a" "bc\0")); T(sizeof(*p)); T(sizeof(numbers[0] + 1L));
    T(sizeof(char)); T(sizeof(c + c)); T(sizeof(uc + 1)); T(sizeof(u * 1L)); T(sizeof((char)i));

    c = 3; uc = 4; i = 5; u = 6; l = 7; ul = 8;
    V(numbers[c]); V(numbers[uc]); V(numbers[i]); V(numbers[u]); V(numbers[l]); V(numbers[ul]);
    V(*(numbers + c)); V(*(c + numbers)); V(c[numbers]); V(*(q - uc)); V(*(q - l)); V(q[-2]); V(q[-c]);
    c = -1; i = -2; l = -3; V(q[c]); V(q[i]); V(q[l]); V(*(q + c)); V(*(q + i)); V(*(q + l));
    p = numbers; V(*p++); V(*p); V(*++p); V(*p--); V(*--p); p += 3; V(*p); p -= 2; V(*p);
    uc = 2; p += uc; V(*p); l = 2; p += l; V(*p); p -= l; V(*p); V((*p)++); V(*p); V(++*p); V(--(*p));
    i = 1; V(numbers[i++]); V(numbers[i]); V(i); V(numbers[++i]); V(numbers[i--]); V(numbers[--i]);

    for (i = 0; i < 6; i++) { items[i].tag = 'A' + i; items[i].value = i * 100000L; items[i].more = -i; }
    item = items; item += 2; V(item->tag); V(item->value); V((item + 1)->value); V(item[2].more); V((*item).more);
    item++; V(item->tag); V(item - items); V((--item)->tag); V(item++->more); V(item->more);
    V(sizeof(struct Item) * 3); V((char *)(item + 1) - (char *)item);

    V(length(text)); V(length(text + 4)); V(sizeof(text)); bytes = (unsigned char *)text;
    for (n = 0; n < sizeof(text); n++) printf("%02x ", bytes[n]);
    printf("\n");
    s = text; V(s[9]); V((unsigned char)s[9]); V(s[9] == '\377'); V(s[9] == 255); V(bytes[9] == 255); V(bytes[9] == '\377');
    V(text[8] == 'x'); V('x'); V("abc"[1]); V(*"\200"); V(length(words[2])); V(length(words[3]));
    V(words[2][5]); V(square[1][2]); V(square[2][3]); V(square[0][3]); V(*(*(square + 1) + 1));
    V(far_longs[1]); V(*(far_longs + 3)); V(*(int *)&far_longs[1]); V(((int *)far_longs)[3]); V(((char *)far_longs)[8]);
    V(*(unsigned *)&far_longs[2]); V(((unsigned char *)far_longs)[12]); V(*(long *)((char *)far_longs + 4));

    V(operations[0](21)); V(operations[1](21)); V((*operations[1])(-5)); V(apply(twice, 7)); V(apply(operations[1], 7));
    V(operations[0] == twice); V(operations[0] == negate); V(apply(i ? negate : twice, 3));
    p = 0; V(p == 0); V(!p); V(p != NULL); p = numbers; V(p == 0); V(!p); V(p && *p); V(p ? 1 : 2);
    return 0;
}
