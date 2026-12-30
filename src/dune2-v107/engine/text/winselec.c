/* The current screen window: making a window current and clearing it.
 *
 * v1.07: a new file. In v1.0 the three routines stand in window.c, all
 * of it resident. v1.07 loads window.c as an overlay; the frequent
 * calls of these three stay resident here. Resident segment 05B7
 * (directory row 3), 0000..0169.
 *
 * Main data: window_page_lines and window_cursor_column of window.c.
 *
 * Build: bcc -ml -y -i64. */
#include "dune2.h"

#include "g_data.h"
#include "e_data.h"
#include "e_video.h"
#include "e_text.h"

/* The size of a text cell in pixels. */
#define COLUMN_WIDTH (font_width + width_base)
#define LINE_HEIGHT (font_height + font_line_spacing)

/* [05B7:0000] Make a window the current one: copy its record to
 * the window_ variables and work out the text cell counts.
 *
 *   returns  the index of the window that was current
 *
 * ORIGINAL: the index is not checked, nor the divisions for a font
 * of size 0. */
int far window_select(int index)
{
    int old = window_index;
    unsigned int far *fields;
    window_index = index;
    /* EXACT: the record is read through a moving pointer, not member
     * by member. */
    fields = (unsigned int far *)&screen_windows[index];
    window_x = *fields++;
    window_y = *fields++;
    window_width = *fields++;
    window_height = *fields++;
    window_ink = *fields++;
    window_paper = *fields++;
    window_cursor_x = *fields++;
    window_cursor_row = *fields++;
    window_page_lines = 0;
    window_cursor_column = (unsigned int)window_cursor_x / COLUMN_WIDTH;
    window_text_rows = ((unsigned)window_height - font_line_spacing) /
                       LINE_HEIGHT;
    window_pixel_width = window_width << 3;
    window_text_columns = window_pixel_width / COLUMN_WIDTH;
    return old;
}

/* [05B7:00E4] Make a window current and clear it.
 *
 *   returns  the index of the window that was current */
int far window_select_clear(int index)
{
    int old = window_select(index);
    window_clear();
    return old;
}

/* [05B7:0103] Fill the current window with its paper colour and
 * put the cursor at its top left. */
void far window_clear(void)
{
    int left = window_x << 3;
    int top = window_y;
    int right = (window_x + window_width) << 3;
    int bottom = window_y + window_height;
    rectangle_fill(left, top, right - 1, bottom - 1, window_paper);
    window_cursor_x = window_cursor_column = 0; /* EXACT */
    window_cursor_row = 0;
    window_page_lines = 0;
}
