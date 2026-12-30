/* What the six input modules need from other packages, for keyboard_check.py
 * and mouse_check.py: each routine writes its arguments into a log and does
 * a small fixed thing that the checks do in the same way on the side of the
 * original. The variables are those of clock.asm, file.c, engdata.c and
 * sprite.asm. */
#include <stddef.h>
#include <stdarg.h>
#include <string.h>
#include "../../../src/native/dos/engine/input/keyboard.h"
#include "../../../src/native/dos/engine/input/mouse.h"

uint16_t recording_ticks;
char file_activity;
uint8_t dos_memory[0x110000];
struct { int16_t x, y, left, right, top, bottom; uint16_t moves; } test_driver =
    {.right = 319, .bottom = 199};
int16_t mouse_x_step, mouse_y_step, mouse_x_origin, mouse_y_origin;

enum { SLOT = 0x1000, SLOTS = 8, LOG = 4096 };
uint8_t test_arena[SLOT * SLOTS];
uint8_t test_shape[0x1000];
static uint8_t scratch[0x1000];
uint8_t *sprite_scratch = scratch;
int32_t test_log[LOG];
int test_log_count, test_services, test_allocations;
int32_t test_free_memory;
int test_allocate_fails;
uint8_t test_file[1 << 16];
int test_file_size, test_file_at;
void (*test_host_hook)(void);

static void note(int count, ...)
{
    va_list list;
    va_start(list, count);
    for (int i = 0; i < count && test_log_count < LOG; ++i)
        test_log[test_log_count++] = va_arg(list, int);
    va_end(list);
}

static int place(const void *p)
{
    return p ? (int)((const uint8_t *)p - test_arena) : -1;
}

void host_service(void)
{
    ++test_services;
    if (test_host_hook) test_host_hook();
}

void machine_mouse_position(int x, int y)
{
    test_driver.x = (int16_t)x;
    test_driver.y = (int16_t)y;
    ++test_driver.moves;
}

void machine_mouse_limits(int left, int top, int right, int bottom)
{
    test_driver.left = (int16_t)left;
    test_driver.top = (int16_t)top;
    test_driver.right = (int16_t)right;
    test_driver.bottom = (int16_t)bottom;
}

static void save(void) { note(1, 1); }
static void restore(void *record) { note(2, 2, place(record)); }
static void to_page(int16_t x, int16_t y, int16_t columns, uint16_t rows, void *source)
{
    note(6, 3, x, y, columns, (int)rows, place(source));
}
static uint16_t from_page(int16_t x, int16_t y, int16_t columns, uint16_t rows, void *target)
{
    note(6, 4, x, y, columns, (int)rows, place(target));
    return 0x1357;
}
static uint16_t size_of(int16_t columns, uint16_t rows)
{
    note(3, 5, columns, (int)rows);
    return (uint16_t)(columns * rows * 8);
}
void (*page_window_save)(void) = save;
void (*page_window_restore)(void *) = restore;
void (*rectangle_to_page)(int16_t, int16_t, int16_t, uint16_t, void *) = to_page;
uint16_t (*rectangle_from_page)(int16_t, int16_t, int16_t, uint16_t, void *) = from_page;
uint16_t (*rectangle_size)(int16_t, uint16_t) = size_of;

void raster_draw(int16_t page, uint8_t *sprite, int16_t x, int16_t y, int16_t window,
                 int16_t flags, ...)
{
    note(7, 6, page, place(sprite), x, y, window, flags);
}

void *memory_allocate(uint32_t size, int16_t mode)
{
    note(3, 7, (int)size, mode);
    if (test_allocate_fails) return NULL;
    return test_arena + SLOT * (test_allocations++ % SLOTS);
}
void memory_release(void *buffer) { note(2, 8, place(buffer)); }
int32_t memory_largest_free(void) { note(1, 9); return test_free_memory; }

uint16_t resource_decode4(void *source, void *target, uint16_t limit)
{
    const uint8_t *s = source;
    uint8_t *t = target;
    note(4, 10, (int)(s - test_shape), (int)(t - scratch), limit);
    for (int i = 0; i < limit; ++i) t[i] = (uint8_t)(s[i & 63] ^ i);
    return limit;
}

uint32_t file_read(int16_t handle, void *buffer, uint32_t size)
{
    uint32_t left = (uint32_t)(test_file_size - test_file_at);
    note(3, 11, handle, (int)size);
    if (size > left) size = left;
    memcpy(buffer, test_file + test_file_at, size);
    test_file_at += (int)size;
    return size;
}

int32_t file_write(int16_t handle, const void *buffer, int32_t size)
{
    const uint8_t *b = buffer;
    note(3, 12, handle, size);
    for (int i = 0; i < size; ++i) note(1, b[i]);
    return size;
}

/* The branch RECORDING_OFF of inputrec.c, the only one the modules reach;
 * the original runs in its own bytes. */
void recording_control(int16_t mode, const char *name)
{
    (void)name;
    note(2, 13, mode);
    recording_mode = (char)mode;
    if (recording_file != -1) {
        input_flags_remove(0x0800);
        note(2, 14, recording_file);
    }
    recording_file = -1;
    replay_empty = 1;
    recording_ticks = 0;
    recording_mode = (char)mode;
}

static void escape(void) { note(1, 15); }
void test_escape_set(int on) { input_state.escape_callback = on ? escape : NULL; }
