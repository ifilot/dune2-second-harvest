/* What textdraw.c takes from other modules, for textdraw_check.py. The
 * calls of the graphics driver are written down. */
#include <stdint.h>

uint8_t *font_current;
uint32_t dos_cycles;
int16_t width_base;
int16_t font_line_spacing;
int32_t call_log[0x40000];
uint32_t call_count;

static void note(int32_t kind, int32_t a, int32_t b, int32_t c)
{
    if (call_count + 4 > sizeof call_log / sizeof *call_log) return;
    call_log[call_count++] = kind;
    call_log[call_count++] = a;
    call_log[call_count++] = b;
    call_log[call_count++] = c;
}

static void colors(const uint8_t *source, uint16_t first, uint16_t last)
{
    note(1, source[0] | source[1] << 8, first, last);
}

static void glyph(int16_t character, int16_t x, int16_t y)
{
    note(2, (uint16_t)character, (uint16_t)x, (uint16_t)y);
}

void (*glyph_colors_range_set)(const uint8_t *, uint16_t, uint16_t) = colors;
void (*glyph_draw)(int16_t, int16_t, int16_t) = glyph;
