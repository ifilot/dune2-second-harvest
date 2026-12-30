/* The limits of the pointer's movement.
 *
 * Replaces src/dune2/engine/input/mouselim.asm (segment 296E, row 89). */
#include "mouse.h"

static int16_t clamp(int16_t value, int16_t limit)
{
    return value < 0 ? 0 : value > limit ? limit : value;
}

/* [296E:0002] Set the rectangle the pointer may move in: the corners are
 * put in order and cut to the screen, kept in mouse_left, _right, _top and
 * _bottom and, with a mouse, given to the driver. */
void mouse_limits(int16_t x1, int16_t y1, int16_t x2, int16_t y2)
{
    mouse_left = clamp(x1 <= x2 ? x1 : x2, 319);
    mouse_right = clamp(x1 <= x2 ? x2 : x1, 319);
    mouse_top = clamp(y1 <= y2 ? y1 : y2, 199);
    mouse_bottom = clamp(y1 <= y2 ? y2 : y1, 199);
    if (mouse_present)
        machine_mouse_limits(mouse_left, mouse_top, mouse_right, mouse_bottom);
}
