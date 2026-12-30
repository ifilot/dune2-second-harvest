/* The dissolve: copy a rectangle of one screen page to another pixel by
 * pixel in a shuffled order. The sequence player (sequence.c), the end
 * credits (credits.c) and the strategic map (stratmap.c) use it.
 *
 * FBOV row 181, stub segment 3287, 0000..0210. One original source file
 * of one routine; the names are assigned, not historical.
 *
 * Build: bcc -ml. */
#include "dune2.h"

/* The largest rectangle: the whole screen. */
#define DISSOLVE_COLUMNS 320
#define DISSOLVE_ROWS 200

/* [DS:729C] The shuffled column numbers, then the shuffled row numbers. */
unsigned int dissolve_orders[DISSOLVE_COLUMNS + DISSOLVE_ROWS];

/* EXACT: this prototype stands before the declaration headers; the order of
 * these is the order of the entries of the overlay (dune2.h). */
void far page_rect_dissolve(int sx, int sy, unsigned int width,
                            unsigned int height, int source_page,
                            int dest_page, unsigned int delay,
                            int transparent);

#include "g_scenes.h"
#include "e_video.h"
#include "e_input.h"
#include "e_time.h"

/* [3287:0000] Copy the rectangle at (sx, sy) from source_page to the same
 * place on dest_page. One order of the columns and one of the rows are
 * shuffled; there are as many passes as rows, and each takes every column
 * once, walking the list of rows from another start, so that every pixel
 * is copied exactly once.
 *
 *   width, height   in pixels
 *   delay           ticks of clock_ticks to wait after each pass
 *   transparent     nonzero: pixels of colour 0 are not written
 *
 * The page that was selected on entry is selected again at the end.
 *
 * ORIGINAL: a width above 320 or a height above 200 is not tested and
 * runs over the lists. */
void far page_rect_dissolve(int sx, int sy, unsigned int width,
                            unsigned int height, int source_page,
                            int dest_page, unsigned int delay, int transparent)
{
    unsigned int far *columns;
    unsigned int far *rows;
    unsigned int swap;
    unsigned int i;
    unsigned int y;
    unsigned int next;
    int old_page;
    unsigned long end;
    register unsigned int column;
    register unsigned int x;

    if (dest_page == PAGE_SCREEN)
        mouse_hide_in_area(sx, sy, sx + width, sy + height);
    columns = dissolve_orders;
    rows = columns + DISSOLVE_COLUMNS; /* EXACT: from the pointer */
    for (column = 0; column < width; column++)
        columns[column] = column;
    for (column = 0; column < height; column++)
        rows[column] = column;
    /* Shuffle each list: exchange every entry with a random one. */
    for (column = 0; column < width; column++) {
        x = random_range(0, width - 1);
        y = column; /* EXACT: y as a copy of column */
        swap = columns[x];
        columns[x] = columns[y];
        columns[y] = swap;
    }
    for (column = 0; column < height; column++) {
        x = random_range(0, height - 1);
        y = column;
        swap = rows[x];
        rows[x] = rows[y];
        rows[y] = swap;
    }
    old_page = page_select(dest_page);
    for (i = 0; i < height; i++) {
        next = i;
        for (column = 0; column < width; column++) {
            x = sx + columns[column];
            y = sy + rows[next];
            next++;
            if (next >= height) next = 0;
            page_select(source_page);
            swap = pixel_read(x, y);
            page_select(dest_page);
            /* EXACT: the second test of transparent is redundant. */
            if (!transparent || transparent && swap) pixel_write(x, y, swap);
        }
        end = clock_ticks + delay;
        while (clock_ticks < end)
            ;
    }
    if (dest_page == PAGE_SCREEN) mouse_show_from_area();
    page_select(old_page);
}
