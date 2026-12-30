/* The addresses of the buffers of the resource slots. The buffers are
 * numbered in pairs; page_segments holds the segment of each.
 *
 * Resident segment 228D (directory row 54), 000C..003F. One original source
 * file; the names are assigned, not historical.
 *
 * Build: bcc -ml.
 */

#include "dune2.h"
#include "e_data.h"
#include "e_video.h"

/* The far pointer to offset 0 of a segment. */
#define SLOT_POINTER(segment) ((void far *)((unsigned long)(segment) << 16))

/* [228D:000C] The buffer of the odd slot of the pair that index belongs to.
 * Only the low four bits of index are used.
 */
void far *far resource_slot(unsigned int index)
{
    index &= PAGE_SLOTS - 1;
    return SLOT_POINTER(page_segments[index | 1]);
}

/* [228D:0026] The buffer of the even slot of the pair that index belongs
 * to. Only the low four bits of index are used.
 */
void far *far resource_slot_even(unsigned int index)
{
    index &= PAGE_SLOTS - 1;
    return SLOT_POINTER(page_segments[index & ~1]);
}
