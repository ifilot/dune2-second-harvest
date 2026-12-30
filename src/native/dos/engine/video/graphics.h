/* The graphics library of the port: replaces src/dune2/engine/video/
 * graphics.asm. The program calls it through the pointers below, which
 * have the names and argument lists of e_video.h.
 */
#ifndef DUNE2_PORT_GRAPHICS_H
#define DUNE2_PORT_GRAPHICS_H

#include <stdint.h>

/* The screen pages are named as in DOS. page_segments (engdata.c, DS:637D)
 * holds 32 segments of the DOS address space, which the host keeps in one
 * array, dos_memory (engine/memory/farptr.h): the page with segment S is the
 * memory from dos_memory + 16 * S on. gui.h names the indices: an even entry
 * is a page to draw on, the odd one behind it the resource slot of the same
 * pair, and in the display kind of the game both have the same segment.
 *
 *   A000h      the picture on the screen: dos_memory + A0000h, 320 by 200
 *              bytes, which the machine layer shows
 *   the others set by graphics_initialize from memory_allocate
 *
 * An offset in a page is a 16 bit number, and some calls reach behind the
 * 64000 bytes of a picture, into what follows it in the memory, as in DOS.
 *
 * The library reads from other modules: page_segments, page_selected and
 * font_current (engdata.c), dos_memory; it calls host_service, dos_inportb and
 * dos_outportb in screen_shake only.
 */

/* The entries that the program uses. Pixels, unless "column" is said: a
 * column is 8 pixels. graphics.c describes each routine. */
extern void (*rectangle_copy)(int16_t source_x, int16_t source_y,
    int16_t target_x, int16_t target_y, int16_t width, int16_t height,
    int16_t source_page, int16_t target_page);
extern void (*rectangle_to_page)(int16_t x, int16_t y, int16_t columns,
    uint16_t rows, void *source);
extern void (*page_copy)(int16_t source_slot, int16_t target_page,
    void *unused);
extern uint8_t *(*remap_generate)(uint8_t *palette, uint8_t *output,
    int16_t color, int16_t factor);
extern void (*rectangle_copy_columns)(int16_t source_x, int16_t source_y,
    int16_t target_x, int16_t target_y, int16_t columns, int16_t rows,
    int16_t source_page, int16_t target_page);
extern void (*page_clear_selected)(void);
extern void (*glyph_draw)(int16_t character, int16_t x, int16_t y);
extern void (*glyph_font_set)(void);
extern void (*line_draw)(int16_t x1, int16_t y1, int16_t x2, int16_t y2,
    int16_t color);
extern void (*tile_draw)(int16_t number, int16_t column, int16_t y,
    int16_t house);
extern void (*rectangle_xor)(int16_t x1, int16_t y1, int16_t x2, int16_t y2,
    int16_t color);
extern void (*rectangle_fill)(int16_t x1, int16_t y1, int16_t x2, int16_t y2,
    int16_t color);
extern int16_t (*pixel_read)(int16_t x, int16_t y);
extern void (*tile_source_set)(int16_t page, void *palettes, void *numbers,
    uint16_t count);
extern void (*pixel_write)(int16_t x, int16_t y, int16_t color);
extern void (*page_window_save)(void);
extern void (*page_window_restore)(void *unused);
extern uint16_t (*rectangle_from_page)(int16_t x, int16_t y, int16_t columns,
    uint16_t rows, void *target);
extern void (*line_clip_bounds_set)(int16_t x1, int16_t y1, int16_t x2,
    int16_t y2);
extern void (*glyph_colors_range_set)(const uint8_t *source, uint16_t first,
    uint16_t last);
extern void (*tile_size_set)(int16_t columns, int16_t rows, uint32_t third);
extern void (*screen_shake)(int16_t count);
extern uint16_t (*rectangle_size)(int16_t columns, uint16_t rows);

/* The offset of each row in a page: 200 rows and the end of the page, then 0
 * for every other row number up to 7FFFh. */
extern uint16_t *page_row_offsets;

/* The module entry, called by graphics_driver_start. */
uint32_t graphics_startup_entry(void (*callback)(void));

/* The other public data of the module. */
extern uint8_t graphics_flag_byte;
extern uint8_t graphics_fill_color;
extern uint8_t graphics_glyph_colors[246];
extern uint16_t graphics_row_offsets[0x8000];

/* Entries of the DOS table without a name; nothing in the program calls
 * them. */
void graphics_to_selected(int16_t x, int16_t y, int16_t columns,
    uint16_t rows, void *source);
uint16_t graphics_from_selected(int16_t x, int16_t y, int16_t columns,
    uint16_t rows, void *target);
void graphics_rect_copy_transparent(int16_t source_x, int16_t source_y,
    int16_t target_x, int16_t target_y, int16_t width, int16_t height,
    int16_t source_page, int16_t target_page);
void graphics_page_exchange(int16_t page);
int16_t graphics_flag_exchange(int16_t flag);
void graphics_empty(void);
uint32_t graphics_zero_result(void);

#endif
