/* <stdio.h>: only the formatted output and input into memory, printf,
 * and the two names for deleting a file. */
#ifndef DOS_LOWER_STDIO_H
#define DOS_LOWER_STDIO_H
#include "_lower.h"
#include "stdarg.h"

int printf(const char far *format, ...);
int sprintf(char far *buffer, const char far *format, ...);
int sscanf(const char far *buffer, const char far *format, ...);
int vsprintf(char far *buffer, const char far *format, va_list arglist);
int remove(const char far *path);
int unlink(const char far *path);

#endif
