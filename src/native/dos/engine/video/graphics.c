/* The graphics library: most of what the program draws with that is not a
 * sprite. The C replacement of src/dune2/engine/video/graphics.asm, resident
 * segment 200A, 000E..13BD, and of its entry table, DS:5D0E..5DD9.
 *
 * Main data
 *   page_segments       the segment of each page (engdata.c); a page lies in
 *                       dos_memory at 16 times its segment (graphics.h)
 *   page_selected       the page that routines without a page argument draw
 *                       on (engdata.c)
 *   the entry pointers  the named entries of the DOS table, at the end
 *
 * Offsets in a page are uint16_t and wrap at 64 KiB as DI and SI do. What a
 * caller gives by a far pointer is reached by a host pointer, which does not
 * wrap.
 * Loops that DOS counts down in a register before it tests it are do-while
 * loops here: a count of 0 stands for 65536 (256 for a byte).
 *
 * Units: a "column" is 8 pixels wide (40 to a row), a row is one pixel high.
 */
#include "graphics.h"

#include "../../dos.h"
#include "../../cost.h"

/* tests/native/dos/graphics_check.py builds this file with GRAPHICS_REJECT
 * set to a number: that one place then computes something wrong, and the
 * check must notice. */
#ifdef GRAPHICS_REJECT
#define REJECT(number, right, wrong) \
    (GRAPHICS_REJECT == (number) ? (wrong) : (right))
#else
#define REJECT(number, right, wrong) (right)
#endif

#define SCREEN_WIDTH 320
#define SCREEN_HEIGHT 200
#define SCREEN_COLUMNS 40
#define PAGE_WORDS 32000                /* a page of 64000 bytes */

/* The page number selects a pair; higher bits are ignored. */
#define PAGE_EVEN_MASK 0x1e

/* The header of a font: words with offsets from the header. */
#define FONT_INFO 4                     /* the info block */
#define FONT_GLYPHS 6                   /* the offsets of the glyphs */
#define FONT_WIDTHS 8                   /* the width table */
#define FONT_ROWS 12                    /* the row table */
#define INFO_HEIGHT 4                   /* byte in the info block */

/* Colours of a tile palette that change with the house. */
#define HOUSE_COLOR_FIRST 0x90
#define HOUSE_COLOR_LAST 0xa0

/* Where the end of a line lies outside the clip rectangle. */
#define OUT_ABOVE 1
#define OUT_BELOW 2
#define OUT_LEFT 4
#define OUT_RIGHT 8

/* The CRT controller of the VGA in a colour mode. DOS takes the first from
 * the BIOS variable 0040:0063. */
#define CRTC_INDEX 0x3d4
#define CRTC_DATA 0x3d5
#define CRTC_STATUS 0x3da
#define CRTC_START_HIGH 0x0c
#define CRTC_START_LOW 0x0d
#define STATUS_RETRACE 8

/* [200A:002F] The value graphics_flag_exchange keeps; no other user. */
uint8_t graphics_flag_byte;
/* [200A:003A] The colour of the last graphics_fill_rectangle. */
uint8_t graphics_fill_color;

/* [200A:0030], [200A:003B] Four words that page_window_save and
 * page_window_restore copy. No drawing routine reads them. */
static uint16_t page_current[4];
static uint16_t page_saved[4];

/* [200A:0072] The clip rectangle of lines, inclusive. */
static int16_t line_clip_xmin = 0;
static int16_t line_clip_ymin = 0;
static int16_t line_clip_xmax = SCREEN_WIDTH - 1;
static int16_t line_clip_ymax = SCREEN_HEIGHT - 1;

/* [200A:007C] Offsets from the header of the current font, and [200A:008A]
 * the font itself; null until one is set. */
static uint16_t font_info_offset;
static uint16_t font_glyph_offsets;
static uint16_t font_width_offsets;
static uint16_t font_row_offsets;
static const uint8_t *font_buffer;

/* [200A:0091] The colours of the 16 pixel values of a glyph. A font holds two
 * pixels to a byte: the low four bits are looked up at 0..15, the high four
 * where they stand, at 00h, 10h .. F0h. glyph_colors_range_set writes both.
 * The other bytes are 0 and not looked up. */
uint8_t graphics_glyph_colors[246] = {
    0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15,
    [0x10] = 1, [0x20] = 2, [0x30] = 3, [0x40] = 4, [0x50] = 5,
    [0x60] = 6, [0x70] = 7, [0x80] = 8, [0x90] = 9, [0xa0] = 10,
    [0xb0] = 11, [0xc0] = 12, [0xd0] = 13, [0xe0] = 14, [0xf0] = 15
};

/* [200A:0187] The offset of each of the 200 rows in a page, then 64000, the
 * end of the page, then six zero words as in DOS. DOS does not check a row
 * number and reads other variables behind these 207 words; the table is filled
 * with 0 here up to the last number that an index of words can reach. */
#define ROW(y) ((y) * SCREEN_WIDTH)
#define ROWS5(y) ROW(y), ROW((y) + 1), ROW((y) + 2), ROW((y) + 3), ROW((y) + 4)
#define ROWS20(y) ROWS5(y), ROWS5((y) + 5), ROWS5((y) + 10), ROWS5((y) + 15)
#define ROWS100(y) ROWS20(y), ROWS20((y) + 20), ROWS20((y) + 40), \
    ROWS20((y) + 60), ROWS20((y) + 80)
uint16_t graphics_row_offsets[0x8000] =
     {ROWS100(0), ROWS100(100), ROW(200)};

/* [200A:0325] The palettes of the tiles, 16 colours each, the table with the
 * palette number of each tile, and the segment of the pixels.
 * tile_source_set. */
static const uint8_t *tile_palettes;
static const uint8_t *tile_palette_numbers;
static uint16_t tile_segment;           /* of the pixels */

/* [200A:0343] The size of a tile. tile_size_set. */
static uint16_t tile_row_gap;           /* row end to next row */
static uint16_t tile_row_count;
static uint16_t tile_pairs_per_row;     /* pixel pairs in a row */
static uint16_t tile_dispatch;          /* 0, 2: draw; 4: do not */
static uint16_t tile_paragraphs;        /* 16 byte units per tile */

/* [200A:12BD] The table graphics_remap_generate works out. */
static uint8_t graphics_remap_table[256];

/* [200A:0E2C] The segment of a page: the even word of its pair. */
static uint16_t page_even(int16_t page)
{
    return page_segments[page & PAGE_EVEN_MASK];
}

/* [200A:0E24] The odd word. */
static uint16_t page_odd(int16_t page)
{
    return page_segments[(page & PAGE_EVEN_MASK) + 1];
}

/* The memory at offset 0 of a segment, where DOS loads DS or ES. Segment 0 is
 * not a null pointer here: as in DOS it is the start of the memory. */
static uint8_t *segment_memory(uint16_t segment)
{
    return dos_memory + 16L * segment;
}

/* [200A:0E02] The memory of the selected page. */
static uint8_t *page_drawn(void)
{
    return segment_memory(page_even(page_selected));
}

/* The offset of a row; twice the row wraps at 64 KiB, as BX does. */
static uint16_t row_offset(uint16_t y)
{
    return graphics_row_offsets[y & 0x7fff];
}

/* A little-endian word in the memory of a caller. */
static uint16_t word_at(const uint8_t *at)
{
    return (uint16_t)(at[0] | at[1] << 8);
}

/* The body of the two copies in pixels; skip_zero leaves out colour 0. */
static void rectangle_copy_body(int16_t source_x, int16_t source_y,
    int16_t target_x, int16_t target_y, int16_t width, int16_t height,
    int16_t source_page, int16_t target_page, int skip_zero)
{
    const uint8_t *source;
    uint8_t *target;
    uint16_t from, to, gap, count, rows;
    int16_t over;
    uint8_t color;

    /* Cut what lies left of or above a page. The sums are 16 bits wide. */
    if (source_x >= SCREEN_WIDTH) return;
    if (source_x < 0) {
        target_x = (int16_t)REJECT(1, target_x + source_x,
                                   target_x - source_x);
        width = (int16_t)(width + source_x);
        source_x = 0;
    }
    if (source_y >= SCREEN_HEIGHT) return;
    if (source_y < 0) {
        target_y = (int16_t)(target_y + source_y);
        height = (int16_t)(height + source_y);
        source_y = 0;
    }
    if (target_x >= SCREEN_WIDTH) return;
    if (target_x < 0) {
        source_x = (int16_t)(source_x + target_x);
        width = (int16_t)(width + target_x);
        target_x = 0;
    }
    if (target_y >= SCREEN_HEIGHT) return;
    if (target_y < 0) {
        source_y = (int16_t)(source_y + target_y);
        height = (int16_t)(height + target_y);
        target_y = 0;
    }

    /* Then what lies right of or below a page, source first. */
    over = (int16_t)(SCREEN_WIDTH - source_x - width);
    if (over < 0) width = (int16_t)(width + over);
    over = (int16_t)(SCREEN_HEIGHT - source_y - height);
    if (over < 0) height = (int16_t)(height + over);
    over = (int16_t)(SCREEN_WIDTH - target_x - width);
    if (over < 0) width = (int16_t)(width + over);
    over = (int16_t)(SCREEN_HEIGHT - target_y - height);
    if (over < 0) height = (int16_t)(height + over);

    /* Give up unless the result lies inside both pages. */
    if (source_x < 0 || source_x >= SCREEN_WIDTH) return;
    if (target_x < 0 || target_x >= SCREEN_WIDTH) return;
    if (source_y < 0 || source_y >= SCREEN_HEIGHT) return;
    if (target_y < 0 || target_y >= SCREEN_HEIGHT) return;
    if (width < 0 || width > SCREEN_WIDTH) return;
    if (height < 0 || height > SCREEN_HEIGHT) return;

    from = (uint16_t)(row_offset((uint16_t)source_y) + source_x);
    to = (uint16_t)(row_offset((uint16_t)target_y) + target_x);
    gap = (uint16_t)(SCREEN_WIDTH - width);
    source = segment_memory(page_even(source_page));
    target = segment_memory(page_even(target_page));
    rows = (uint16_t)height;
    dos_cycles += 140 + rows * (skip_zero ? 5 + 7u * (uint16_t)width
                                          : 5u + (uint16_t)width);
    if (!skip_zero) {
        do {
            for (count = (uint16_t)width; count; count--)
                target[to++] = source[from++];
            to = (uint16_t)(to + gap);
            from = (uint16_t)(from + gap);
        } while (--rows);
    } else {
        do {
            count = (uint16_t)width;    /* 0 stands for 65536 here */
            do {
                color = source[from++];
                if (color != REJECT(2, 0, 1)) target[to] = color;
                to++;
            } while (--count);
            to = (uint16_t)(to + gap);
            from = (uint16_t)(from + gap);
        } while (--rows);
    }
}

/* [200A:0359] rectangle_copy: copy a rectangle from one page to another.
 *
 * Everything is in pixels; what lies outside either page is cut off. Rows
 * are copied from the top and pixels from the left, so a rectangle that
 * overlaps its target further down or to the right repeats itself.
 *
 * DEFECT: a negative source x makes the width smaller, as it should, but
 * moves the target x to the left by the same amount and not to the right;
 * the other three edges at the top and left are treated the same way.
 * DEFECT: a height of 0, given or left by the cutting, is not refused: the
 * row loop then runs 65536 times.
 */
static void graphics_rectangle_copy(int16_t source_x, int16_t source_y,
    int16_t target_x, int16_t target_y, int16_t width, int16_t height,
    int16_t source_page, int16_t target_page)
{
    rectangle_copy_body(source_x, source_y, target_x, target_y, width, height,
                        source_page, target_page, 0);
}

/* [200A:0367] The same copy without the pixels of colour 0. A width of 0
 * counts as 65536 here. */
void graphics_rect_copy_transparent(int16_t source_x, int16_t source_y,
    int16_t target_x, int16_t target_y, int16_t width, int16_t height,
    int16_t source_page, int16_t target_page)
{
    rectangle_copy_body(source_x, source_y, target_x, target_y, width, height,
                        source_page, target_page, 1);
}

/* [200A:04AF] page_copy: copy a whole page. The source is the odd entry of
 * its pair, the target the even one. Nothing is done when one of the segments
 * is 0 or both are the same. The third argument is not read. */
static void graphics_page_copy(int16_t from, int16_t to, void *unused)
{
    uint16_t source_segment = page_odd(from);
    uint16_t target_segment = page_even(to);
    const uint8_t *source = segment_memory(source_segment);
    uint8_t *target = segment_memory(target_segment);
    uint8_t low, high;
    int32_t i;

    (void)unused;
    if (!source_segment || !target_segment ||
        source_segment == target_segment) return;
    dos_cycles += PAGE_WORDS + 48;
    /* A word at a time, forward; the pages may overlap. */
    for (i = 0; i < REJECT(3, PAGE_WORDS, PAGE_WORDS - 1) * 2; i += 2) {
        low = source[i];
        high = source[i + 1];
        target[i] = low;
        target[i + 1] = high;
    }
}

/* x and y of the copies between a page and memory, moved to the nearest place
 * on the page, as the offset of the first pixel. */
static uint16_t block_offset(int16_t x, int16_t y)
{
    if (x < 0) x = 0;
    if (x >= SCREEN_COLUMNS) x = SCREEN_COLUMNS - 1;
    if (y < 0) y = 0;
    if (y >= SCREEN_HEIGHT) y = SCREEN_HEIGHT - 1;
    return (uint16_t)(row_offset((uint16_t)y) + 8 * x);
}

/* The body of the two copies from memory to a page. */
static void rectangle_to_page_body(int16_t page, int16_t x, int16_t y,
    int16_t columns, uint16_t rows, const uint8_t *source)
{
    uint16_t to = block_offset(x, y);
    uint16_t width = (uint16_t)columns;
    uint16_t count;
    uint8_t *target;
    uint8_t low, high;

    /* The comparison is unsigned: a negative width is the largest one. */
    if (width > SCREEN_COLUMNS) width = SCREEN_COLUMNS;
    if (width == 0) return;
    if (rows > SCREEN_HEIGHT) rows = SCREEN_HEIGHT;
    if (rows == 0) return;

    target = segment_memory(page_even(page));
    dos_cycles += 76 + rows * (4u + 4 * width);
    do {
        for (count = (uint16_t)(width * 4); count; count--) {
            low = *source++;
            high = *source++;
            target[to++] = low;
            target[to++] = high;
        }
        to = (uint16_t)(to + REJECT(4, 320, 312) - width * 8);
    } while (--rows);
}

/* [200A:0502] rectangle_to_page: copy a rectangle from memory to page 0.
 * x and columns count 8 pixels; the memory holds the rows without gaps,
 * columns * 8 bytes each.
 *
 * ORIGINAL: x and y are moved to the nearest place on the page, and the size
 * is only limited to that of the page: a rectangle that passes the right edge
 * goes on in the next row, one that passes the bottom goes on behind the
 * page. A negative size counts as the largest one.
 */
static void graphics_rectangle_to_page(int16_t x, int16_t y, int16_t columns,
    uint16_t rows, void *source)
{
    rectangle_to_page_body(0, x, y, columns, rows, source);
}

/* [200A:04E7] The same on the selected page. */
void graphics_to_selected(int16_t x, int16_t y, int16_t columns,
    uint16_t rows, void *source)
{
    rectangle_to_page_body(page_selected, x, y, columns, rows, source);
}

/* One component of a colour moved towards the reference by factor / 256:
 * c - (c - r) * factor / 256. The difference is a signed byte and the lowest
 * bit of the factor is lost. */
static uint8_t remap_shift(uint8_t component, uint8_t reference,
    uint8_t factor)
{
    int8_t difference = (int8_t)(component - reference);
    uint16_t product = (uint16_t)(difference * (factor >> 1) * 2);

    return (uint8_t)(component - (product >> 8));
}

/* The square of the difference of two components, a signed byte. */
static uint16_t remap_square(uint8_t component, uint8_t shifted)
{
    int8_t difference = (int8_t)(component - shifted);

    return (uint16_t)(difference * difference);
}

/* [200A:05A1] remap_generate: work out a colour table that shifts every
 * colour of a palette towards one of them.
 *
 *   palette  256 colours of three bytes: red, green, blue
 *   output   takes the 256 bytes of the table; may be null
 *   color    number of the colour to shift to, 0..255
 *   factor   how far, in 256ths, 0..255; its lowest bit is lost
 *   returns  the library's own copy of the table
 *
 * For each colour from 1 on: its components are moved towards those of the
 * reference colour, and the entry becomes the colour of the palette that
 * comes closest, by the sum of the squared differences; of equal ones the
 * last. Colour 0 is never chosen and maps to itself. The colour itself is
 * not chosen either, unless it is the reference colour.
 * With a null palette the old table stays and output is not written.
 */
static uint8_t *graphics_remap_generate(uint8_t *palette, uint8_t *output,
    int16_t color, int16_t factor)
{
    const uint8_t *reference, *entry;
    uint8_t shifted[3], base[3], best;
    uint16_t distance, best_distance;
    int i, candidate, part;

    if (!palette) return graphics_remap_table;
    dos_cycles += 255 * (75 + 255 * 23u);
    reference = palette + 3 * color;
    for (part = 0; part < 3; part++) base[part] = reference[part];
    graphics_remap_table[0] = 0;
    for (i = 1; i < 256; i++) {
        for (part = 0; part < 3; part++)
            shifted[part] = remap_shift(palette[3 * i + part], base[part],
                                        (uint8_t)factor);
        best = (uint8_t)color;
        best_distance = 0xffff;
        for (candidate = 1; candidate < 256; candidate++) {
            entry = palette + 3 * candidate;
            distance = 0;
            for (part = 0; part < 3; part++)
                distance = (uint16_t)(distance +
                                      remap_square(entry[part], shifted[part]));
            if (REJECT(5, distance > best_distance,
                       distance >= best_distance)) continue;
            if (candidate != (uint8_t)color && candidate == i) continue;
            best_distance = distance;
            best = (uint8_t)candidate;
        }
        graphics_remap_table[i] = best;
    }
    if (output)
        for (i = 0; i < 256; i++) output[i] = graphics_remap_table[i];
    return graphics_remap_table;
}

/* [200A:06E1] rectangle_copy_columns: copy a rectangle of whole columns from
 * one page to another; x and width count 8 pixels. page_copy_rect
 * (clipcopy.c) cuts the rectangle first.
 * Nothing is copied when x or y lies beyond the page or the width is not
 * 1..40. A negative x or y becomes 0 without a change of the size, and a
 * rectangle that passes the right edge goes on in the next row.
 *
 * ORIGINAL: a rectangle that passes the last row is cut to 199 - y rows, so
 * row 199 is not copied; one that ends exactly there is copied whole. The y
 * in this test is that of the target as given, also when it is negative.
 * With a target wholly above the page the unsigned test takes the negative
 * sum for a large one, and 199 - y rows are copied.
 * DEFECT: a height of 0, given or left by that cut when y is 199, is not
 * refused: the row loop then runs 65536 times.
 */
static void graphics_page_rect_copy(int16_t source_x, int16_t source_y,
    int16_t target_x, int16_t target_y, int16_t columns, int16_t rows,
    int16_t source_page, int16_t target_page)
{
    const uint8_t *source;
    uint8_t *target;
    uint16_t from, to, bottom, gap, count, left;
    uint8_t low, high;

    if (source_x >= SCREEN_COLUMNS || source_y >= SCREEN_HEIGHT) return;
    if (source_x < 0) source_x = 0;
    if (source_y < 0) source_y = 0;
    if (target_x >= SCREEN_COLUMNS || target_y >= SCREEN_HEIGHT) return;
    from = (uint16_t)(row_offset((uint16_t)source_y) + 8 * source_x);
    to = block_offset(target_x, target_y);
    if (columns > SCREEN_COLUMNS || columns < 1) return;

    bottom = (uint16_t)(target_y + rows);
    if (bottom > SCREEN_HEIGHT)
        rows = (int16_t)(rows - (bottom - REJECT(6, 199, 200)));
    if (rows < 0) return;

    source = segment_memory(page_even(source_page));
    target = segment_memory(page_even(target_page));
    gap = (uint16_t)(SCREEN_WIDTH - 8 * columns);
    left = (uint16_t)rows;
    dos_cycles += 99 + left * (5u + 4 * (uint16_t)columns);
    do {
        for (count = (uint16_t)(columns * 4); count; count--) {
            low = source[from++];
            high = source[from++];
            target[to++] = low;
            target[to++] = high;
        }
        from = (uint16_t)(from + gap);
        to = (uint16_t)(to + gap);
    } while (--left);
}

/* [200A:07A0] page_clear_selected: fill the selected page with colour 0. */
static void graphics_clear_selected(void)
{
    uint8_t *page = page_drawn();
    int32_t i;

    dos_cycles += PAGE_WORDS + 32;

    for (i = 0; i < REJECT(7, PAGE_WORDS, PAGE_WORDS - 1) * 2; i++)
        page[i] = 0;
}

/* [200A:07BD] glyph_draw: draw one character on the selected page.
 *
 *   character  only the low byte is used
 *   x, y       the top left corner in pixels
 *
 * Nothing is drawn unless the whole character lies on the page, or when no
 * font is set or the font has no glyph for the character. The font gives the
 * pixels only for the rows between the first and the last that are not empty.
 * The colours are those of glyph_colors_range_set; a pixel whose colour is 0
 * is left as it is. A glyph width of 0 counts as 65536.
 *
 * DEFECT: for a glyph without any rows of pixels the empty rows below are not
 * filled, also when pixel value 0 has a colour.
 */
static void graphics_glyph_draw(int16_t character, int16_t x, int16_t y)
{
    const uint8_t *font = font_buffer;
    const uint8_t *pixels;
    uint8_t *page;
    uint16_t glyph, left, top, width, height, to, gap, count, rows;
    uint8_t empty_top, filled, empty_bottom, background, color, pair;

    if (!font) return;
    character &= 0xff;
    glyph = word_at(font + (uint16_t)(font_glyph_offsets + 2 * character));
    if (glyph == 0) return;
    left = (uint16_t)x;
    if (left >= SCREEN_WIDTH) return;
    width = font[(uint16_t)(font_width_offsets + character)];
    if (left + width > SCREEN_WIDTH) return;
    top = (uint16_t)y;
    if (top >= SCREEN_HEIGHT) return;
    height = font[(uint16_t)(font_info_offset + INFO_HEIGHT)];
    if (top + height > SCREEN_HEIGHT) return;

    /* The row table: the empty rows above, the rows with pixels. The rest is
     * empty below, as a byte. */
    empty_top = font[(uint16_t)(font_row_offsets + 2 * character)];
    filled = font[(uint16_t)(font_row_offsets + 2 * character + 1)];
    empty_bottom = (uint8_t)(height - (empty_top + filled));

    pixels = font + glyph;
    to = (uint16_t)(row_offset(top) + left);
    gap = (uint16_t)(SCREEN_WIDTH - width);
    page = page_drawn();
    background = graphics_glyph_colors[0];
    dos_cycles += 95 + filled * (4 + 9u * width);
    if (background)
        dos_cycles += (empty_top + (filled ? empty_bottom : 0)) * (4 + 3u * width);

    /* The empty rows above: skip them, or fill them when pixel value 0 has a
     * colour. */
    if (background == 0) {
        to = (uint16_t)(to + row_offset(empty_top));
    } else {
        for (rows = empty_top; rows; rows--) {
            count = width;
            do page[to++] = background; while (--count);
            to = (uint16_t)(to + gap);
        }
    }

    /* The rows with pixels. A byte holds two, the left one in its low four
     * bits; each row starts with a new byte. */
    if (filled == 0) return;
    for (rows = filled; rows; rows--) {
        count = width;
        do {
            pair = *pixels++;
            color = graphics_glyph_colors[pair & REJECT(8, 0x0f, 0x07)];
            if (color) page[to] = color;
            to++;
            if (--count == 0) break;
            color = graphics_glyph_colors[pair & 0xf0];
            if (color) page[to] = color;
            to++;
        } while (--count);
        to = (uint16_t)(to + gap);
    }

    /* The empty rows below, filled when pixel value 0 has a colour. */
    if (background == 0) return;
    for (rows = empty_bottom; rows; rows--) {
        count = width;
        do page[to++] = background; while (--count);
        to = (uint16_t)(to + gap);
    }
}

/* [200A:090C] glyph_font_set: take over font_current: keep its address and
 * copy the offsets graphics_glyph_draw works with. For a null font nothing
 * changes. */
static void graphics_font_cache(void)
{
    const uint8_t *font = font_current;

    if (!font) return;
    font_buffer = font;
    font_info_offset = word_at(font + FONT_INFO);
    font_glyph_offsets = word_at(font + FONT_GLYPHS);
    font_width_offsets = word_at(font + REJECT(9, FONT_WIDTHS, FONT_GLYPHS));
    font_row_offsets = word_at(font + FONT_ROWS);
}

/* a * b / divisor as IMUL and IDIV do it. Returns 0 where the 8086 raises the
 * divide error: the quotient does not fit into 16 bits. */
static int scale(int16_t a, int16_t b, int16_t divisor, int16_t *quotient)
{
    int64_t result;

    if (divisor == 0) return 0;
    result = ((int64_t)a * b) / divisor;
    if (result < -32768 || result > 32767) return 0;
    *quotient = (int16_t)result;
    return 1;
}

/* [200A:0A37] Move point 1 along the line to point 2 as far as y = edge:
 * x = x1 + (x2 - x1) * (edge - y1) / (y2 - y1). With x and y exchanged this
 * is [200A:0A6E]. Returns 0 for a divide error. */
static int intersect(int16_t *x1, int16_t *y1, int16_t x2, int16_t y2,
    int16_t edge)
{
    int16_t move;

    if (!scale((int16_t)(x2 - *x1), (int16_t)(edge - *y1),
               (int16_t)(y2 - *y1), &move)) return 0;
    *x1 = (int16_t)(*x1 + REJECT(10, move, move + 1));
    *y1 = edge;
    return 1;
}

/* [200A:0A83] The OUT_ bits of a point. */
static int outcode(int16_t x, int16_t y)
{
    int code = 0;

    if (y < line_clip_ymin) code |= OUT_ABOVE;
    if (y > line_clip_ymax) code |= OUT_BELOW;
    if (x < line_clip_xmin) code |= OUT_LEFT;
    if (x > line_clip_xmax) code |= OUT_RIGHT;
    return code;
}

#define NEGATE(value) ((value) = (int16_t)-(value))

/* [200A:0A17] Move an end of the line to one of the edges its code names.
 * Returns 1 when it was moved, 0 for a code without an edge to cut at, and -1
 * for a divide error. */
static int clip_end(int code, int16_t *x, int16_t *y, int16_t x2, int16_t y2)
{
    int done;

    switch (code) {
    case OUT_ABOVE:
    case OUT_RIGHT | OUT_ABOVE:
        done = intersect(x, y, x2, y2, line_clip_ymin);
        break;
    case OUT_BELOW:
    case OUT_LEFT | OUT_BELOW:
        /* With the signs of all y turned round the bottom is a top. */
        NEGATE(*y);
        NEGATE(y2);
        done = intersect(x, y, x2, y2, (int16_t)-line_clip_ymax);
        NEGATE(*y);
        break;
    case OUT_LEFT:
    case OUT_LEFT | OUT_ABOVE:
        done = intersect(y, x, y2, x2, line_clip_xmin);
        break;
    case OUT_RIGHT:
    case OUT_RIGHT | OUT_BELOW:
        NEGATE(*x);
        NEGATE(x2);
        done = intersect(y, x, y2, x2, (int16_t)-line_clip_xmax);
        NEGATE(*x);
        break;
    default:                            /* inside, or an empty rectangle */
        return 0;
    }
    return done ? 1 : -1;
}

static void swap_words(int16_t *a, int16_t *b)
{
    int16_t kept = *a;

    *a = *b;
    *b = kept;
}

/* [200A:097F] The line itself. Returns 0 where DOS stops with a divide error,
 * which needs ends more than 32767 apart; the line is then not drawn. */
static int line_core(uint8_t *page, int16_t x1, int16_t y1, int16_t x2,
    int16_t y2, uint8_t color)
{
    int first, second, moved, right;
    uint16_t at, height, width, count, longer, shorter, along, aside;
    int16_t left, rest;

    /* Cut the line (the method of Cohen and Sutherland), unless both ends lie
     * inside. Point 1 is the end in AX, BX. */
    if (outcode(x1, y1) | outcode(x2, y2)) {
        for (;;) {
            first = outcode(x1, y1);
            swap_words(&x1, &x2);
            swap_words(&y1, &y2);
            second = outcode(x1, y1);
            if ((first | second) == 0) break;
            if (first & second) return 1;
            /* Move the second end if it lies outside, otherwise the first,
             * and test again. */
            moved = clip_end(second, &x1, &y1, x2, y2);
            if (moved == 0) {
                swap_words(&x1, &x2);
                swap_words(&y1, &y2);
                moved = clip_end(first, &x1, &y1, x2, y2);
            }
            if (moved < 0) return 0;
        }
    }

    if (y1 == y2) {
        /* Horizontal. */
        if (x1 >= x2) swap_words(&x1, &x2);
        at = (uint16_t)(row_offset((uint16_t)y1) + x1);
        count = (uint16_t)(x2 - x1 + 1);
        dos_cycles += 67 + count;
        while (count--) page[at++] = color;
        return 1;
    }

    /* The upper end becomes the start. */
    if (y2 < y1) {
        swap_words(&x1, &x2);
        swap_words(&y1, &y2);
    }
    height = (uint16_t)(y2 - y1);
    at = (uint16_t)(row_offset((uint16_t)y1) + x1);
    if (x1 == x2) {
        /* Vertical. */
        count = (uint16_t)(height + 1);
        dos_cycles += 90 + 3 * count;
        do {
            page[at] = color;
            at = (uint16_t)(at + SCREEN_WIDTH);
        } while (--count);
        return 1;
    }

    /* Sloping lines (the method of Bresenham): one pixel for each step of the
     * longer side; along and aside are what the two steps add. */
    right = x2 > x1;
    width = (uint16_t)(right ? x2 - x1 : x1 - x2);
    if ((int16_t)width >= (int16_t)height) {
        longer = width;
        shorter = height;
        along = right ? 1 : 0xffff;
        aside = SCREEN_WIDTH;
    } else {
        longer = height;
        shorter = width;
        along = SCREEN_WIDTH;
        aside = right ? 1 : 0xffff;
    }
    dos_cycles += 90 + 6 * longer + 3 * shorter;
    left = (int16_t)longer;
    rest = (int16_t)(longer >> 1);
    for (;;) {
        page[at] = color;
        if (--left < 0) return 1;
        at = (uint16_t)(at + along);
        rest = (int16_t)(rest - shorter);
        if (rest < 0) {
            rest = (int16_t)(rest + longer);
            at = (uint16_t)(at + aside);
        }
    }
}

/* [200A:0957] line_draw: draw a line on the selected page, both ends included,
 * cut at the clip rectangle of line_clip_bounds_set. */
static void graphics_line_draw(int16_t x1, int16_t y1, int16_t x2, int16_t y2,
    int16_t color)
{
    (void)line_core(page_drawn(), x1, y1, x2, y2, (uint8_t)color);
}

/* [200A:0B6A] tile_draw: draw one map tile on the selected page.
 *
 *   number   the tile; not checked
 *   column   x in columns
 *   y        in pixels; nothing is cut at the edges of the page
 *   house    bits 0..3 are used
 *
 * The pixels and palettes are those of tile_source_set, the size is that of
 * tile_size_set. Each tile has a palette of 16 colours, chosen by a table with
 * one byte for each tile. The colours 90h..A0h of the palette are raised by 16
 * for each house. A pixel whose colour is 0 is left as it is.
 *
 * ORIGINAL: with A0h the range has 17 colours, one more than a house has.
 * DEFECT: ui_widget_draw (widget.c) passes three arguments only; the house is
 * then the word above them on the stack.
 */
static void graphics_tile_draw(int16_t number, int16_t column, int16_t y,
    int16_t house)
{
    const uint8_t *palette, *pixels;
    uint8_t colors[16], shade, rows, pairs, pair, color;
    uint8_t *page;
    uint16_t to;
    int i;

    shade = (uint8_t)((house & 0x0f) << 4);
    palette = tile_palettes + 16 * tile_palette_numbers[(uint16_t)number];
    for (i = 0; i < 16; i++) {
        color = palette[i];
        if (color >= HOUSE_COLOR_FIRST &&
            color <= REJECT(11, HOUSE_COLOR_LAST, HOUSE_COLOR_LAST - 1))
            color = (uint8_t)(color + shade);
        colors[i] = color;
    }
    to = (uint16_t)(row_offset((uint16_t)y) + 8 * column);
    page = page_drawn();
    if (tile_dispatch == 4) return;

    /* A byte holds two pixels, the left one in its high four bits. */
    pixels = segment_memory((uint16_t)(
        tile_segment + (uint32_t)(uint16_t)number * tile_paragraphs));
    rows = (uint8_t)tile_row_count;     /* 0 stands for 256 in both */
    dos_cycles += 205 + rows * (5 + 19u * tile_pairs_per_row);
    do {
        pairs = (uint8_t)tile_pairs_per_row;
        do {
            pair = *pixels++;
            color = colors[pair >> 4];
            if (color) page[to] = color;
            to++;
            color = colors[pair & 0x0f];
            if (color) page[to] = color;
            to++;
        } while (--pairs);
        to = (uint16_t)(to + tile_row_gap);
    } while (--rows);
}

/* A coordinate moved to the nearest place in 0..limit - 1. */
static int16_t bounded(int16_t value, int16_t limit)
{
    if (value < 0) return 0;
    return value < limit ? value : (int16_t)(limit - 1);
}

/* [200A:0C73] rectangle_xor: combine every pixel of a rectangle on the
 * selected page with a colour by exclusive or. Both corners belong to the
 * rectangle and may come in any order. Each coordinate is limited to the
 * page, so a rectangle wholly outside it still changes the pixels at the
 * edge. */
static void graphics_rect_xor(int16_t x1, int16_t y1, int16_t x2, int16_t y2,
    int16_t color)
{
    uint8_t *page = page_drawn();
    uint8_t *row;
    int x, y;

    x1 = bounded(x1, SCREEN_WIDTH);
    y1 = bounded(y1, SCREEN_HEIGHT);
    x2 = bounded(x2, SCREEN_WIDTH);
    y2 = bounded(y2, SCREEN_HEIGHT);
    if (x2 < x1) swap_words(&x1, &x2);
    if (y2 < y1) swap_words(&y1, &y2);
    dos_cycles += 73 + (uint32_t)(y2 - y1 + 1) * (3u + 4 * (x2 - x1 + 1));
    for (y = y1; y <= y2; y++) {
        row = page + graphics_row_offsets[y];
        for (x = x1; x <= REJECT(12, x2, x2 - 1); x++) row[x] ^= (uint8_t)color;
    }
}

/* [200A:0D26] Store a byte in graphics_flag_byte and return the old one. What
 * it stands for is not known; no user. */
int16_t graphics_flag_exchange(int16_t flag)
{
    int16_t previous = graphics_flag_byte;

    graphics_flag_byte = (uint8_t)flag;
    return previous;
}

/* [200A:0D3B] rectangle_fill: fill a rectangle on the selected page. Both
 * corners belong to the rectangle; x1, y1 must be the top left one, otherwise
 * nothing is drawn.
 *
 * DEFECT: a rectangle that passes the right edge or the bottom of the page is
 * not drawn at all. At the left and the top a negative coordinate becomes 0,
 * so a rectangle wholly outside there still fills the first column or row.
 */
static void graphics_fill_rectangle(int16_t x1, int16_t y1, int16_t x2,
    int16_t y2, int16_t color)
{
    uint8_t *page = page_drawn();
    uint8_t *row;
    int x, y;

    graphics_fill_color = (uint8_t)color;
    if (x1 < 0) x1 = 0;
    if (y1 < 0) y1 = 0;
    if (x2 < 0) x2 = 0;
    if (y2 < 0) y2 = 0;
    if (x2 >= REJECT(13, SCREEN_WIDTH, SCREEN_WIDTH + 1)) return;
    if (y2 >= SCREEN_HEIGHT) return;
    if (x1 <= x2 && y1 <= y2)
        dos_cycles += 80 + (uint32_t)(y2 - y1 + 1) * (4u + (x2 - x1 + 1));
    for (y = y1; y <= y2; y++) {
        row = page + graphics_row_offsets[y];
        for (x = x1; x <= x2; x++) row[x] = (uint8_t)color;
    }
}

static int outside_page(int16_t x, int16_t y)
{
    return x < 0 || x >= SCREEN_WIDTH ||
           y < 0 || y >= REJECT(14, SCREEN_HEIGHT, SCREEN_HEIGHT - 1);
}

/* [200A:0E3E] pixel_read: the colour of a pixel of the selected page, 0
 * outside it. */
static int16_t graphics_pixel_read(int16_t x, int16_t y)
{
    if (outside_page(x, y)) return 0;
    return page_drawn()[graphics_row_offsets[y] + x];
}

/* [200A:0ED0] What the module entry returns: in DOS the low word is the offset
 * of the routine that exchanges the pointers of graphics_driver_state, the
 * high word the size of the library in paragraphs. The program ignores it.
 * [200A:000E] The entry does not read its argument. */
uint32_t graphics_startup_entry(void (*callback)(void))
{
    (void)callback;
    return 0x013c0e77;
}

/* [200A:0EE5] tile_source_set: set where tile_draw takes its tiles from.
 *
 *   page      the page whose memory holds the pixels (icon_load); the odd
 *             entry of its pair
 *   palettes  16 bytes each
 *   numbers   the palette number of each tile, one byte each
 *   count     the number of tiles; not read
 */
static void graphics_tile_source_set(int16_t page, void *palettes,
    void *numbers, uint16_t count)
{
    (void)count;
    tile_segment = REJECT(15, page_odd(page), page_even(page));
    tile_palettes = palettes;
    tile_palette_numbers = numbers;
}

/* [200A:0F42] An entry that does nothing. The 18 entries of the DOS table that
 * lead to a single RETF have no replacement. */
void graphics_empty(void)
{
}

/* [200A:0F47] Exchange the contents of a page with those of page 0. No user. */
void graphics_page_exchange(int16_t page)
{
    uint8_t *other = segment_memory(page_even(page));
    uint8_t *screen = segment_memory(page_even(0));
    uint8_t kept[2], moved[2];
    int32_t i;

    for (i = 0; i < PAGE_WORDS * 2; i += 2) {
        kept[0] = screen[i];
        kept[1] = screen[i + 1];
        moved[0] = other[i];
        moved[1] = other[i + 1];
        screen[i] = moved[0];
        screen[i + 1] = moved[1];
        other[i] = kept[0];
        other[i + 1] = kept[REJECT(16, 1, 0)];
    }
}

/* [200A:0F80] pixel_write: set a pixel of the selected page; nothing happens
 * outside it. */
static void graphics_pixel_write(int16_t x, int16_t y, int16_t color)
{
    if (outside_page(x, y)) return;
    page_drawn()[graphics_row_offsets[y] + x] = (uint8_t)color;
}

/* [200A:0FB8] page_window_save: copy page_current to page_saved. The mouse
 * routines call this and page_window_restore around the drawing of the
 * pointer. Nothing else reads either, so the two have no effect on the
 * picture. */
static void graphics_page_save(void)
{
    int i;

    for (i = 0; i < 4; i++) page_saved[i] = page_current[i];
}

/* [200A:0FE1] page_window_restore: copy page_saved back to page_current and
 * set it to 0, 40, 0, 200. The argument is not read. */
static void graphics_page_restore(void *unused)
{
    int i;

    (void)unused;
    for (i = 0; i < 4; i++) page_current[i] = page_saved[i];
    page_saved[0] = 0;
    page_saved[1] = REJECT(17, 40, 39);
    page_saved[2] = 0;
    page_saved[3] = 200;
}

/* The body of the two copies from a page to memory. */
static uint16_t rectangle_from_page_body(int16_t page, int16_t x, int16_t y,
    int16_t columns, int16_t rows, uint8_t *target)
{
    uint16_t from = block_offset(x, y);
    const uint8_t *source;
    uint8_t low, high;
    int row, count;

    if (columns <= 0 || rows <= 0) return 0;
    if (columns > SCREEN_COLUMNS) columns = SCREEN_COLUMNS;
    if (rows > SCREEN_HEIGHT) rows = SCREEN_HEIGHT;
    source = segment_memory(page_even(page));
    dos_cycles += 85 + (uint32_t)rows * (4 + 4 * columns);
    for (row = 0; row < rows; row++) {
        for (count = columns * 4; count; count--) {
            low = source[from++];
            high = source[from++];
            *target++ = low;
            *target++ = high;
        }
        from = (uint16_t)(from + SCREEN_WIDTH - 8 * columns);
    }
    return (uint16_t)(8 * columns * REJECT(18, rows, rows - 1));
}

/* [200A:1026] rectangle_from_page: copy a rectangle from page 0 to memory, the
 * reverse of rectangle_to_page, with the same arguments and the same treatment
 * of x, y and of the edges. It returns the bytes written. A size that is not
 * positive copies nothing here and returns 0. */
static uint16_t graphics_rectangle_from_page(int16_t x, int16_t y,
    int16_t columns, uint16_t rows, void *target)
{
    return rectangle_from_page_body(0, x, y, columns, (int16_t)rows, target);
}

/* [200A:0F20] The same from the selected page. */
uint16_t graphics_from_selected(int16_t x, int16_t y, int16_t columns,
    uint16_t rows, void *target)
{
    return rectangle_from_page_body(page_selected, x, y, columns,
                                    (int16_t)rows, target);
}

/* [200A:10E7] line_clip_bounds_set: set the clip rectangle of the lines; its
 * edges belong to it. It is not checked against the page: outside of it a line
 * needs rows that row_offset does not have. */
static void graphics_line_clip_set(int16_t x1, int16_t y1, int16_t x2,
    int16_t y2)
{
    line_clip_xmin = x1;
    line_clip_ymin = y1;
    line_clip_xmax = x2;
    line_clip_ymax = REJECT(19, y2, x2);
}

/* [200A:110C] glyph_colors_range_set: set the colours of the glyph pixel
 * values first..last; source has one byte for each. Only bits 0..3 of first
 * and last count; nothing is done when last is below first. */
static void graphics_glyph_color_set(const uint8_t *source, uint16_t first,
    uint16_t last)
{
    int i;

    last &= 0x0f;
    for (i = first & 0x0f; i <= last; i++) {
        graphics_glyph_colors[i] = *source;
        graphics_glyph_colors[i * REJECT(20, 16, 15)] = *source++;
    }
}

/* [200A:1159] Return 0. No user. */
uint32_t graphics_zero_result(void)
{
    return 0;
}

/* [200A:1162] tile_size_set: set the size of the tiles for tile_draw. columns
 * and rows count 8 pixels. Only square tiles below 3 by 3 are drawn; for any
 * other size tile_draw draws nothing. third is not used.
 *
 * DEFECT: for tiles of 1 by 1 the size of a tile comes out as 0 paragraphs, so
 * every number draws tile 0. A tile of 2 by 2 has 8 paragraphs, which is
 * right.
 */
static void graphics_tile_size_set(int16_t columns, int16_t rows,
    uint32_t third)
{
    (void)third;
    if (columns == rows && columns < 3) {
        tile_dispatch = (uint16_t)(columns & 2);
        tile_paragraphs = (uint16_t)(((uint16_t)columns >> 1) << 3);
        tile_pairs_per_row = (uint16_t)(columns * 4);
        tile_row_count = (uint16_t)(columns * 8);
        tile_row_gap = (uint16_t)(SCREEN_WIDTH -
                                  REJECT(21, columns, columns + 1) * 8);
    } else {
        tile_dispatch = 4;
        tile_paragraphs = 2;
        tile_pairs_per_row = 4;
        tile_row_count = 8;
        tile_row_gap = SCREEN_WIDTH - 8;
    }
}

/* Wait for the start of a vertical retrace and for its end. host_service lets
 * the machine layer move its clock. */
static void crtc_wait(void)
{
    do host_service(); while (!(dos_inportb(CRTC_STATUS) & STATUS_RETRACE));
    do host_service(); while (dos_inportb(CRTC_STATUS) & STATUS_RETRACE);
}

/* The address of the first byte the CRT controller shows. */
static void crtc_start_set(uint16_t address)
{
    dos_outportb(CRTC_INDEX, CRTC_START_HIGH);
    dos_outportb(CRTC_DATA, (uint8_t)(address >> 8));
    dos_outportb(CRTC_INDEX, CRTC_START_LOW);
    dos_outportb(CRTC_DATA, (uint8_t)address);
}

/* [200A:120A] screen_shake: show the page from another start address until two
 * more vertical retraces have passed, then from its start again, count times.
 * The address is 0140h. In the 256 colour mode it counts 4 bytes, so the
 * picture stands 4 rows higher.
 *
 * ORIGINAL: a count of 0 shakes 65536 times.
 */
static void graphics_crtc_pulse(int16_t count)
{
    uint16_t left = (uint16_t)count;

    do {
        crtc_wait();
        crtc_start_set(REJECT(22, 0x0140, 0x0141));
        crtc_wait();
        crtc_wait();
        crtc_start_set(0);
    } while (--left);
}

/* [200A:1285] rectangle_size: the bytes that a rectangle takes in memory, for
 * the copies between a page and memory. columns is limited to 1..40 and rows
 * to 1..200, both as signed numbers. */
static uint16_t graphics_rectangle_size(int16_t columns, uint16_t rows)
{
    int16_t height = (int16_t)rows;

    if (columns < 1) columns = 1;
    if (columns > SCREEN_COLUMNS) columns = SCREEN_COLUMNS;
    if (height < REJECT(23, 1, 0)) height = REJECT(23, 1, 0);
    if (height > SCREEN_HEIGHT) height = SCREEN_HEIGHT;
    return (uint16_t)(8 * columns * height);
}

/* [DS:5D0E] The named entries of the table. */
void (*rectangle_copy)(int16_t, int16_t, int16_t, int16_t, int16_t, int16_t,
    int16_t, int16_t) = graphics_rectangle_copy;
void (*rectangle_to_page)(int16_t, int16_t, int16_t, uint16_t, void *) =
    graphics_rectangle_to_page;
void (*page_copy)(int16_t, int16_t, void *) = graphics_page_copy;
uint8_t *(*remap_generate)(uint8_t *, uint8_t *, int16_t, int16_t) =
    graphics_remap_generate;
void (*rectangle_copy_columns)(int16_t, int16_t, int16_t, int16_t, int16_t,
    int16_t, int16_t, int16_t) = graphics_page_rect_copy;
void (*page_clear_selected)(void) = graphics_clear_selected;
void (*glyph_draw)(int16_t, int16_t, int16_t) = graphics_glyph_draw;
void (*glyph_font_set)(void) = graphics_font_cache;
void (*line_draw)(int16_t, int16_t, int16_t, int16_t, int16_t) =
    graphics_line_draw;
void (*tile_draw)(int16_t, int16_t, int16_t, int16_t) = graphics_tile_draw;
void (*rectangle_xor)(int16_t, int16_t, int16_t, int16_t, int16_t) =
    graphics_rect_xor;
void (*rectangle_fill)(int16_t, int16_t, int16_t, int16_t, int16_t) =
    graphics_fill_rectangle;
int16_t (*pixel_read)(int16_t, int16_t) = graphics_pixel_read;
void (*tile_source_set)(int16_t, void *, void *, uint16_t) =
    graphics_tile_source_set;
void (*pixel_write)(int16_t, int16_t, int16_t) = graphics_pixel_write;
void (*page_window_save)(void) = graphics_page_save;
void (*page_window_restore)(void *) = graphics_page_restore;
uint16_t (*rectangle_from_page)(int16_t, int16_t, int16_t, uint16_t, void *) =
    graphics_rectangle_from_page;
void (*line_clip_bounds_set)(int16_t, int16_t, int16_t, int16_t) =
    graphics_line_clip_set;
void (*glyph_colors_range_set)(const uint8_t *, uint16_t, uint16_t) =
    graphics_glyph_color_set;
void (*tile_size_set)(int16_t, int16_t, uint32_t) = graphics_tile_size_set;
void (*screen_shake)(int16_t) = graphics_crtc_pulse;
uint16_t (*rectangle_size)(int16_t, uint16_t) = graphics_rectangle_size;
uint16_t *page_row_offsets = graphics_row_offsets;
