/* The start of the graphics: video mode, driver, page buffers, font and
 * palette.
 *
 * Resident segment 2324 (directory row 65), 0009..0416. One original source
 * file; the names are assigned, not historical.
 *
 * Main data
 *   graphics_driver_names          the driver of each display kind
 *   page_sizes, page_segments      the page buffers; an even and the odd
 *                                  slot after it form a pair
 *   font_default, graphics_palette
 *
 * Build: bcc -ml.
 */

#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <time.h>
#include "dune2.h"
#include "g_flow.h"
#include "e_data.h"
#include "e_video.h"
#include "e_text.h"
#include "e_memory.h"
#include "e_input.h"
#include "e_time.h"


/* clang-format off */
/* [DS:647C], [DS:648C] 16 colour numbers each, copied to the start of
 * graphics_palette for the EGA and the XGA kind. */
const unsigned char graphics_colors_ega[16] =
    {0, 5, 3, 2, 10, 14, 12, 6, 4, 11, 9, 1, 0, 8, 7, 15};
const unsigned char graphics_colors_xga[16] =
    {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15};
/* [DS:649C] The driver overlay of each display kind. */
const char far *graphics_driver_names[7] =
    {"cga.ovl", "tga.ovl", "ega.ovl", "mga.ovl",
     "vga.ovl", "xga.ovl", "yga.ovl"};
/* clang-format on */

/* [2324:0009] Set up the graphics for one display kind.
 *
 *   mode        GRAPHICS_...
 *   font        file name of the default font, or null for none
 *   contiguous  nonzero takes all page buffers in one allocation
 *   returns     1, or 0 after a message if the driver or the font did not
 *               load
 *
 * It also seeds rand() with the time, starts the mouse (not for
 * GRAPHICS_KEEP_SCREEN) and selects window 0.
 *
 * page_sizes of the odd slots 3..15 gives the sizes of the buffers to
 * allocate. Slot 0 is video memory. So is slot 1 for the CGA, TGA, MGA and
 * YGA kinds; for the EGA, VGA and XGA kinds it is left as it was, and
 * further even slots are pointed at video memory instead.
 *
 * ORIGINAL: allocations are not checked, and mode indexes the table of
 * driver names without a test.
 */
int far graphics_initialize(int mode, const char far *font, int contiguous)
{
    unsigned long total;
    unsigned char far *buffer;
    unsigned long size;
    int slot;

    /* Clear the screen of the MGA kind before the mode is set.
     * EXACT: the empty cases are needed. */
    switch (mode) {
    case GRAPHICS_CGA: break;
    case GRAPHICS_TGA: break;
    case GRAPHICS_EGA: break;
    case GRAPHICS_MGA:
        memset((void far *)0xa0000000L, 0, 64000U); /* video memory at A000h */
        break;
    case GRAPHICS_VGA: break;
    case GRAPHICS_XGA: break;
    }

    /* Set the video mode, start the mouse and the driver. */
    if (mode != GRAPHICS_KEEP_SCREEN) {
        bios_mode_select(mode);
        mouse_initialize();
        if (!graphics_driver_start(graphics_driver_names[mode],
                                   graphics_driver_state)) {
            bios_mode_select(BIOS_MODE_RESTORE);
            sprintf(text_buffer, graphics_driver_error,
                    graphics_driver_names[mode]);
            dos_print(text_buffer);
            input_queue_reset();
            input_key_read();
            return 0;
        }
    }

    /* Allocate the page buffers: all in one block, which is then divided,
     * or each on its own. */
    if (contiguous) {
        total = 0;
        for (slot = 2; slot < PAGE_SLOTS; slot += 2) {
            size = page_sizes[slot + 1];
            /* round up to whole paragraphs of 16 bytes */
            size = (size + 15UL) & 0xfffffff0UL;
            if (size & 0xff000000UL) {
                game_cleanup();
                dos_print("PageArraySize is negative!\r\n");
                input_key_read();
                exit(5);
            }
            page_sizes[slot + 1] = size;
            page_sizes[slot] = size;
            total += size;
        }
        buffer = memory_allocate(
            total, page_alloc_flags[3] | (MEMORY_CLEAR | MEMORY_ALIGNED));
        for (slot = 2; slot < PAGE_SLOTS; slot += 2) {
            if (page_sizes[slot]) {
                page_segments[slot + 1] = (unsigned)(void _seg *)buffer;
                page_segments[slot] = (unsigned)(void _seg *)buffer;
                buffer = (unsigned char far *)((unsigned char huge *)buffer +
                                               page_sizes[slot]);
                buffer = memory_normalize(buffer);
            }
        }
    } else {
        for (slot = 2; slot < PAGE_SLOTS; slot += 2) {
            /* EXACT: "&& slot", though slot is never 0 here */
            if (page_sizes[slot + 1] && slot) {
                page_segments[slot + 1] =
                    (unsigned)((unsigned long)memory_allocate(
                                   page_sizes[slot + 1],
                                   page_alloc_flags[slot + 1] |
                                       MEMORY_ALIGNED) >>
                               16);
                page_segments[slot] = page_segments[slot + 1];
            }
        }
    }

    /* The segments of the slots that are video memory. */
    switch (mode) {
    case GRAPHICS_CGA:
    case GRAPHICS_TGA: page_segments[0] = page_segments[1] = 0xb800; break;
    case GRAPHICS_EGA:
        page_segments[0] = 0xa000;
        page_segments[2] = 0xa200;
        page_segments[4] = 0xa400;
        page_segments[6] = 0xa600;
        page_segments[8] = 0xa800;
        page_segments[10] = 0xaa00;
        page_segments[12] = 0xac00;
        page_segments[14] = 0xae00;
        break;
    case GRAPHICS_VGA:
    case GRAPHICS_XGA:
        page_segments[0] = 0xa000;
        page_segments[2] = 0xa400;
        page_segments[4] = 0xa800;
        page_segments[6] = 0xac00;
        break;
    case GRAPHICS_MGA:
    case GRAPHICS_YGA: page_segments[0] = page_segments[1] = 0xa000; break;
    case GRAPHICS_KEEP_SCREEN: break;
    }

    /* Clear the page and load the default font. */
    if (mode != GRAPHICS_KEEP_SCREEN) {
        page_clear_selected();
        if (font) {
            font_default = font_load(font);
            if (!font_default) {
                bios_mode_select(BIOS_MODE_RESTORE);
                sprintf(text_buffer, graphics_font_error, font);
                dos_print(text_buffer);
                input_key_read();
                return 0;
            }
            font_bind(font_default);
        }
    }

    /* A palette for the start: black, with the colours the kind needs. */
    graphics_palette =
        memory_allocate((unsigned long)PALETTE_BYTES, MEMORY_CLEAR);
    switch (mode) {
    case GRAPHICS_XGA:
        memcpy(graphics_palette, graphics_colors_xga, 16);
        palette_transfer(graphics_palette, 0, 16);
        break;
    case GRAPHICS_EGA:
        memcpy(graphics_palette, graphics_colors_ega, 16);
        palette_transfer(graphics_palette, 0, 16);
        break;
    case GRAPHICS_MGA:
    case GRAPHICS_VGA:
        /* colour 15 white: 3 components of 63 */
        memset(graphics_palette + 15 * 3, 63, 3);
        palette_set(graphics_palette);
        break;
    }

    /* The state of the retrace, the random numbers and the window. */
    retrace_classify();
    srand(time(0L));
    window_select(0);
    return 1;
}
