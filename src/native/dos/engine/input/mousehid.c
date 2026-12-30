/* Hiding the mouse pointer and showing it again.
 *
 * Replaces src/dune2/engine/input/mousehid.asm (segment 2999, row 91). The
 * DEFECT and ORIGINAL marks are those of that file.
 *
 * mouse_hide_unlocked and mouse_show_unlocked do the work; the four others
 * take the lock and call them between page_window_restore and
 * page_window_save of the graphics driver. The lock was needed against the
 * mouse handler, which could interrupt; here it keeps out an event that
 * arrives through host_service() while the pointer is worked on. */
#include <stddef.h>

#include "mouse.h"

enum {
    SCREEN_X_MAX = 319, SCREEN_Y_MAX = 199,
    SCREEN_COLUMNS = 40,                /* of 8 pixels */
    SCREEN_ROWS = 200
};

static void lock_take(void)
{
    while (mouse_lock != 0) host_service();
    ++mouse_lock;
}

/* [2999:0000] For callers that hold the lock or need none. When the
 * pointer is on the screen, put the saved background back; then count the
 * hide depth up. The depth does not wrap to 0. Nothing is done when the
 * services are off. */
void mouse_hide_unlocked(void)
{
    if (mouse_disabled) return;
    if (mouse_hide_depth == 0 && mouse_saved_rect[2] != 0) {
        if (mouse_backing)
            rectangle_to_page(mouse_saved_rect[0], mouse_saved_rect[1],
                              mouse_saved_rect[2],
                              (uint16_t)mouse_saved_rect[3], mouse_backing);
        mouse_saved_rect[2] = 0;
    }
    mouse_hide_depth = (int16_t)(mouse_hide_depth + 1);
    if (mouse_hide_depth == 0) mouse_hide_depth = 1;
}

/* [2999:0060] Count the hide depth down; when it reaches 0, save the
 * screen under the pointer and draw the shape on the screen page. Nothing
 * is done when the services are off or the pointer is shown.
 * ORIGINAL: the width saved is not reduced for columns left of 0. */
void mouse_show_unlocked(void)
{
    int16_t x, y, left, top, columns, rows, beyond;

    if (mouse_disabled || mouse_hide_depth == 0) return;
    mouse_hide_depth = (int16_t)(mouse_hide_depth - 1);
    if (mouse_hide_depth != 0) return;

    /* The rectangle to save: from the left top corner of the shape, cut to
     * the screen, in columns of 8 pixels. */
    columns = mouse_width_columns;
    rows = mouse_height;
    x = (int16_t)(mouse_x - mouse_hot_x);
    y = (int16_t)(mouse_y - mouse_hot_y);
    left = x < 0 ? 0 : x >> 3;
    top = y;
    if (y < 0) {
        rows = (int16_t)(rows + y);
        top = 0;
    }
    beyond = (int16_t)(left + columns - SCREEN_COLUMNS);
    if (beyond >= 0) columns = (int16_t)(columns - beyond);
    beyond = (int16_t)(top + rows - SCREEN_ROWS);
    if (beyond >= 0) rows = (int16_t)(rows - beyond);
    mouse_saved_rect[0] = left;
    mouse_saved_rect[1] = top;
    mouse_saved_rect[2] = columns;
    mouse_saved_rect[3] = rows;
    if (mouse_backing)
        rectangle_from_page(left, top, columns, (uint16_t)rows, mouse_backing);
    raster_draw(0, mouse_sprite, x, y, 0, 0);
}

static void hide_in_window(void)
{
    page_window_restore(mouse_record);
    mouse_hide_unlocked();
    page_window_save();
}

static void show_in_window(void)
{
    page_window_restore(mouse_record);
    mouse_show_unlocked();
    page_window_save();
}

/* [2999:0129] Hide the pointer once. */
void mouse_hide(void)
{
    lock_take();
    if (!mouse_disabled) hide_in_window();
    --mouse_lock;
}

/* [2999:015B] The reverse of mouse_hide. */
void mouse_show(void)
{
    lock_take();
    if (!mouse_disabled) show_in_window();
    --mouse_lock;
}

/* [2999:0189] The rectangle is about to be drawn on: hide the pointer if
 * it is, or later moves (mousedrv.c), where its shape can touch it. Each
 * call needs one mouse_show_from_area. The rectangle is first turned into
 * the positions of the pointer at which the shape reaches it.
 * ORIGINAL: x1 and y1 are cut to 0 by their sign, x2 and y2 are cut to the
 * screen as unsigned numbers, so a negative one becomes the edge.
 * DEFECT: a nested call keeps the larger left and top and the smaller
 * right and bottom, so the areas are intersected and not joined. */
void mouse_hide_in_area(int16_t x1, int16_t y1, int16_t x2, int16_t y2)
{
    int16_t from_x = (int16_t)(x1 - ((mouse_width_columns - 1) * 8 - mouse_hot_x));
    int16_t from_y = (int16_t)(y1 - (mouse_height - mouse_hot_y));
    uint16_t left = from_x < 0 ? 0 : (uint16_t)from_x;
    uint16_t top = from_y < 0 ? 0 : (uint16_t)from_y;
    uint16_t right = (uint16_t)(x2 + mouse_hot_x);
    uint16_t bottom = (uint16_t)(y2 + mouse_hot_y);
    uint8_t level;

    if (right > SCREEN_X_MAX) right = SCREEN_X_MAX;
    if (bottom > SCREEN_Y_MAX) bottom = SCREEN_Y_MAX;
    lock_take();
    if (mouse_hide_area_state == 0) {
        mouse_hide_area_left = left;
        mouse_hide_area_top = top;
        mouse_hide_area_right = right;
        mouse_hide_area_bottom = bottom;
    }
    if (left > mouse_hide_area_left) mouse_hide_area_left = left;
    if (top > mouse_hide_area_top) mouse_hide_area_top = top;
    if (right < mouse_hide_area_right) mouse_hide_area_right = right;
    if (bottom < mouse_hide_area_bottom) mouse_hide_area_bottom = bottom;

    /* Hide now when the pointer is inside and not hidden by the area yet. */
    if (!(mouse_hide_area_state & HIDE_AREA_HIDDEN) &&
        (uint16_t)mouse_x >= mouse_hide_area_left &&
        (uint16_t)mouse_x <= mouse_hide_area_right &&
        (uint16_t)mouse_y >= mouse_hide_area_top &&
        (uint16_t)mouse_y <= mouse_hide_area_bottom) {
        hide_in_window();
        mouse_hide_area_state |= HIDE_AREA_HIDDEN;
    }
    /* Count the level in the low byte; it does not wrap to 0. */
    level = (uint8_t)(mouse_hide_area_state + 1);
    if (level == 0) level = 1;
    mouse_hide_area_state =
        (uint16_t)((mouse_hide_area_state & 0xff00) | HIDE_AREA_ACTIVE | level);
    --mouse_lock;
}

/* [2999:0284] End one level of mouse_hide_in_area; with the last one the
 * area is cleared and, if it hid the pointer, the pointer is shown. */
void mouse_show_from_area(void)
{
    uint16_t state;

    lock_take();
    state = mouse_hide_area_state;
    if ((state & 0xff) != 0 && (--state & 0xff) == 0) {
        if (state & HIDE_AREA_HIDDEN) show_in_window();
        state = 0;
    }
    mouse_hide_area_state = state;
    --mouse_lock;
}
