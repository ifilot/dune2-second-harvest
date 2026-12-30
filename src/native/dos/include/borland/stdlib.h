/* <stdlib.h>. atoi is a macro on atol, and min and max are macros, as
 * in Borland's header when __STDC__ is not set. */
#ifndef DOS_LOWER_STDLIB_H
#define DOS_LOWER_STDLIB_H
#include "_lower.h"

typedef struct { int quot; int rem; } div_t;

#define RAND_MAX 0x7FFFU

int abs(int x);
long atol(const char far *s);
div_t div(int numer, int denom);
void exit(int status);
void free(void far *block);
char far *getenv(const char far *name);
long labs(long x);
void far *malloc(size_t size);
void qsort(void far *base, size_t nelem, size_t width,
           int (*fcmp)(const void far *, const void far *));
int rand(void);
void srand(unsigned seed);
long strtol(const char far *s, char far *far *endptr, int radix);

extern unsigned _psp;

#define max(a, b) (((a) > (b)) ? (a) : (b))
#define min(a, b) (((a) < (b)) ? (a) : (b))
#define atoi(s) ((int)atol(s))

#endif
