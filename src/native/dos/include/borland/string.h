/* <string.h>, and <mem.h> which includes it. */
#ifndef DOS_LOWER_STRING_H
#define DOS_LOWER_STRING_H
#include "_lower.h"

void far *memchr(const void far *s, int c, size_t n);
int memcmp(const void far *s1, const void far *s2, size_t n);
void far *memcpy(void far *dest, const void far *src, size_t n);
int memicmp(const void far *s1, const void far *s2, size_t n);
void far *memmove(void far *dest, const void far *src, size_t n);
void far *memset(void far *s, int c, size_t n);
char far *strcat(char far *dest, const char far *src);
char far *strchr(const char far *s, int c);
int strcmp(const char far *s1, const char far *s2);
char far *strcpy(char far *dest, const char far *src);
size_t strcspn(const char far *s1, const char far *s2);
int stricmp(const char far *s1, const char far *s2);
size_t strlen(const char far *s);
char far *strncpy(char far *dest, const char far *src, size_t maxlen);
char far *strpbrk(const char far *s1, const char far *s2);
char far *strrchr(const char far *s, int c);
char far *strstr(const char far *s1, const char far *s2);
char far *strtok(char far *s1, const char far *s2);
char far *strupr(char far *s);

#define strcmpi(s1, s2) stricmp(s1, s2)

#endif
