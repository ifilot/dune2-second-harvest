/* Clearing of screen pages and of the buffers of the resource slots.
 *
 * Resident segment 223E (directory row 46), 000E..00D5. One original source
 * file; the names are assigned, not historical.
 *
 * Main data
 *   page_sizes      the size in bytes of each page or buffer
 *
 * How the routines relate
 *   page_or_slot_clear calls page_clear for an even number and
 *   resource_slot_clear for an odd one.
 *
 * Build: bcc -ml.
 */

#include <mem.h>
#include <dos.h>
#include "dune2.h"
#include "e_data.h"
#include "e_video.h"

/* The most that one call of memset clears here. It is a whole number of
 * paragraphs (16 bytes). */
#define CLEAR_PIECE 64000L

/* [223E:000E] Clear a screen page: select it, clear it through the graphics
 * library and select the page that was selected before.
 */
void far page_clear(int page)
{
    int previous;

    previous = page_select(page);
    page_clear_selected();
    page_select(previous);
}

/* [223E:0037] Fill the whole buffer of a resource slot with zeros.
 *
 *   slot     index into page_sizes; resource_slot gives the buffer of the
 *            odd slot of the pair that slot belongs to
 *
 * The buffer is cleared in pieces. Between two pieces the segment of the
 * pointer is advanced, so its offset stays the same.
 */
void far resource_slot_clear(register int slot)
{
    unsigned char far *buffer;
    long remaining;

    buffer = resource_slot(slot);
    remaining = page_sizes[slot];
    while (remaining > CLEAR_PIECE) {
        memset(buffer, 0, (unsigned)CLEAR_PIECE);
        remaining -= CLEAR_PIECE;
        buffer = MK_FP(FP_SEG(buffer) + (unsigned)(CLEAR_PIECE / 16),
                       FP_OFF(buffer));
    }
    memset(buffer, 0, (unsigned)remaining);
}

/* [223E:00B9] Clear by number: an odd number names a resource slot, an even
 * one a screen page. Nothing in the program calls it.
 */
void far page_or_slot_clear(register int slot)
{
    if (slot & 1)
        resource_slot_clear(slot);
    else
        page_clear(slot);
}
