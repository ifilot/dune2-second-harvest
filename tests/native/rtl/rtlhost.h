/* Host side of rtltest.h: Borland's names on the dos_ library. */
#ifndef RTLHOST_H
#define RTLHOST_H
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dos_rtl.h"

typedef int16_t I16;
typedef uint16_t U16;
typedef int32_t I32;
typedef uint32_t U32;
#define far
#define O_RDONLY DOS_O_RDONLY
#define O_WRONLY DOS_O_WRONLY
#define O_RDWR DOS_O_RDWR
#define O_CREAT DOS_O_CREAT
#define O_TRUNC DOS_O_TRUNC
#define O_APPEND DOS_O_APPEND
#define O_BINARY DOS_O_BINARY
#define S_IREAD DOS_S_IREAD
#define S_IWRITE DOS_S_IWRITE
#define errno dos_errno
#undef EOF
#define EOF (-1)

#define printf dos_printf
#define sprintf dos_sprintf
#define vsprintf dos_vsprintf
#define sscanf dos_sscanf
#define atoi dos_atoi
#define atol dos_atol
#define strtol dos_strtol
#define rand dos_rand
#define srand dos_srand
#define qsort dos_qsort
#define strlen dos_strlen
#define strcpy dos_strcpy
#define strncpy dos_strncpy
#define strcat dos_strcat
#define strcmp dos_strcmp
#define stricmp dos_stricmp
#define strchr dos_strchr
#define strrchr dos_strrchr
#define strstr dos_strstr
#define strpbrk dos_strpbrk
#define strcspn dos_strcspn
#define strtok dos_strtok
#define strupr dos_strupr
#define memcpy dos_memcpy
#define memmove dos_memmove
#define memset dos_memset
#define memcmp dos_memcmp
#define memicmp dos_memicmp
#define memchr dos_memchr
#undef toupper
#undef tolower
#undef isspace
#undef isalnum
#undef islower
#define toupper dos_toupper
#define tolower dos_tolower
#define isspace dos_isspace
#define isalnum dos_isalnum
#define islower dos_islower
#define fnsplit dos_fnsplit
#define open dos_open
#define close dos_close
#define read dos_read
#define write dos_write
#define lseek dos_lseek
#define filelength dos_filelength
#define chsize dos_chsize
#define unlink dos_unlink
#define getdisk dos_getdisk
#define getcwd dos_getcwd
#endif
