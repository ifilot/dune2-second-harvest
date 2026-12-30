/* Drawing a picture on the selected page, clipped to a screen window: the
 * last step of wsa_display for an animation that keeps its picture in
 * memory. Replaces src/dune2/scenes/wsaframe.asm [271B:000C..0179].
 *
 * The four row routines have register entries; they are not exported, nor
 * is their table _wsa_frame_placement_dispat [271B:000C].
 * Offsets in the page and in the picture are 16 bits and wrap. A page
 * buffer must therefore be 64 KiB for the cases that leave the screen.
 *
 * -DDUNE2_V107: v1.07 uses bits 0..2 of the number on the priority page, v1.0
 * all 8 bits as a signed number. Nothing else differs. */
#include "wsaframe.h"

#include "../dos.h"
#include "../cost.h"
#include "../engine/video/graphics.h"   /* page_row_offsets */

#ifndef WSAFRAME_SCREEN_WIDTH
#define WSAFRAME_SCREEN_WIDTH 320
#endif

#define FRAME_SKIP_ZERO 1
#define FRAME_PRIORITY 2
#define FRAME_MODES 3

#ifdef DUNE2_V107
#define PRIORITY_MASK 0x07      /* and 7Fh, and 87h */
#else
#define PRIORITY_MASK 0xff
#endif

/* The word at this offset from screen_windows. */
static uint16_t window_word(uint16_t at)
{
    const uint8_t *bytes = (const uint8_t *)screen_windows + at;

    return (uint16_t)(bytes[0] | bytes[1] << 8);
}

/* [271B:0014] x, y count from the screen, not from the window.
 * DEFECT: a picture wholly left of the window is not refused; a width of 0
 * makes the modes other than 0 write 65536 pixels a row. A height of 0
 * draws 65536 rows. */
void wsa_frame_placement(int16_t x, int16_t y, uint16_t width, uint16_t height,
                         uint16_t window_number, uint16_t flags,
                         uint16_t image_offset, uint16_t image_segment,
                         uint16_t threshold)
{
    const uint8_t *picture = dos_memory + 16u * image_segment;
    const uint8_t *priority = 0, *cover = 0;
    uint16_t mode = flags & FRAME_MODES;
    uint16_t window = (uint16_t)(window_number << 4);
    uint16_t left, right, top, bottom, skip_left = 0, skip_right = 0;
    uint16_t ax, x_at = (uint16_t)x, y_at = (uint16_t)y;
    uint16_t si = image_offset, target, rows;
    int8_t limit = 0;
    uint8_t *page;

    if (mode & FRAME_PRIORITY) {
        cover = dos_memory + 16u * raster_lookup_b;
        priority = dos_memory + 16u * raster_lookup_a;
        limit = (int8_t)threshold;
    }
    page = resource_slot_even((uint16_t)page_selected);

    left = (uint16_t)(window_word(window) << 3);
    right = (uint16_t)(left + (window_word((uint16_t)(window + 4)) << 3));
    top = window_word((uint16_t)(window + 2));
    bottom = (uint16_t)(top + window_word((uint16_t)(window + 6)));

    /* Rows above the window. */
    ax = (uint16_t)(y_at - top);
    if (ax & 0x8000) {
        int32_t sum = (int16_t)ax + (int32_t)(int16_t)height;
        if (sum <= 0) return;
        ax = (uint16_t)(height - (uint16_t)sum);
        height = (uint16_t)sum;
        y_at = (uint16_t)(y_at + ax);
        si = (uint16_t)(si + (uint16_t)((uint32_t)ax * width));
    }
    /* Rows below. */
    ax = (uint16_t)(bottom - y_at);
    if ((ax & 0x8000) || ax == 0) return;
    if (ax < height) height = ax;
    /* Columns left of the window. */
    ax = (uint16_t)(x_at - left);
    if (ax & 0x8000) {
        skip_left = (uint16_t)-ax;
        x_at = (uint16_t)(x_at + skip_left);
        width = (uint16_t)(width - skip_left);
    }
    /* Columns right. */
    ax = (uint16_t)(right - x_at);
    if ((ax & 0x8000) || ax == 0) return;
    if (ax < width) {
        skip_right = (uint16_t)(width - ax);
        width = ax;
    }

    target = (uint16_t)(page_row_offsets[y_at & 0x7fff] + x_at);
    rows = height;
    {
        static const uint8_t pixel[4] = {0, 7, 11, 14};

        dos_cycles += 110 + rows * (mode ? 9u + pixel[mode] * width
                                         : 14u + (width >> 1) + (width & 1u));
    }
    do {
        uint16_t di = target, count = width;

        si = (uint16_t)(si + skip_left);
        if (mode == 0) {
            /* [271B:012D] Words, then the odd pixel. */
            uint16_t words = count >> 1;
            while (words--) {
                uint8_t low = picture[si++], high = picture[si++];
                page[di++] = low;
                page[di++] = high;
            }
            if (count & 1) page[di++] = picture[si++];
        } else {
            do {
                uint8_t pixel = picture[si++];

                if (mode == FRAME_SKIP_ZERO) {
                    /* [271B:0137] Colour 0 leaves the screen. */
                    if (pixel) page[di] = pixel;
                } else {
                    /* [271B:0143], [271B:015C] The pixel where the number
                     * on the priority page is not above the threshold,
                     * else the cover page. Signed. */
                    if ((mode == (FRAME_SKIP_ZERO | FRAME_PRIORITY) && !pixel)
                        || limit < (int8_t)(priority[di] & PRIORITY_MASK))
                        pixel = cover[di];
                    page[di] = pixel;
                }
                di++;
            } while (--count);
        }
        si = (uint16_t)(si + skip_right);
        target = (uint16_t)(target + WSAFRAME_SCREEN_WIDTH);
    } while (--rows);
}
