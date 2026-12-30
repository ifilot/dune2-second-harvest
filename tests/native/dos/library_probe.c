/* A program around the whole library dune2_port, for library_check.py: the
 * stand-ins for everything the library needs from elsewhere, and calls that
 * go from one package into another.
 *
 * The stand-ins are the list of what is open: the check compares them with
 * what the linker misses when they are left out (LIBRARY_BARE). */
#include <stdio.h>
#include <string.h>

#include "../../../src/native/dos/dos.h"
#include "../../../src/native/dos/engine/input/keyboard.h"
#include "../../../src/native/dos/engine/input/mouse.h"
#include "../../../src/native/dos/engine/memory/farheap.h"
#include "../../../src/native/dos/engine/memory/memxfer.h"
#include "../../../src/native/dos/engine/text/dosprint.h"
#include "../../../src/native/dos/engine/video/graphics.h"
#include "../../../src/native/dos/machine/machine.h"
#include "../../../src/native/dos/scenes/wsaframe.h"
#include "../../../src/native/dos/sound/audiodrv.h"

void stipple(int16_t x, int16_t y, int16_t width, int16_t height,
             uint16_t color);
extern uint32_t clock_ticks;

#ifndef LIBRARY_BARE
/* The translated C of the game. */

int16_t page_selected;
uint16_t page_segments[32];
int16_t graphics_mode = 3;
int16_t retrace_status = 1;
int16_t width_base;
int16_t font_line_spacing;
uint8_t *font_current;
char file_current_drive, file_highest_drive;
struct Window screen_windows[21] = {{0, 0, 40, 200, 0, 0, 0, 0}};
int16_t tile_neighbors[9];
uint8_t tile_dirty[512], tile_repaint[512], tile_selected[512];
uint8_t minimap_pending[512], tile_outlined[512];
int16_t selection_frame_redraw;

void *resource_slot(uint16_t index)
{
    return dos_mk_fp(page_segments[index & 31], 0);
}

void *resource_slot_even(uint16_t index)
{
    return dos_mk_fp(page_segments[index & 30], 0);
}

void *memory_allocate(uint32_t size, int16_t mode)
{
    (void)mode;
    return dos_farmalloc(size);
}

void memory_release(void *buffer) { dos_farfree(buffer); }
int32_t memory_largest_free(void) { return (int32_t)dos_farcoreleft(); }

char file_activity;
uint32_t file_preload_size(uint32_t limit) { return limit; }
int16_t file_find(const char *name) { return (void)name, 0; }
int16_t file_open(const char *name, int16_t mode)
{
    return (void)name, (void)mode, -1;
}
void file_close(int16_t handle) { (void)handle; }
uint32_t file_read(int16_t handle, void *buffer, uint32_t size)
{
    return (void)handle, (void)buffer, (void)size, 0;
}
int32_t file_write(int16_t handle, const void *buffer, int32_t size)
{
    return (void)handle, (void)buffer, (void)size, 0;
}
int32_t file_seek(int16_t handle, int32_t position, int16_t origin)
{
    return (void)handle, (void)position, (void)origin, 0;
}
uint32_t file_size(int16_t handle) { return (void)handle, 0; }
uint32_t resource_read_file(const char *name, void *buffer, uint32_t size)
{
    return (void)name, (void)buffer, (void)size, 0;
}
char *resource_load(const char *name, uint16_t mode)
{
    return (void)name, (void)mode, NULL;
}

int16_t mouse_x_step, mouse_y_step, mouse_x_origin, mouse_y_origin;
int16_t driver_selected_effects, driver_selected_music, driver_selected_sample;
char text_buffer[81];
void clock_wait(int16_t n) { (void)n; }
void recording_control(int16_t mode, const char *name)
{
    (void)mode, (void)name;
}

/* Of loadgame.c and savegame.c; their records are declared there. */
struct {
    void *text, *data;
} unit_script, build_script, team_script;
#define NO_RECORD(name) void *name(void) { return 0; }
NO_RECORD(unit_first)
NO_RECORD(unit_next)
NO_RECORD(unit_get)
NO_RECORD(structure_first)
NO_RECORD(structure_next)
NO_RECORD(structure_by_index)
NO_RECORD(team_first)
NO_RECORD(team_next)
NO_RECORD(team_get)
int16_t structure_can_upgrade(void) { return 0; }
void unit_recount(void) {}
void structure_recount(void) {}
void team_recount(void) {}
#endif

/* ---- The calls ---- */

static int tests, failures;
static char printed[64];

static void expect(int good, const char *what)
{
    tests++;
    if (!good) {
        failures++;
        printf("library_probe: %s\n", what);
    }
}

static void set_mode(uint8_t mode)
{
    dos_bios_video(mode);
}

static void keep(const char *text, uint32_t count)
{
    size_t length = strlen(printed);

    if (length + count < sizeof printed) memcpy(printed + length, text, count);
}

int main(void)
{
    MachineConfig config = machine_defaults();
    static MachineFrame frame;
    union dos_REGS registers = {0};
    static uint8_t palette[768];
    uint8_t *page, *picture;
    uint32_t free_before, ticks;
    int i, timer;

    config.virtual_clock = true;
    machine_init(&config);
    dos_library_initialize();
    dos_rtl_video_mode_hook = set_mode;     /* as host/main.c */

    /* C library -> machine: the video mode. */
    registers.x.ax = 0x0013;
    dos_int86(0x10, &registers, &registers);
    registers.x.ax = 0x0f00;
    dos_int86(0x10, &registers, &registers);
    expect(registers.x.ax == 0x2813, "the mode dos_int86 gives is not 13h, 40");
    expect(dos_bios_video(0x0f00) == 0x2813, "the machine has another mode");
    expect(dos_bios_data[0x49] == 0x13, "BIOS variable 49h");

    /* Heap: the memory map, main's peek, and pages for the drawing. */
    /* 16960 paragraphs: with the three blocks of Borland's start-up, as DOS has
     * at main. */
    expect(dos_peek((uint16_t)(dos__psp - 1), 3) == 16960,
           "the size of the program's block");
    free_before = dos_farcoreleft();
    expect(free_before > 300000 && free_before < 0x60000, "free memory");
    page = dos_farmalloc(0x10010);
    picture = dos_farmalloc(1000);
    expect(page && dos_fp_off(page) == 4, "farmalloc: offset 4");
    if (!page || !picture) return 1;
    expect(dos_farcoreleft() < free_before - 66000, "free memory afterwards");
    page_segments[0] = page_segments[1] = 0xa000;
    page_segments[2] = page_segments[3] = (uint16_t)(dos_fp_seg(page) + 1);

    /* Graphics -> page table -> dos_memory -> the frame of the machine. */
    page_selected = 2;
    rectangle_fill(10, 20, 29, 39, 7);
    stipple(10, 20, 2, 1, 9);
    page = resource_slot(2);
    expect(page[320 * 20 + 10] == 9 && page[320 * 20 + 11] == 7, "stipple");
    rectangle_copy(10, 20, 100, 50, 20, 20, 2, 0);
    machine_frame(&frame);
    expect(frame.pixels[320 * 50 + 100] == 9
           && frame.pixels[320 * 69 + 119] == 7
           && frame.pixels[320 * 70 + 119] == 0, "rectangle_copy to page 0");
    expect(page_row_offsets[199] == 63680 && page_row_offsets[200] == 64000
           && page_row_offsets[319] == 0 && page_row_offsets[0x7fff] == 0,
           "page_row_offsets");

    /* An animation frame, by the two words of the original call. */
    memset(picture, 0x33, 1000);
    page_selected = 0;
    wsa_frame_placement(4, 5, 30, 20, 0, 0, dos_fp_off(picture),
                        dos_fp_seg(picture), 0);
    expect(dos_video_memory[320 * 5 + 4] == 0x33
           && dos_video_memory[320 * 24 + 33] == 0x33
           && dos_video_memory[320 * 25 + 33] == 0, "wsa_frame_placement");
    memory_copy(picture, dos_mk_fp(0xa000, 640), 3);
    expect(dos_video_memory[642] == 0x33, "memory_copy");

    /* gameinit.c's helper -> ports -> DAC. */
    for (i = 0; i < 768; i++) palette[i] = (uint8_t)(i % 64);
    gameinit_dac_load_palette(palette);
    machine_frame(&frame);
    expect(!memcmp(frame.dac, palette, 768), "the DAC");

    /* dos_print -> INT 21h function 06h -> the output of the program. */
    dos_rtl_stdout = keep;
    dos_print("Dune\r\n\xff.");
    expect(!strcmp(printed, "Dune\r\n."), "dos_print");

    /* Machine -> timers of the sound driver -> clock, as driver_initialize
     * sets it up; the rate goes through the ports 43h and 40h. */
    ticks = clock_ticks;
    machine_advance(100000000u);
    expect(clock_ticks == ticks, "the clock runs without its timer");
    timer_initialize();
    timer = timer_register((void *)clock_advance);
    timer_set_frequency((int16_t)timer, 60);
    timer_start((int16_t)timer);
    ticks = clock_ticks;
    machine_advance(1000000000u);
    expect(clock_ticks - ticks >= 59 && clock_ticks - ticks <= 61,
           "clock_ticks in a second");

    /* Machine -> keyboard and mouse -> what the program asks for. */
    input_initialize();
    expect(!input_key_poll(), "a key without one");
    machine_key(0x1e);
    machine_advance(1000000u);
    expect(input_key_poll() != 0, "the key A");
    input_queue_reset();
    expect(mouse_initialize() != 0 && mouse_present, "mouse_initialize");
    mouse_disabled = 0;     /* the program does it after the graphics start */
    machine_mouse(77, 88, 0);
    machine_advance(1000000u);
    expect(mouse_x == 77 && mouse_y == 88, "the place of the mouse");
    mouse_shutdown();
    input_shutdown();
    timer_release_all();

    dos_farfree(picture);
    dos_farfree((uint8_t *)dos_mk_fp((uint16_t)(page_segments[2] - 1), 4));
    expect(dos_farcoreleft() == free_before, "free memory at the end");
    expect(dos_heapcheck() == DOS_HEAPOK, "heapcheck at the end");
    printf("library_probe: %d calls, %d failed\n", tests, failures);
    return failures != 0;
}
