/* Variable arguments: what the default promotions pass, and a routine of
 * the program that takes them with va_arg. */
#include <stdarg.h>
#include <stdio.h>

char buffer[200];

long sum(int count, ...)
{
    va_list arguments;
    long total = 0;
    va_start(arguments, count);
    while (count--) total += va_arg(arguments, int);
    va_end(arguments);
    return total;
}

long mixed(const char far *kinds, ...)
{
    va_list arguments;
    long total = 0;
    char far *s;
    va_start(arguments, kinds);
    for (; *kinds; kinds++) {
        switch (*kinds) {
        case 'i': total += va_arg(arguments, int); break;
        case 'u': total += va_arg(arguments, unsigned); break;
        case 'l': total += va_arg(arguments, long); break;
        case 'L': total += va_arg(arguments, unsigned long); break;
        case 's':
            s = va_arg(arguments, char far *);
            while (*s) total += *s++;
            break;
        case 'p': total += *va_arg(arguments, int far *); break;
        }
        printf("%c %ld\n", *kinds, total);
    }
    va_end(arguments);
    return total;
}

void say(const char far *format, ...)
{
    va_list arguments;
    va_start(arguments, format);
    vsprintf(buffer, format, arguments);
    va_end(arguments);
    printf("[%s]\n", buffer);
}

int main(void)
{
    char c = -3; unsigned char uc = 253; int i = -30000; unsigned u = 40000u; long l = -100000L;
    unsigned long ul = 3000000000UL;
    int number = 77;
    printf("%d %d %u %d %u %ld %lu\n", c, uc, uc, i, u, l, ul);
    printf("%d %u %ld %ld %lu\n", c + uc, u + 1, l - 1, (long)i * 4, ul + ul);
    printf("%d %d %ld %u\n", 60 * 600, i * 4, u * 2L, u * 2);
    printf("%d %u %ld %d\n", c * 100, uc * 300, c * 100000L, (char)(uc + 4));
    printf("%x %04x %lx %08lx %X\n", c, uc, l, ul, u);
    printf("%c%c%c %s %5d|%-5d|%05d %3u %%\n", 'a', 98, c + 102, "text", 42, 42, 42, uc);
    printf("%ld %ld %ld\n", 40000, 0x8000 + 0L, 65536);
    printf("%u %u %u\n", sizeof(int), sizeof(l), sizeof(buffer));
    printf("%ld %ld\n", sum(3, 30000, 30000, 30000), sum(4, c, uc, i, 'a'));
    printf("%ld\n", sum(2, u, -1));
    printf("%ld\n", mixed("iulLspi", c, u, l, ul, "AB", &number, uc));
    say("%d and %ld and %s and %u", i, l, "words", u);
    say("%c %x %lx", 'z', u, ul);
    sprintf(buffer, "%d,%u,%ld", -1, -1, -1L);
    printf("%s\n", buffer);
    sprintf(buffer, "%s-%d", "part", sprintf(buffer + 100, "%d", 12345));
    printf("%s\n", buffer);
    return 0;
}
