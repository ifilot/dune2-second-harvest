/* Colour remapping. Replaces src/dune2/engine/video/remap.asm, resident
 * segment 29E2. A page is the host pointer resource_slot gives; a page
 * buffer must be 65536 bytes, offsets wrap in it. */
#include <stddef.h>

#include "../../dos.h"
#include "../../cost.h"
#include "graphics.h"                   /* page_row_offsets */

#define SCREEN_WIDTH        320
#define SPRITE_HAS_COLORS   1       /* bit of byte 0: own colour table */
#define SPRITE_COLORS       10      /* offset of that table */

#ifndef REMAP_MUTATE_COUNT
#define REMAP_MUTATE_COUNT  16      /* -D for the rejection check */
#endif

/* [29E2:000E] Pass the 16 colours of a sprite, if it has its own, through
 * a table of 256. NULL for either does nothing. */
void sprite_colors_remap(void *sprite, uint8_t *table)
{
    uint8_t *p = sprite;
    int i;

    if (p == NULL || table == NULL || !(p[0] & SPRITE_HAS_COLORS))
        return;
    dos_cycles += 98;
    for (i = 0; i < REMAP_MUTATE_COUNT; i++)
        p[SPRITE_COLORS + i] = table[p[SPRITE_COLORS + i]];
}

/* [29E2:0051] Replace each pixel of a rectangle of the page of slot (the
 * odd one of its pair) by table[pixel]. A width or height of 0 is not
 * checked and counts as 65536. */
void page_rect_remap(int16_t x, int16_t y, int16_t width, int16_t height,
                     int16_t slot, uint8_t *table)
{
    uint8_t *page = resource_slot((uint16_t)slot);
    uint16_t di = (uint16_t)(page_row_offsets[(uint16_t)y & 0x7fff] + x);
    uint16_t rows = (uint16_t)height;
    uint16_t count;

    if (table == NULL)
        return;
    dos_cycles += 60 + (rows ? rows : 0x10000u) *
                       (5 + 4u * (uint16_t)width);
    do {
        count = (uint16_t)width;
        do {
            page[di] = table[page[di]];
            di++;
        } while (--count);
        di = (uint16_t)(di + SCREEN_WIDTH - (uint16_t)width);
    } while (--rows);
}
