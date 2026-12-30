/* Copy of the changed words of a page to the screen. Replaces
 * src/dune2/engine/video/pagechg.asm, resident segment 1B37. page is an
 * index of page_segments; page 0 is the screen. */
#include <string.h>

#include "../../dos.h"
#include "../../cost.h"
#include "graphics.h"                   /* page_row_offsets */

#ifndef PAGECHG_MUTATE_LAST
#define PAGECHG_MUTATE_LAST 0       /* 1 (-D, rejection check): no defect */
#endif

/* [1B37:0002] Compare height rows of the page from row y on with the
 * shadow, whose first byte stands for the start of row y; write each word
 * that differs to the shadow and to the screen.
 * DEFECT (kept): a difference in the last word compared is not copied. */
void page_show_changes(int16_t y, int16_t height, int16_t page,
                       uint8_t *shadow)
{
    uint16_t at = page_row_offsets[(uint16_t)y & 0x7fff];
    uint16_t count = page_row_offsets[(uint16_t)height & 0x7fff] >> 1;
    uint8_t *screen = dos_memory + 16u * page_segments[0];
    const uint8_t *source = dos_memory + 16u * page_segments[page & 31];
    uint32_t to = 0;

    dos_cycles += 45 + count;

    while (count) {
        count--;
        if (memcmp(source + at, shadow + to, 2) != 0) {
            if (!count && !PAGECHG_MUTATE_LAST)
                break;
            memcpy(shadow + to, source + at, 2);
            memcpy(screen + at, shadow + to, 2);
            dos_cycles += 12;
        }
        at = (uint16_t)(at + 2);
        to += 2;
    }
}
