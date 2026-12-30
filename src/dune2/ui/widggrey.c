/* The drawing of a disabled widget that has WIDGET_STIPPLED.
 *
 * Resident segment 218B (directory row 42), 000E..00AF. One original
 * source file; the names are assigned, not historical. */

#include "dune2.h"
#include "g_widget.h"
#include "e_data.h"
#include "e_video.h"
#include "e_input.h"

/* [218B:000E] Draw the normal sprite of a widget and paint every other
 * pixel of its area with a colour, as a chequerboard. When the screen page
 * is selected the pointer is hidden meanwhile.
 *
 * ORIGINAL: x and y are taken as screen coordinates and image[0] as a
 * sprite. ui_widget_draw, which calls this, instead adds the corner of the
 * window, lets a negative x or y count from its far edge and has other
 * kinds of image too. */
void far ui_widget_draw_stippled(Widget far *node, unsigned color)
{
    if (!page_selected)
        mouse_hide_in_area(node->x, node->y, node->x + node->width,
                           node->y + node->height);
    raster_draw(page_selected, node->image[0], node->x, node->y, node->parent,
                0);
    stipple(node->x, node->y, node->width, node->height, color);
    if (!page_selected) mouse_show_from_area();
}
