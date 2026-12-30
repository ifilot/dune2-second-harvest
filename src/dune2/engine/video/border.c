/* The one-pixel border of a rectangle.
 *
 * Resident segment 227A (directory row 50), 000B..0079. One original source
 * file; the names are assigned, not historical.
 *
 * Build: bcc -ml.
 */

#include "dune2.h"
#include "e_video.h"

/* [227A:000B] Draw the top, bottom, left and right edge of a rectangle. The
 * corners are inclusive pixel positions; color is a colour number.
 */
void far border_draw(register int left, register int top, int right,
                     int bottom, int color)
{
    line_draw(left, top, right, top, color);
    line_draw(left, bottom, right, bottom, color);
    line_draw(left, top, left, bottom, color);
    line_draw(right, top, right, bottom, color);
}
