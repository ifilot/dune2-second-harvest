/* Keeping the mouse pointer out of a screen window while it is drawn in.
 *
 * Resident segment 2477 (directory row 73), 000D..007D. One original source
 * file; the names are assigned, not historical.
 *
 * Build: bcc -ml.
 */

#include "dune2.h"
#include "g_data.h"
#include "e_text.h"
#include "e_input.h"

/* [2477:000D] Hide the mouse pointer if it meets the area of entry index
 * of screen_windows, until mouse_show_from_window.
 */
void far mouse_hide_in_window(int index)
{
    int left = screen_windows[index].x << 3; /* 8 pixels each */
    int top = screen_windows[index].y;
    int width = screen_windows[index].width << 3;
    int height = screen_windows[index].height;
    mouse_hide_in_area(left, top, left + width - 1, top + height - 1);
}

/* [2477:0074] End what mouse_hide_in_window began. */
void far mouse_show_from_window(void)
{
    mouse_show_from_area();
}
