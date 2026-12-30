/* Pages, drawing, sprites and the palette.
 * One section a source file: its routines, then its shared variables.
 * Include it as dune2.h says. */
#ifndef DUNE2_E_VIDEO_H
#define DUNE2_E_VIDEO_H

/* graphics.asm: copies, fills, lines, glyphs, map tiles */
unsigned long far graphics_startup_entry(void (far *callback)(void));
extern void (far *far line_draw)(int x1, int y1, int x2, int y2, int color);
extern void (far *far tile_draw)(int number, int column, int y, int house);
extern void (far *far rectangle_fill)(int x1, int y1, int x2, int y2,
    int color);
extern void (far *far pixel_write)(int x, int y, int color);
extern void (far *far line_clip_bounds_set)(int x1, int y1, int x2, int y2);
extern void (far *far rectangle_copy)(int source_x, int source_y, int target_x,
    int target_y, int width, int height, int source_page, int target_page);
extern void (far *far page_copy)(int source_slot, int target_page,
    void far *unused);
extern void (far *far rectangle_to_page)(int x, int y, int columns,
    unsigned rows, void far *source);
extern unsigned char far *(far *far remap_generate)(unsigned char far *palette,
    unsigned char far *output, int color, int factor);
extern void (far *far rectangle_copy_columns)(int source_x, int source_y,
    int target_x, int target_y, int columns, int rows, int source_page,
    int target_page);
extern void (far *far page_clear_selected)(void);
extern void (far *far glyph_font_set)(void);
extern void (far *far rectangle_xor)(int x1, int y1, int x2, int y2,
    int color);
extern int (far *far pixel_read)(int x, int y);
extern void (far *far tile_source_set)(int page, void far *palettes,
    void far *numbers, unsigned count);
extern unsigned (far *far rectangle_from_page)(int x, int y, int columns,
    unsigned rows, void far *target);
extern void (far *far glyph_colors_range_set)(const unsigned char far *source,
    unsigned first, unsigned last);
extern void (far *far tile_size_set)(int columns, int rows,
    unsigned long third);
extern void (far *far screen_shake)(int count);
extern unsigned (far *far rectangle_size)(int columns, unsigned rows);

/* gfxinit.c: graphics start: mode, pages, font, palette */
int far graphics_initialize(int mode, const char far *font, int contiguous);
extern const unsigned char graphics_colors_ega[16];
extern const unsigned char graphics_colors_xga[16];
extern const char far *graphics_driver_names[7];

/* gfxstart.c: start of the graphics driver */
int far graphics_driver_start(const char far *name, const void far *state);

/* gfxptrs.asm: pointer block for a graphics driver; data only */
extern unsigned char graphics_driver_state[];

/* vidmode.c: BIOS video mode */
int far bios_mode_query(void);
void far bios_mode_select(int index);
extern unsigned bios_mode_default;
extern unsigned bios_mode_table[10];

/* pagesel.c: selects the page drawn to */
int far page_select(int page);

/* pageclr.c: clears pages and slot buffers */
void far page_clear(int page);
void far resource_slot_clear(int slot);
void far page_or_slot_clear(int slot);

/* resslot.c: addresses of the resource slot buffers */
void far *far resource_slot(unsigned index);
void far *far resource_slot_even(unsigned index);

/* clipcopy.c: clipped rectangle copy between pages */
void far page_copy_rect(int source_x, int source_y, int target_x, int target_y,
    int width, int height, int source_page, int target_page);

/* pagechg.asm: copies the changed words of a page to the screen */
void far page_show_changes(int y, int height, int page,
    unsigned char far *shadow);

/* border.c: one-pixel border of a rectangle */
void far border_draw(int left, int top, int right, int bottom, int color);

/* sprite.asm: raster_draw, sprite headers */
int far sprite_flags_get(void far *sprite);
void far raster_draw(int page, unsigned char far *sprite, int x, int y,
    int window, int flags, ...);
unsigned char far *far sprite_select(unsigned char far *table, int index);
void far sprite_scratch_set(unsigned char far *buffer, unsigned capacity);

/* sprsize.c: height and width of a sprite */
unsigned far sprite_width(void far *sprite);
unsigned far sprite_height(void far *sprite);

/* remap.asm: colour remap of a sprite or a page rectangle */
void far sprite_colors_remap(void far *sprite, unsigned char far *table);
void far page_rect_remap(int x, int y, int width, int height, int slot,
    unsigned char far *table);

/* palette.c: sets and fades the palette, reads one from a file */
void far palette_set(const unsigned char far *palette);
void far palette_fade(const unsigned char far *target, int duration);
void far glyph_colors_set(const unsigned char far *source);
void far palette_fade_between(unsigned char far *initial,
    const unsigned char far *target, int duration);
void far palette_read_file(const char far *name, void far *palette);

/* palstep.asm: palette output, one colour step */
void far palette_transfer(const unsigned char far *palette, int first,
    int last);
int far palette_step_color(unsigned char far *, int, int);
extern unsigned char mode3_palette_cache[768];

#endif
