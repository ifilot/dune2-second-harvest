/* Exit paths, random numbers, time, qsort, and the DOS and BIOS services the
 * C files ask for. */
#include "dos_rtl.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static void to_stdout(const char *text, uint32_t count)
{
    fwrite(text, 1, count, stdout);
    fflush(stdout);
}

static void to_stderr(const char *message)
{
    fprintf(stderr, "dos: %s\n", message);
}

void (*dos_rtl_stdout)(const char *, uint32_t) = to_stdout;
void (*dos_rtl_log)(const char *) = to_stderr;

void dos_rtl_logf(const char *format, ...)
{
    char message[200];
    va_list arguments;
    va_start(arguments, format);
    vsnprintf(message, sizeof message, format, arguments);
    va_end(arguments);
    if (dos_rtl_log) dos_rtl_log(message);
}

/* ---- exit */
void (*dos_rtl_exit_hook)(int);
static void (*exit_functions[32])(void);
static int exit_count;

int16_t dos_atexit(void (*function)(void))
{
    if (exit_count == 32) return 1;
    exit_functions[exit_count++] = function;
    return 0;
}

void dos__exit(int16_t status)
{
    if (dos_rtl_exit_hook) dos_rtl_exit_hook(status & 0xff);
    exit(status & 0xff);
}

void dos_exit(int16_t status)
{
    while (exit_count) exit_functions[--exit_count]();
    dos__exit(status);
}

void dos_abort(void)
{
    static const char text[] = "Abnormal program termination\r\n";
    if (dos_rtl_stdout) dos_rtl_stdout(text, sizeof text - 1);
    dos__exit(3);
}

/* ---- random numbers and time */
static uint32_t seed = 1;

void dos_srand(uint16_t value)
{
    seed = value;
}

/* What the next dos_rand starts from, for tests. */
uint32_t dos_rand_state(void) { return seed; }
#ifdef MACHINE_MANUAL
void dos_rand_set(uint32_t state);
void dos_rand_set(uint32_t state) { seed = state; }
#endif

int16_t dos_rand(void)
{
#ifdef RTL_FAULT_RAND
    seed = seed * 0x015A4E35u + 3;
#else
    seed = seed * 0x015A4E35u + 1;
#endif
    return (int16_t)((seed >> 16) & 0x7fff);
}

int32_t (*dos_rtl_time_hook)(void);

int32_t dos_time(int32_t *to)
{
    int32_t now = dos_rtl_time_hook ? dos_rtl_time_hook() : (int32_t)time(0);
    if (to) *to = now;
    return now;
}

/* ---- qsort: Borland's, translated from CL.LIB (QSORT) as linked into
 * DUNE2.EXE, so that equal elements end up in the same order. */
static uint32_t size;
static dos_compare order;

static void swap(char *a, char *b)
{
    uint32_t i;
    for (i = 0; i < size; i++) {
        char t = a[i];
        a[i] = b[i];
        b[i] = t;
    }
}

static void sort(uint32_t count, char *base)
{
    for (;;) {
        char *high, *middle, *i, *equal, *front, *back;
        uint32_t left, right;

        if (count <= 2) {
            if (count == 2 && order(base, base + size) > 0)
                swap(base, base + size);
            return;
        }
        high = base + (count - 1) * size;
        middle = base + (count >> 1) * size;
        if (order(middle, high) > 0) swap(middle, high);
        if (order(middle, base) > 0)
            swap(middle, base);
        else if (order(base, high) > 0)
            swap(base, high);
        if (count == 3) {
            swap(base, middle);
            return;
        }
#ifdef RTL_FAULT_QSORT
        swap(base, high);
#endif
        /* The pivot stays at base; those equal to it are gathered behind
         * it, up to `equal`. */
        equal = base + size;
        i = base + size;
        do {
            int result;
            while ((result = order(i, base)) <= 0) {
                if (result == 0) {
                    swap(i, equal);
                    equal += size;
                }
                if (i >= high) goto done;
                i += size;
            }
            while (i < high) {
                result = order(base, high);
                if (result >= 0) {
                    swap(high, i);
                    if (result != 0) {
                        i += size;
                        high -= size;
                    }
                    break;
                }
                high -= size;
            }
        } while (i < high);
    done:
        if (order(i, base) <= 0) i += size;
        back = i - size;
        for (front = base; front < equal && back >= equal;
             front += size, back -= size)
            swap(front, back);
        left = (uint32_t)(i - equal) / size;
        right = (uint32_t)(base + count * size - i) / size;
        if (right >= left) {
            sort(left, base);
            base = i;
            count = right;
        } else {
            sort(right, i);
            count = left;
        }
    }
}

void dos_qsort(void *base, uint16_t count, uint16_t width, dos_compare compare)
{
    if (!width) return;
    size = width;
    order = compare;
    sort(count, base);
}

/* ---- environment: nothing is taken over from the host */
static struct {
    char name[16], value[64];
} environment[8];

void dos_rtl_setenv(const char *name, const char *value)
{
    int i;
    for (i = 0; i < 8; i++)
        if (!environment[i].name[0] || !strcmp(environment[i].name, name)) {
            snprintf(environment[i].name, sizeof environment[i].name, "%s",
                     name);
            snprintf(environment[i].value, sizeof environment[i].value, "%s",
                     value);
            return;
        }
}

char *dos_getenv(const char *name)
{
    int i;
    for (i = 0; i < 8; i++)
        if (environment[i].name[0] && !strcmp(environment[i].name, name))
            return environment[i].value;
    return 0;
}

/* ---- BIOS */
uint8_t dos_rtl_video_mode = 3;
void (*dos_rtl_video_mode_hook)(uint8_t);

int16_t dos_int86(int16_t number, union dos_REGS *in, union dos_REGS *out)
{
    union dos_REGS r = *in;
    if (number == 0x10 && r.h.ah == 0x0f) {
        r.h.al = dos_rtl_video_mode;
        r.h.ah = 80;            /* columns */
        r.h.bh = 0;             /* page */
        if (dos_rtl_video_mode == 0x13) r.h.ah = 40;
    } else if (number == 0x10 && r.h.ah == 0x00) {
        dos_rtl_video_mode = r.h.al & 0x7f;
        if (dos_rtl_video_mode_hook) dos_rtl_video_mode_hook(r.h.al);
    } else
        dos_rtl_logf("int86 %02xh AX=%04x is not implemented", number & 0xff,
                     r.x.ax);
    r.x.cflag = 0;
    *out = r;
    return (int16_t)r.x.ax;
}

/* ---- interrupt vectors and critical errors */
static dos_vector vectors[256];
static unsigned char handlers[256][256];

dos_vector dos_getvect(int16_t number)
{
    int n = number & 0xff;
    return vectors[n] ? vectors[n] : (dos_vector)(uintptr_t)handlers[n];
}

void dos_setvect(int16_t number, dos_vector handler)
{
    vectors[number & 0xff] = handler;
}

/* The host has no critical errors: the handler is never called. */
static dos_critical_handler critical;

void dos_harderr(dos_critical_handler handler)
{
    critical = handler;
}

void dos_hardretn(int16_t code)
{
    (void)code;
}

/* ---- the overlay manager and the program's memory block */
int16_t _OvrDosHandle = 1;  /* startup.c wants it not 0 */

int16_t dos__OvrInitEms(uint16_t handle, uint16_t first, uint16_t pages)
{
    (void)handle, (void)first, (void)pages;
    return 0;
}

int16_t dos__OvrInitExt(uint32_t start, uint32_t length)
{
    (void)start, (void)length;
    return 0;
}

uint16_t dos__psp = 0x0100;
/* main.c counts this << 4 as the size of the program. The far heap sets it
 * (farheap.c: 3D63h). The figure here, for a program without that heap, is
 * negative as main.c reads it (peek gives an int), as it was in DOS for a
 * block of 512 KB or more. */
uint16_t dos_rtl_program_paragraphs = 0x9600;

int16_t dos_peek(uint16_t segment, uint16_t offset)
{
    if (segment == (uint16_t)(dos__psp - 1) && offset == 3)
        return (int16_t)dos_rtl_program_paragraphs;
    dos_rtl_logf("peek %04x:%04x is not implemented", segment, offset);
    return 0;
}
