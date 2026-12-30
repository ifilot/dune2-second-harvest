/* A change of the place and size of a screen window.
 *
 * Resident segment 22F9 (directory row 63), 0006..0050. One original source
 * file; the names are assigned, not historical.
 *
 * Build: bcc -ml.
 */

#include "dune2.h"
#include "g_data.h"
#include "e_data.h"
#include "e_text.h"

/* [22F9:0006] Set the place and size of one entry of screen_windows. x and
 * width count 8 pixels, y and height pixel rows. The selected window is
 * selected again, so that the new values take effect.
 *
 * ORIGINAL: the number of the window is not checked.
 */
void far window_geometry(int window, int x, int y, int width, int height)
{
    screen_windows[window].x = x;
    screen_windows[window].y = y;
    screen_windows[window].width = width;
    screen_windows[window].height = height;
    if (window_index == window) window_select(window);
}
