/* Strings, memory, character classes, rand, qsort, fnsplit. */
#include "rtltest.h"

static char a[64], b[64];

static void fill(char *to)
{
    static const char alphabet[] = "aAbBzZ_[{@`09 ,\r\n\x81\xE1\xFF";
    int n, i;
    n = fuzz(6);
    for (i = 0; i < n; i++) to[i] = alphabet[fuzz(sizeof alphabet - 1)];
    to[n] = 0;
}

static void base(void)
{
    int i;
    for (i = 0; i < 40; i++) a[i] = (char)('A' + i);
    a[40] = 0;
}

static void offset(const char *p, const char *from)
{
    if (p)
        out_value("at", (I32)(p - from));
    else
        out_s("null ");
}

static void compare(void)
{
    int i, n;
    for (i = 0; i < 600; i++) {
        fill(a);
        fill(b);
        out_str(a);
        out_str(b);
        n = fuzz(5);
        out_value(" cmp", strcmp(a, b));
        out_value("icmp", stricmp(a, b));
        out_value("imem", memicmp(a, b, n));
        out_value("mem", memcmp(a, b, n));
        offset(strstr(a, b), a);
        offset(strpbrk(a, b), a);
        out_value("cspn", strcspn(a, b));
        offset(strchr(a, b[0]), a);
        offset(strrchr(a, b[0]), a);
        offset(memchr(a, b[0], n), a);
        strupr(a);
        out_str(a);
        out_nl();
    }
}

static void copies(void)
{
    int from, to, n, i;
    for (i = 0; i < 300; i++) {
        from = fuzz(12);
        to = fuzz(12);
        n = fuzz(20);
        out_value("from", from);
        out_value("to", to);
        out_value("n", n);
        base();
        memcpy(a + to, a + from, n);
        out_bytes(a, 40);
        base();
        memmove(a + to, a + from, n);
        out_bytes(a, 40);
        base();
        a[from + n] = 0;
        if (to <= from) {           /* upwards the copy would not end */
            strcpy(a + to, a + from);
            out_bytes(a, 40);
        }
        base();
        a[from + n % 6] = 0;
        memset(b, '#', sizeof b);
        strncpy(b + to, a + from, n);
        out_bytes(b, 40);
        strcat(b, "tail");
        out_value("len", strlen(b));
        memset(b + to, 'm', n);
        out_bytes(b, 40);
        out_nl();
    }
}

static void tokens(void)
{
    static const char alphabet[] = "abc,;\n\r ";
    char *p;
    int i, j, n;
    for (i = 0; i < 300; i++) {
        n = fuzz(20);
        for (j = 0; j < n; j++) a[j] = alphabet[fuzz(sizeof alphabet - 1)];
        a[n] = 0;
        out_str(a);
        p = strtok(a, ",");
        for (j = 0; j < 12; j++) {
            out_str(p);
            if (!p) out_value("", 0);
            p = strtok(0, j & 1 ? ",\n\r" : (j & 2 ? "; " : ","));
        }
        out_nl();
    }
}

static void classes(void)
{
    int c;
    for (c = -1; c <= 300; c++) {
        out_value("c", c);
        out_value("u", toupper(c));
        out_value("l", tolower(c));
        if (c < 128) {
            out_value("s", isspace(c) != 0);
            out_value("an", isalnum(c) != 0);
            out_value("lo", islower(c) != 0);
        }
        out_nl();
    }
    out_value("u", toupper(-2));
    out_value("u", toupper(-200));
    out_value("l", tolower(-32767 - 1));
    out_nl();
}

static void random_numbers(void)
{
    static const U16 seeds[] = {0, 1, 0x1234, 0x7fff, 0x8000U, 0xffffU};
    int i, j;
    for (j = 0; j < 5; j++) out_value("first", rand());
    for (i = 0; i < 6; i++) {
        srand(seeds[i]);
        out_value("seed", seeds[i]);
        for (j = 0; j < 50; j++) {
            out_l(rand());
            out_c(' ');
        }
        out_nl();
    }
}

typedef struct {
    I16 rank;
    I16 tag;
    char pad[3];
} Item;

static I16 far by_rank(const void *left, const void *right)
{
    return ((const Item *)right)->rank - ((const Item *)left)->rank;
}

static int far by_rank_int(const void *left, const void *right)
{
    return by_rank(left, right);
}

static void sorting(void)
{
    static Item items[80];
    int i, j, n, kinds;
    for (i = 0; i < 500; i++) {
        n = i < 80 ? i % 40 : fuzz(70);
        kinds = 1 + fuzz(i & 1 ? 4 : 1000);
        for (j = 0; j < n; j++) {
            items[j].rank = (I16)fuzz(kinds);
            items[j].tag = (I16)j;
            if (i % 7 == 0) items[j].rank = (I16)j;
            if (i % 11 == 0) items[j].rank = (I16)-j;
        }
#ifdef __TURBOC__
        qsort(items, n, sizeof(Item), by_rank_int);
#else
        qsort(items, n, sizeof(Item), by_rank);
#endif
        out_value("n", n);
        for (j = 0; j < n; j++) {
            out_l(items[j].tag);
            out_c(' ');
        }
        out_nl();
    }
}

static void split(const char *path)
{
    static char drive[8], dir[80], name[16], ext[8];
    int flags;
    drive[0] = dir[0] = name[0] = ext[0] = 0;
    flags = fnsplit(path, drive, dir, name, ext);
    out_str(path);
    out_value(" f", flags);
    out_str(drive);
    out_str(dir);
    out_str(name);
    out_str(ext);
    memset(a, 0, sizeof a);
    fnsplit(path, 0, 0, a, 0);
    out_str(a);
    out_nl();
}

static void paths(void)
{
    static const char *list[] = {
        "", "SBDIG.ADV", "C:\\DUNE2\\ALFX.DRV", "c:name", "a.b.c", ".x",
        "..", ".", "dir\\", "dir\\sub\\file", "A:\\.\\..\\x.y", "name.",
        "longfilename.extension", "x*.?", "  lead.ex", "a/b/c.d", ":x",
        "\\", "noext", "C:", "..\\up", "verylongdirectory\\n.e"};
    int i;
    for (i = 0; i < sizeof list / sizeof list[0]; i++) split(list[i]);
}

int main(void)
{
    compare();
    copies();
    tokens();
    classes();
    random_numbers();
    sorting();
    paths();
    return 0;
}
