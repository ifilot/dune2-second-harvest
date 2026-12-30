/* Clipped copy of a rectangle from one screen page to another.
 *
 * Resident segment 2235 (directory row 45), 0007..009D. One original source
 * file; the names are assigned, not historical.
 *
 * Build: bcc -ml.
 */

#include "dune2.h"
#include "e_video.h"

/* [2235:0007] Clip a rectangle at the left and top of the screen and let
 * the graphics library copy it.
 *
 *   source_x, target_x, width   in columns of 8 pixels
 *   source_y, target_y, height  in pixel rows
 *
 * A negative position on either side moves both positions and shortens
 * the rectangle. Nothing is copied if a start column is past the right
 * edge. Width and height are limited to the screen before the clipping.
 *
 * ORIGINAL: a rectangle that starts on the screen and reaches past its
 * right or bottom edge is passed on as it is; the library routine
 * (graphics.asm) receives it.
 */
void far page_copy_rect(register int source_x, int source_y,
                        register int target_x, int target_y, int width,
                        int height, int source_page, int target_page)
{
    if (width > SCREEN_COLUMNS) width = SCREEN_COLUMNS;
    if (height > SCREEN_ROWS) height = SCREEN_ROWS;
    if (source_x < 0) {
        target_x -= source_x;
        width += source_x;
        source_x = 0;
    }
    /* EXACT: one early return; an if around the rest differs. */
    if (source_x >= SCREEN_COLUMNS || target_x >= SCREEN_COLUMNS) return;
    if (target_x < 0) {
        source_x -= target_x;
        width += target_x;
        target_x = 0;
    }
    if (source_y < 0) {
        target_y -= source_y;
        height += source_y;
        source_y = 0;
    }
    if (target_y < 0) {
        source_y -= target_y;
        height += target_y;
        target_y = 0;
    }
    rectangle_copy_columns(source_x, source_y, target_x, target_y, width,
                           height, source_page, target_page);
}
