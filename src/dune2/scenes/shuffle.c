/* A copy of a screen rectangle in random order, so that the new picture
 * dissolves in.
 *
 * Resident segment 2A43 (directory row 102), 000E..01C4. One original source
 * file; the names are assigned, not historical.
 *
 * Build: bcc -ml -G -Z.
 */

#include "dune2.h"
#include "g_scenes.h"
#include "e_video.h"
#include "e_input.h"
#include "e_time.h"

/* [2A43:000E] Copy a rectangle from one page to another in pieces of one
 * column of 8 pixels by two rows.
 *
 *   sx, sy       top left corner in the source, column and pixel row
 *   dx, dy       the same in the destination
 *   width        columns
 *   height       pixel rows
 *
 * The columns and the row pairs are each put in a random order. The outer
 * loop runs once for each row pair; the inner one goes through the columns
 * and takes the next pair of the shuffled list for each, starting over at
 * its end. For the screen as destination the mouse pointer is kept off the
 * rectangle meanwhile.
 *
 * ORIGINAL: the last row of an odd height is not copied, and more than 40
 * columns or 200 row pairs overrun the arrays on the stack.
 */
void far graphics_shuffled_copy(int sx, int sy, int dx, int dy,
                                unsigned int width, int height,
                                int source_page, int dest_page)
{
    unsigned int i;
    unsigned int column_pick;
    unsigned int row_pick;
    unsigned int swap;
    register unsigned int column;
    register unsigned int next;
    unsigned int columns[SCREEN_COLUMNS];
    unsigned int rows[SCREEN_ROWS];

    if (dest_page == PAGE_SCREEN)
        mouse_hide_in_area(dx << 3, dy, (dx + width) << 3, dy + height);
    height >>= 1; /* from here on the number of row pairs */
    for (column = 0; column < width; column++)
        columns[column] = column;
    for (i = 0; i < height; i++)
        rows[i] = i;
    for (column = 0; column < width; column++) {
        column_pick = random_range(0, width - 1);
        swap = columns[column_pick];
        columns[column_pick] = columns[column];
        columns[column] = swap;
    }
    for (i = 0; i < height; i++) {
        row_pick = random_range(0, height - 1);
        swap = rows[row_pick];
        rows[row_pick] = rows[i];
        rows[i] = swap;
    }
    for (i = 0; i < height; i++) {
        next = i;
        for (column = 0; column < width; column++) {
            column_pick = columns[column];
            row_pick = rows[next];
            next++; /* EXACT: not ++next inside the test */
            if (next >= height) next = 0;
            page_copy_rect(sx + column_pick, sy + row_pick * 2,
                           dx + column_pick, dy + row_pick * 2, 1, 2,
                           source_page, dest_page);
        }
    }
    if (dest_page == PAGE_SCREEN) mouse_show_from_area();
}
