/* The Borland C++ 3.1 library and the DOS file services, on the host.
 *
 * A library function `name` of the program is dos_name here, with Borland's
 * prototype in host types: int -> int16_t, unsigned and size_t -> uint16_t,
 * long -> int32_t, far pointers -> host pointers.  A library variable `name`
 * is dos_name too.  The semantics are Borland's (tests/native/rtl compares
 * them with Borland's own library run under DOSBox).
 */
#ifndef DOS_RTL_H
#define DOS_RTL_H

#include <stdarg.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- formatted text (rtl_format.c, rtl_scan.c) */
/* Arguments are the host's promoted values: a 16-bit conversion takes an int
 * and keeps the low 16 bits, an l conversion takes an int32_t. */
int16_t dos_sprintf(char *to, const char *format, ...);
int16_t dos_vsprintf(char *to, const char *format, va_list arguments);
int16_t dos_printf(const char *format, ...);
int16_t dos_sscanf(const char *text, const char *format, ...);

/* ---- numbers, strings, memory, character classes (rtl_string.c) */
int32_t dos_atol(const char *text);
int16_t dos_atoi(const char *text);
int32_t dos_strtol(const char *text, char **end, int16_t base);
uint16_t dos_strlen(const char *s);
char *dos_strcpy(char *to, const char *from);
char *dos_strncpy(char *to, const char *from, uint16_t count);
char *dos_strcat(char *to, const char *from);
int16_t dos_strcmp(const char *a, const char *b);
int16_t dos_stricmp(const char *a, const char *b);
char *dos_strchr(const char *s, int16_t c);
char *dos_strrchr(const char *s, int16_t c);
char *dos_strstr(const char *s, const char *find);
char *dos_strpbrk(const char *s, const char *set);
uint16_t dos_strcspn(const char *s, const char *set);
char *dos_strtok(char *s, const char *delimiters);
char *dos_strupr(char *s);
void *dos_memcpy(void *to, const void *from, uint16_t count);
void *dos_memmove(void *to, const void *from, uint16_t count);
void *dos_memset(void *to, int16_t value, uint16_t count);
int16_t dos_memcmp(const void *a, const void *b, uint16_t count);
int16_t dos_memicmp(const void *a, const void *b, uint16_t count);
void *dos_memchr(const void *s, int16_t c, uint16_t count);

/* Borland's _ctype table, indexed by c + 1.  The macros of ctype.h read it
 * with a signed char, so the 128 bytes in front of it in DUNE2.EXE's data
 * belong to it (dos__ctype[-127] and up). */
extern const uint8_t dos__ctype_storage[128 + 257];
#define dos__ctype (dos__ctype_storage + 128)
#define DOS_IS_SP 0x01
#define DOS_IS_DIG 0x02
#define DOS_IS_UPP 0x04
#define DOS_IS_LOW 0x08
int16_t dos_toupper(int16_t c);
int16_t dos_tolower(int16_t c);
/* c is what the macro got: -128..255 */
int16_t dos_isspace(int16_t c);
int16_t dos_isalnum(int16_t c);
int16_t dos_islower(int16_t c);

/* ---- files, directories, drives (rtl_file.c) */
#define DOS_O_RDONLY 0x0001
#define DOS_O_WRONLY 0x0002
#define DOS_O_RDWR 0x0004
#define DOS_O_CREAT 0x0100
#define DOS_O_TRUNC 0x0200
#define DOS_O_EXCL 0x0400
#define DOS_O_APPEND 0x0800
#define DOS_O_TEXT 0x4000
#define DOS_O_BINARY 0x8000
#define DOS_S_IWRITE 0x0080
#define DOS_S_IREAD 0x0100
#define DOS_ENOENT 2
#define DOS_EMFILE 4
#define DOS_EACCES 5
#define DOS_EBADF 6
#define DOS_EINVACC 12
#define DOS_EINVDRV 15
#define DOS_ERANGE 34
#define DOS_EEXIST 35

extern int16_t dos_errno;

int16_t dos_open(const char *name, int16_t flags, ...);    /* [, permissions] */
int16_t dos_close(int16_t handle);
/* count 0 and 65535 return 0 without touching the file; an error is -1.
 * The result is Borland's int, as the translated callers take it: a count
 * of 8000h or more comes back negative, as it did in DOS. */
int16_t dos_read(int16_t handle, void *buffer, uint16_t count);
int16_t dos_write(int16_t handle, const void *buffer, uint16_t count);
int32_t dos_lseek(int16_t handle, int32_t position, int16_t origin);
int32_t dos_filelength(int16_t handle);
int16_t dos_chsize(int16_t handle, int32_t size);
int16_t dos_unlink(const char *name);
int16_t dos_getdisk(void);                      /* 2, drive C: */
int16_t dos_setdisk(int16_t drive);
char *dos_getcwd(char *buffer, int16_t size);   /* "C:\"; buffer not NULL */
int16_t dos_fnsplit(const char *path, char *drive, char *dir, char *name,
                    char *extension);
struct dos_dfree {
    uint16_t df_avail, df_total, df_bsec, df_sclus;
};
void dos_getdfree(uint8_t drive, struct dos_dfree *table);
/* INT 21h AX=440Eh: the letter in use of a drive with several (1 is A:), 0
 * for a drive with one letter, -1 if there is no such drive.  drive is 1 for
 * A:. */
int16_t dos_drive_map(uint8_t drive);
#define DOS_CURRENT_DRIVE 2     /* C: */
#define DOS_DRIVE_COUNT 3       /* A: .. C:, the answer of setdisk */

/* Where files are.  Reading looks in `saved` first, then in `data`; creating,
 * writing and deleting happen in `saved` only (a data file opened for writing
 * is copied there first).  Both default to "."; saved NULL means data.
 * DOS names are matched without regard to case. */
void dos_rtl_set_directories(const char *data, const char *saved);
/* Files of the game that are in memory, in place of the data folder: `data`
 * of dos_rtl_set_directories is not looked at then.  The bytes stay the
 * caller's and are only read. */
struct dos_data_file {
    const char *name;
    const uint8_t *data;
    uint32_t size;
};
void dos_rtl_set_files(const struct dos_data_file *files, int count);
/* The host path of a DOS name for reading; 0 if there is no such file. */
int16_t dos_rtl_find_file(const char *name, char *path, uint32_t size);
void dos_rtl_close_all(void);

/* ---- heap */
/* All of it is in engine/memory/farheap.c: the blocks lie in dos_memory,
 * where memory.c's segment arithmetic works. In the large model malloc and
 * free are the same heap. */
void *dos_malloc(uint16_t size);
void dos_free(void *block);
void *dos_farmalloc(uint32_t size); /* offset 4 of a paragraph, or null */
void dos_farfree(void *block);      /* only the segment of block counts */
void *dos_farrealloc(void *block, uint32_t size);
uint32_t dos_farcoreleft(void);     /* above the last block */
#define DOS_HEAPCORRUPT (-1)
#define DOS_HEAPEMPTY 1
#define DOS_HEAPOK 2
#define DOS_HEAPEND 5
struct dos_farheapinfo {
    void *ptr;                  /* null to start a walk */
    uint32_t size;              /* of the block with its 4 header bytes */
    int16_t in_use;
};
int16_t dos_farheapwalk(struct dos_farheapinfo *info);
int16_t dos_heapcheck(void);

/* ---- the rest (rtl_misc.c) */
void dos_exit(int16_t status);
void dos__exit(int16_t status);
int16_t dos_atexit(void (*function)(void));
void dos_abort(void);
/* Called instead of the host's exit after the atexit functions; it may
 * longjmp.  If it returns, the program ends. */
extern void (*dos_rtl_exit_hook)(int status);

int16_t dos_rand(void);
uint32_t dos_rand_state(void);
void dos_srand(uint16_t seed);
int32_t dos_time(int32_t *to);
extern int32_t (*dos_rtl_time_hook)(void);

typedef int16_t (*dos_compare)(const void *, const void *);
void dos_qsort(void *base, uint16_t count, uint16_t width, dos_compare compare);

char *dos_getenv(const char *name);
void dos_rtl_setenv(const char *name, const char *value);

/* stdout of the program; default: the host's stdout, bytes unchanged. */
extern void (*dos_rtl_stdout)(const char *text, uint32_t count);
/* Services nothing implements; default: stderr. */
extern void (*dos_rtl_log)(const char *message);
void dos_rtl_logf(const char *format, ...);

union dos_REGS {
    struct {
        uint16_t ax, bx, cx, dx, si, di, cflag, flags;
    } x;
    struct {
        uint8_t al, ah, bl, bh, cl, ch, dl, dh;
    } h;
};
/* int 10h AH=00h and AH=0Fh; everything else is logged. */
int16_t dos_int86(int16_t number, union dos_REGS *in, union dos_REGS *out);
/* The video mode of the BIOS, and what the machine layer does on a change. */
extern uint8_t dos_rtl_video_mode;                      /* 3 at the start */
extern void (*dos_rtl_video_mode_hook)(uint8_t mode);

typedef void (*dos_vector)(void);
/* A vector nobody set points to 256 writable bytes of its own, as the start
 * of a handler (startup.c patches the INT 3Fh handler). */
dos_vector dos_getvect(int16_t number);
void dos_setvect(int16_t number, dos_vector handler);
typedef int16_t (*dos_critical_handler)(int16_t, int16_t, int16_t, int16_t);
void dos_harderr(dos_critical_handler handler);
void dos_hardretn(int16_t code);

extern int16_t _OvrDosHandle;    /* without dos_: dune2.h declares it, no header
                                 * of Borland */
int16_t dos__OvrInitEms(uint16_t handle, uint16_t first, uint16_t pages);
int16_t dos__OvrInitExt(uint32_t start, uint32_t length);

/* _psp and peek: the program reads only the size of its own memory block, the
 * word at (_psp - 1):3 (main.c).  The result is Borland's int, and main.c
 * widens it with its sign: a block of 8000h paragraphs or more counts as
 * negative there, as in DOS.  The far heap sets the figure (farheap.c). */
extern uint16_t dos__psp;
extern uint16_t dos_rtl_program_paragraphs;
int16_t dos_peek(uint16_t segment, uint16_t offset);

/* From the next question on none about the manual is asked (choices.c, H1). */
void dos_leave_out_questions(void);

/* The two changes of the program that 1.0.7+ makes (choices.c, H2 and H3):
 * off until asked for; only the program of v1.07 asks. */
void dos_repeat_reinforcements(void);
void dos_stop_decay_on_slabs(void);

#ifdef __cplusplus
}
#endif
#endif
