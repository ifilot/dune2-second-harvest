/* What the sound modules take from the rest of the program, for the checks
 * of tests/native/dos: files from a table, a heap that numbers its blocks,
 * and a log of every call, one line each. The machine-side twin is in
 * audiodrv_check.py. */
#include "sound/alfx.h"
#include "sound/audiodrv.h"
#include "sound/drivers.h"
#include "sound/output.h"
#include "sound/sbdig.h"
#include "sound/sounddrv.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

char stub_log[1 << 24];
size_t stub_log_at;
static void say(const char *format, ...)
{
    va_list list;
    va_start(list, format);
    stub_log_at += vsnprintf(stub_log + stub_log_at,
                             sizeof stub_log - stub_log_at, format, list);
    va_end(list);
}
void stub_say(const char *line) { say("%s", line); }

/* Files. */
static struct { char name[16]; const uint8_t *data; uint32_t size; } files[400];
static int file_count;
static struct { int file; uint32_t at; int silent; } handles[8];
void stub_file(const char *name, const uint8_t *data, uint32_t size)
{
    strcpy(files[file_count].name, name);
    files[file_count].data = data;
    files[file_count++].size = size;
}
static int look(const char *name)
{
    for (int i = 0; i < file_count; i++)
        if (!strcasecmp(name, files[i].name)) return i;
    return -1;
}
int16_t file_find(const char *name)
{
    say("find %s\n", name);
    return look(name) >= 0;
}
int16_t file_open(const char *name, int16_t mode)
{
    int h = 1;
    while (handles[h].file) h++;
    handles[h].file = look(name) + 1;
    handles[h].at = 0;
    /* Only the host opens a driver file, to see its size. */
    handles[h].silent = strstr(name, ".DRV") != 0;
    if (!handles[h].silent) say("open %s %d = %d\n", name, mode, h);
    return h;
}
void file_close(int16_t h)
{
    if (!handles[h].silent) say("close %d\n", h);
    handles[h].file = 0;
}
uint32_t file_read(int16_t h, void *buffer, uint32_t size)
{
    int f = handles[h].file - 1;
    uint32_t left = files[f].size - handles[h].at;
    say("read %d %u\n", h, size);
    if (size > left) size = left;
    memcpy(buffer, files[f].data + handles[h].at, size);
    handles[h].at += size;
    return size;
}
int32_t file_seek(int16_t h, int32_t position, int16_t origin)
{
    say("seek %d %d %d\n", h, position, origin);
    return handles[h].at = position;
}
uint32_t file_size(int16_t h) { return files[handles[h].file - 1].size; }
uint32_t resource_read_file(const char *name, void *buffer, uint32_t size)
{
    int f = look(name);
    say("load %s %u\n", name, size);
    if (size > files[f].size) size = files[f].size;
    memcpy(buffer, files[f].data, size);
    return size;
}

/* Memory: a header in front of each block has its number and size. */
struct block { uint32_t number, size, extended, unused; };
static uint32_t block_count;
int32_t stub_free = 500000;
int stub_blocks;
int stub_number(const void *p)
{
    return p ? (int)((const struct block *)p)[-1].number : 0;
}
static void *block_new(uint32_t size, int extended)
{
    struct block *b = calloc(1, sizeof *b + size);
    b->number = ++block_count;
    b->size = size;
    b->extended = extended;
    stub_blocks++;
    return b + 1;
}
void *memory_allocate(uint32_t size, int16_t mode)
{
    void *p = block_new(size, (mode & MEMORY_EXTENDED) != 0);
    say("allocate %u %02x = %u\n", size, mode, block_count);
    return p;
}
void memory_release(void *p)
{
    if (!p) return;
    say("release %d\n", stub_number(p) >= 1000 ? 1000 : stub_number(p));
    stub_blocks--;
    memset(p, 0xdd, ((struct block *)p)[-1].size);
    free((struct block *)p - 1);
}
void *stub_block(uint32_t size, int extended) { return block_new(size, extended); }
int32_t memory_largest_free(void) { return stub_free; }
void memory_copy(const void *source, void *destination, uint32_t size)
{
    say("copy %u\n", size);
    memmove(destination, source, size);
}
int16_t pool_contains(const void *p)
{
    return p && ((const struct block *)p)[-1].extended != 0;
}
uint32_t pool_block_size(const void *p) { return ((const struct block *)p)[-1].size; }
char *resource_load(const char *name, uint16_t mode)
{
    int f = look(name);
    void *p = block_new(files[f].size, (mode & MEMORY_EXTENDED) != 0);
    /* a driver file has no number, as in audiodrv_machine.py */
    size_t length = strlen(name);
    if (length >= 4 && (!strcasecmp(name + length - 4, ".DRV") ||
                        !strcasecmp(name + length - 4, ".ADV")))
        ((struct block *)p)[-1].number = 1000 + --block_count;
    else say("resource %s %02x = %u\n", name, mode, block_count);
    memcpy(p, files[f].data, files[f].size);
    return p;
}
void console_print_at(const char *text, int16_t a, int16_t b, int16_t c)
{
    say("print %.10s %d %d %d\n", text, a, b, c);
}

/* Data of the other modules. */
char text_buffer[81];
int16_t effects_enabled = 1, music_enabled = 1;
int16_t driver_selected_effects, driver_selected_music, driver_selected_sample;
uint32_t clock_ticks;
void clock_advance(void) { clock_ticks++; }

/* Time. A test turns the waiting on: host_service is then one interrupt. */
int stub_waiting;
void host_service(void)
{
    if (stub_waiting) timer_interrupt();
}
void clock_wait(int16_t n)
{
    say("wait %d\n", n);
    while (n--) {
        uint32_t target = clock_ticks + 1;
        while (target >= clock_ticks) timer_interrupt();
    }
}
int stub_bios_ticks;
static void bios(void) { stub_bios_ticks++; }
void stub_bios(void) { timer_old_irq0 = bios; }

/* Ports. */
uint32_t stub_ports[1 << 20];
int stub_port_count;
void dos_outportb(uint16_t port, uint8_t value)
{
    if (stub_port_count < 1 << 20)
        stub_ports[stub_port_count++] = (uint32_t)port << 8 | value;
}

/* A test calls between two interrupts, where the clock has not moved. */
uint32_t dos_timer_counts(void) { return 0; }

/* A fake engine driver for one name, else the real table. */
const char *stub_engine_name = "";
const struct driver_command *stub_engine;
const struct driver_command *driver_engine_find(const char *name)
{
    if (!strcasecmp(name, stub_engine_name)) return stub_engine;
    return strcasecmp(name, "SBDIG.ADV") == 0 ? sbdig_commands : 0;
}
bool callable_find(const char *name) { return strcasecmp(name, "ALFX.DRV") == 0; }

/* The output: what reaches it, with its time. */
#ifndef REAL_OUTPUT
struct stub_event { uint64_t when; uint32_t kind, a, b, crc; };
struct stub_event stub_events[1 << 20];
int stub_event_count;
static void event(uint64_t when, uint32_t kind, uint32_t a, uint32_t b, uint32_t crc)
{
    if (stub_event_count < 1 << 20)
        stub_events[stub_event_count++] = (struct stub_event){when, kind, a, b, crc};
}
void output_opl(uint8_t reg, uint8_t value) { event(timer_clock, 0, reg, value, 0); }
void output_sample(uint64_t when, const uint8_t *pcm, uint32_t count, unsigned period)
{
    uint32_t crc = 2166136261u;
    for (uint32_t i = 0; i < count; i++) crc = (crc ^ pcm[i]) * 16777619u;
    event(when, 1, count, period, crc);
}
void output_sample_stop(void) { event(timer_clock, 2, 0, 0, 0); }
void output_mark(void) {}
void output_sequence(const char *name, int number, int volume)
{
    (void)name, (void)number, (void)volume;
}
#endif
