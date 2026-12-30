/* The stipple that marks a disabled widget. Replaces
 * src/dune2/ui/stiprect.asm, resident segment 27C1. The page is the host
 * pointer resource_slot_even gives for page_selected; it must be 65536
 * bytes. For y from 200 to 319 page_row_offsets is read past the 201
 * offsets of rows. */
#include "../dos.h"
#include "../cost.h"
#include "../engine/video/graphics.h"   /* page_row_offsets */

#define SCREEN_WIDTH    320
#define SCREEN_HEIGHT   200
#define GRAPHICS_MGA    3

#ifndef STIPRECT_MUTATE_LIMIT
#define STIPRECT_MUTATE_LIMIT SCREEN_WIDTH  /* -D for the rejection check */
#endif

/* [27C1:0006] Colour every second pixel of a rectangle of the selected
 * page, those with x + y even.
 * DEFECT (kept): y is compared with 320, not 200; for y from 200 to 319
 * the row count becomes 0 or less and the loop runs over 65000 rows. */
void stipple(int16_t x, int16_t y, int16_t width, int16_t height,
             uint16_t color)
{
    uint8_t *page;
    uint16_t di, cx, step, row, rows, offset, pairs;
    uint8_t odd;

    if (graphics_mode != GRAPHICS_MGA)
        return;
    page = resource_slot_even((uint16_t)page_selected);

    di = (uint16_t)x;
    cx = (uint16_t)width;
    if (width <= 0 || x >= SCREEN_WIDTH)
        return;
    if (x < 0) {
        di = (uint16_t)(di + cx);
        if ((int16_t)di <= 0)
            return;
        cx = di;
        di = 0;
    }
    if ((int16_t)(uint16_t)(cx + di) >= SCREEN_WIDTH)
        cx = (uint16_t)(SCREEN_WIDTH - di);
    step = (uint16_t)(SCREEN_WIDTH - cx);

    row = (uint16_t)y;
    rows = (uint16_t)height;
    if (height <= 0 || y >= STIPRECT_MUTATE_LIMIT)
        return;
    if (y < 0) {
        row = (uint16_t)(row + rows);
        if ((int16_t)row <= 0)
            return;
        rows = row;
        row = 0;
    }
    if ((int16_t)(uint16_t)(rows + row) >= SCREEN_HEIGHT)
        rows = (uint16_t)(SCREEN_HEIGHT - row);

    offset = (uint16_t)((row + di) & 1);    /* the place in each pair */
    di = (uint16_t)(di + page_row_offsets[row & 0x7fff]);
    odd = cx & 1;
    pairs = cx >> 1;
    dos_cycles += 61 + rows * (9 + (odd ? 3u : 0u) + 3u * pairs);
    do {
        for (cx = pairs; cx; cx--) {
            page[(uint16_t)(offset + di)] = (uint8_t)color;
            di = (uint16_t)(di + 2);
        }
        if (odd) {
            if (!offset)
                page[di] = (uint8_t)color;
            di++;
        }
        offset ^= 1;
        di = (uint16_t)(di + step);
    } while (--rows);
}
