/* Moving the pointer from the program, to a position or by a distance.
 *
 * Replaces src/dune2/engine/input/mousemov.asm (segment 29C5, row 92). */
#include "mouse.h"

static int16_t clip(int16_t value, int16_t low, int16_t high)
{
    return value < low ? low : value > high ? high : value;
}

/* [29C5:0004] Cut the wanted position to the limits, store it, move the
 * pointer of the driver and, when the position differs from the one last
 * handled, take the pointer off the screen and draw it again. The caller
 * holds the lock.
 * ORIGINAL: mouse_last_x and mouse_last_y are not set here. */
static void mouse_update(int16_t x, int16_t y)
{
    mouse_x = clip(x, mouse_left, mouse_right);
    mouse_y = clip(y, mouse_top, mouse_bottom);
    if (mouse_present) machine_mouse_position(mouse_x, mouse_y);
    if (mouse_last_x != mouse_x || mouse_last_y != mouse_y) {
        page_window_restore(mouse_record);
        mouse_hide_unlocked();
        mouse_show_unlocked();
        page_window_save();
    }
}

/* [29C5:007D] Put the pointer at x, y. */
void mouse_absolute(int16_t x, int16_t y)
{
    while (mouse_lock != 0) host_service();
    ++mouse_lock;
    mouse_update(x, y);
    --mouse_lock;
}

/* [29C5:009E] Move the pointer by dx, dy; the sum wraps at 16 bits before
 * it is cut to the limits. Nothing in the program calls it. */
void mouse_relative(int16_t dx, int16_t dy)
{
    while (mouse_lock != 0) host_service();
    ++mouse_lock;
    mouse_update((int16_t)(mouse_x + dx), (int16_t)(mouse_y + dy));
    --mouse_lock;
}
