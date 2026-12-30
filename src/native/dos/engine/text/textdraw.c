/* A text in the current font, glyph by glyph, with its line breaks.
 * Replaces src/dune2/engine/text/textdraw.asm [29EE:000A..00F5]. The
 * glyphs are drawn by the graphics driver, through glyph_draw. */
#include "textdraw.h"

#include "../../dos.h"
#include "../../cost.h"
#include "../video/graphics.h"   /* glyph_colors_range_set, glyph_draw */

#ifndef TEXTDRAW_SCREEN_WIDTH
#define TEXTDRAW_SCREEN_WIDTH 320
#endif
#define SCREEN_HEIGHT 200

#define FONT_INFO 4             /* word: offset of the info block */
#define FONT_WIDTHS 8           /* word: offset of the width table */
#define INFO_HEIGHT 4           /* byte of the info block: height */

uint8_t text_draw_colors[2];

static uint16_t word_at(const uint8_t *at)
{
    return (uint16_t)(at[0] | at[1] << 8);
}

/* [29EE:000C] Negative x or y count as 0; nothing is drawn if x or y is off
 * the screen or there is no font. A carriage return, or a glyph that would
 * pass the right edge, goes to the next line at the first x. */
void text_draw_backend(const char *text, int16_t x, int16_t y,
                       int16_t foreground, int16_t background)
{
    const uint8_t *font = font_current, *at = (const uint8_t *)text;
    uint16_t widths, height, start_x, bx, cx;

    if (!font) return;
    widths = word_at(font + FONT_WIDTHS);
    height = font[(uint16_t)(word_at(font + FONT_INFO) + INFO_HEIGHT)];

    bx = x < 0 ? 0 : (uint16_t)x;
    if (bx >= TEXTDRAW_SCREEN_WIDTH) return;
    start_x = bx;
    if (y >= SCREEN_HEIGHT) return;
    cx = y < 0 ? 0 : (uint16_t)y;

    text_draw_colors[1] = (uint8_t)foreground;
    text_draw_colors[0] = (uint8_t)background;
    glyph_colors_range_set(text_draw_colors, 0, 1);
    dos_cycles += 80;

    while (*at) {
        uint16_t advance;

        if (*at == 13) {
            bx = start_x;
            cx = (uint16_t)(cx + height + font_line_spacing);
            at++;
            continue;
        }
        advance = (uint16_t)(font[(uint16_t)(widths + *at)] + width_base);
        if ((uint16_t)(bx + advance) > TEXTDRAW_SCREEN_WIDTH) {
            bx = start_x;
            cx = (uint16_t)(cx + height + font_line_spacing);
        }
        if (cx >= SCREEN_HEIGHT) break;
        glyph_draw(*at, (int16_t)bx, (int16_t)cx);
        dos_cycles += 40;
        bx = (uint16_t)(bx + advance);
        at++;
    }
}
