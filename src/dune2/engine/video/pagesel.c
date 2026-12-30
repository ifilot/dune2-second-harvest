/* The choice of the screen page that drawing goes to.
 *
 * Resident segment 22F7 (directory row 62), 000B..0025. One original source
 * file; the names are assigned, not historical.
 *
 * Build: bcc -ml.
 */

#include "dune2.h"
#include "e_data.h"
#include "e_video.h"

/* [22F7:000B] Make page the one that is drawn to (page_selected).
 *
 *   returns  the page that was selected before
 */
int far page_select(int page)
{
    int previous = page_selected;

    page_selected = page;
    return previous;
}
