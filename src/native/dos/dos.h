/* What crosses the borders between the packages of the port's handwritten
 * library, src/native/dos. Each name is declared once: here, or in the header
 * of its module where one exists (farptr.h, farheap.h and xms.h in
 * engine/memory, graphics.h, decode.h, machine.h, dos_rtl.h, ...).
 *
 * The C of the game does not include this file; its own declaration headers,
 * translated by the tool, declare what it calls. tests/native/dos/
 * library_check.py compares the two sides.
 *
 * Do not put this directory in front of Borland's <dos.h> on an include path:
 * the files here include it by its relative path. */
#ifndef DUNE2_PORT_DOS_H
#define DUNE2_PORT_DOS_H

#include <stdint.h>

#include "engine/memory/farptr.h"       /* dos_memory, dos_fp_seg, dos_mk_fp */

/* ---- The machine (machine/machine.c) ---- */

/* Run due work. Called where the program reads what an interrupt handler
 * changed, where it waits and where it asks for input. */
void host_service(void);
/* the end of a pass of the main loop, with the lengths of the two lists */
void dos_pass_time(int16_t units, int16_t structures);
/* work without a wait in it that DOS needed so many cycles for */
void dos_work_time(int32_t cycles);
void dos_charge(int16_t cycles);

uint8_t dos_inportb(uint16_t port);
void dos_outportb(uint16_t port, uint8_t value);
uint32_t dos_timer_counts(void); /* of the interval timer since IRQ 0 */

/* INT 10h, for dos_int86: AH = 0 sets mode AL and clears the screen, AH = 0Fh
 * gives the mode in AL and the columns in AH. Returns AX. */
uint16_t dos_bios_video(uint16_t ax);

/* What the machine calls. A place of the mouse is in pixels of the screen, cut
 * to the limits; buttons are those held, 1 left, 2 right. */
void dos_timer_tick(void);                  /* engine/time/clock.c */
void dos_keyboard_scancode(uint8_t code);   /* engine/input/keyboard.c */
void dos_mouse_event(int16_t x, int16_t y, uint16_t buttons); /* mousedrv.c */

/* ---- Services of DOS and the BIOS (services.c) ---- */

/* Start the heap and give IRQ 0 to the timers of the sound driver; the host
 * calls it once, after machine_init and before the main of the game. */
void dos_library_initialize(void);

/* INT 21h AH=06h with this value in DL: one byte to the output of the
 * program. FFh asks for a key instead and writes nothing. */
void dos_direct_console(uint8_t character);

/* Interrupt 0: prints "Divide error" and ends the program with status 3, as
 * Borland's start-up code. For the divisions of the translated C. */
void dos_divide_error(void);

/* 0000:0000 of dos_memory, for the few places where the game reads and writes
 * a record through a null pointer (adaptation P3). */
void *dos_map_room(void);

/* 256 bytes of zero, for a row in front of a type table (adaptation P9). */
const void *dos_zero_record(void);
int16_t dos_tile_dirty(uint16_t tile);

/* The INT 3Fh handler of engine/memory/ovrint.c. startup.c gives it to
 * dos_setvect; there are no overlays and nothing calls it. */
void overlay_interrupt(void);

/* INT 10h AX=1012h: registers first .. first + count - 1 of the DAC from rgb,
 * three bytes each. */
void bios_dac_block_set(uint16_t first, uint16_t count, const uint8_t *rgb);

/* ---- Called by the translated C in place of inline assembly (replace/) ----
 * The calls are in adaptations.json. */

void map_refresh_mark_neighbors(int16_t index);
void gameinit_dac_load_palette(const uint8_t *rgb);
void mapview_copy_house_colors(const uint8_t *from, uint8_t *to, int16_t shift);
int16_t utility_interpolate_half(int16_t maximum);
int16_t utility_text_char(const char *text, uint16_t index);
void *wsa_far_add(const void *pointer, int32_t amount);
uint32_t wsa_record_field(const void *record, const void *pointer);
void *wsa_record_pointer(const void *record, uint32_t field);

/* ---- Between assembly modules ---- */

/* sprite.asm: segments of the priority page and of the cover page, for
 * wsaframe.asm; and the work area, which mousespr.asm uses too. */
extern uint16_t raster_lookup_a, raster_lookup_b;
extern uint8_t *sprite_scratch;
/* sprite.asm, for mousehid.asm. The optional arguments are int or pointers. */
void raster_draw(int16_t page, uint8_t *sprite, int16_t x, int16_t y,
                 int16_t window, int16_t flags, ...);

/* clock.asm: the slot of the clock in the timers of sounddrv.c, and the count
 * that keyboard.asm records. */
void clock_advance(void);
extern uint16_t recording_ticks;

/* ---- Defined by the translated C of the game ----
 * With the mapped types; src/dune2/include has the originals. */

#pragma pack(push, 1)
struct Window {                         /* gui.h */
    int16_t x, y, width, height, ink, paper, cursor_x, cursor_row;
};
#pragma pack(pop)

/* e_data.h, engdata.c */
extern int16_t page_selected;
extern uint16_t page_segments[32];
extern int16_t graphics_mode;
extern int16_t retrace_status;          /* bit 0: the state awaited */
extern int16_t width_base;
extern int16_t font_line_spacing;
extern uint8_t *font_current;
extern int16_t mouse_x_step, mouse_y_step;      /* grid of the position of */
extern int16_t mouse_x_origin, mouse_y_origin;  /* the mouse; step 0: none */
extern int16_t driver_selected_effects;
extern int16_t driver_selected_music;
extern int16_t driver_selected_sample;
extern char text_buffer[81];

/* e_video.h, resslot.c: the memory of a page, dos_memory + 16 * segment */
void *resource_slot(uint16_t index);
void *resource_slot_even(uint16_t index);

/* e_memory.h, memory.c */
void *memory_allocate(uint32_t size, int16_t mode);
void memory_release(void *buffer);              /* accepts null */
int32_t memory_largest_free(void);

/* e_files.h, file.c */
extern char file_current_drive;         /* 0 is A: */
extern char file_highest_drive;
extern char file_activity;
uint32_t file_preload_size(uint32_t limit);
int16_t file_find(const char *name);
int16_t file_open(const char *name, int16_t mode);
void file_close(int16_t handle);
uint32_t file_read(int16_t handle, void *buffer, uint32_t size);
int32_t file_write(int16_t handle, const void *buffer, int32_t size);
int32_t file_seek(int16_t handle, int32_t position, int16_t origin);
uint32_t file_size(int16_t handle);
uint32_t resource_read_file(const char *name, void *buffer, uint32_t size);
char *resource_load(const char *name, uint16_t mode);

/* e_time.h, timing.c; e_input.h, inputrec.c */
void clock_wait(int16_t n);
void recording_control(int16_t mode, const char *name);

/* g_data.h, g_tiles.h */
extern struct Window screen_windows[21];
extern int16_t tile_neighbors[9];
extern uint8_t tile_dirty[512];
extern uint8_t tile_repaint[512];
extern uint8_t tile_selected[512];
extern uint8_t tile_outlined[512];
extern uint8_t minimap_pending[512];
extern int16_t selection_frame_redraw;

#endif
