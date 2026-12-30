/* Scroll bars: a track with a thumb that can be dragged, and the arrow
 * buttons that move it by one.
 *
 * Overlay segment 3320 (directory row 212), 0000..0A14. One original
 * source file; the names are assigned, not historical. The file has no
 * data of its own.
 *
 * Main data
 *   Scroll  22 bytes, the state of one bar: what it shows (total, page,
 *           position, in entries of a list) and where the thumb is
 *           (size, pixel). The track widget and the arrow widgets point
 *           to the same block through Widget.data.
 *
 * How the routines relate
 *   scroll_create makes the track and its state, scroll_arrow an arrow
 *   for it. scroll_set and scroll_get are the interface of the owner.
 *   scroll_press (click of the track) and scroll_up and scroll_down
 *   (click of an arrow) change the position; scroll_move does the steps.
 *   scroll_size, scroll_to_pixel and scroll_from_pixel convert between
 *   entries and pixels; scroll_draw shows the bar and calls the owner's
 *   change routine.
 *
 * Build: bcc -ml. */
#include "dune2.h"

typedef struct Scroll far *Bar;
typedef int(far *Action)(Widget far *);
struct Scroll {
    Widget far *control; /* the track widget */
    int size;            /* length of the thumb in pixels */
    int pixel;           /* start of the thumb inside the border */
    int total;           /* entries of the list */
    int page;            /* entries visible at once */
    int position;        /* first visible entry */
    Byte dragging;       /* the thumb was taken with the mouse */
    Byte dirty;          /* the thumb changed; cleared by a draw */
    int offset;          /* pointer minus thumb start while dragging */
    Action changed;      /* called after every draw, may be null */
};

/* Order of first declaration, which is the order of the entries in the
 * overlay's stub segment. */
Widget far *far scroll_arrow(int id, int parent, int x, int y, Bytes normal,
                             Bytes down, Widget far *track, int forward);
Widget far *far scroll_create(int id, int parent, int x, int y, int width,
                              int height, Action changed);
void far scroll_draw(Widget far *w);
void far scroll_free_arrow(Widget far *w);
void far scroll_free(Widget far *w);
int far scroll_up(Widget far *w);
int far scroll_down(Widget far *w);
int far scroll_press(Widget far *w);
int far scroll_get(Widget far *w);
int far scroll_set(Widget far *w, int total, int page, int position);
void far scroll_move(Bar b, int change);
int far scroll_from_pixel(Bar b);
int far scroll_size(Bar b);
int far scroll_to_pixel(Bar b);

/* The room for the thumb: the longer side without the border. */
#define TRACK(w) (((w)->width > (w)->height ? (w)->width : (w)->height) - 2)

/* Set x and y to the screen position of a widget of the window `parent`.
 * A negative coordinate counts from the right or bottom edge. */
/* clang-format off */
#define ORIGIN(w)                                                             \
    x = screen_windows[parent].x << 3;                                        \
    if ((w)->x < 0) x += screen_windows[parent].width << 3;                   \
    x += (w)->x;                                                              \
    y = screen_windows[parent].y;                                             \
    if ((w)->y < 0) y += screen_windows[parent].height;                       \
    y += (w)->y
/* clang-format on */


#include "g_data.h"
#include "g_widget.h"
#include "e_data.h"
#include "e_video.h"
#include "e_memory.h"
#include "e_input.h"

/* [3320:0000] Set the contents of a bar, redraw it and tell the owner.
 *
 *   total     new number of entries; 0 or less keeps the old one
 *   page      new visible number, limited to total; negative keeps it
 *   position  new first entry, limited to total - page; negative keeps it
 *   returns   the position before the call, -1 for a null widget
 *
 * ORIGINAL: the change routine is called by scroll_draw and again here,
 * so twice unless the widget is disabled. */
int far scroll_set(Widget far *w, int total, int page, int position)
{
    int old = scroll_get(w);
    Bar b;
    if (w) {
        b = w->data;
        if (total > 0) b->total = total;
        if (page >= 0) {
            /* EXACT: the result goes back into the parameter. */
            page = MINIMUM(b->total, page);
            b->page = page;
        }
        if (position >= 0) {
            /* EXACT: the parameter total holds the last position. */
            total = b->total - b->page;
            position = MINIMUM(total, position);
            b->position = position;
        }
        scroll_size(b);
        scroll_to_pixel(b);
        scroll_draw(w);
        if (b->changed) b->changed(w);
    }
    return old;
}

/* [3320:00E3] The first visible entry of a bar, -1 for a null widget.
 * The widget may be the track or one of its arrows. */
int far scroll_get(Widget far *w)
{
    Bar b;
    if (w) {
        b = w->data;
        return b->position;
    }
    return -1;
}

/* [3320:0114] Make an arrow button for a bar. It shares the state of the
 * track.
 *
 *   normal, down  its two sprites
 *   forward       nonzero: a click moves by +1, zero: by -1
 *
 * DEFECT: the width is eight times that of the sprite, so the button
 * takes clicks far to the right of its picture. */
Widget far *far scroll_arrow(int id, int parent, int x, int y, Bytes normal,
                             Bytes down, Widget far *track, int forward)
{
    Widget far *w = memory_allocate(sizeof(Widget), MEMORY_CLEAR);
    w->id = id;
    w->parent = parent;
    w->x = x;
    w->y = y;
    w->normal = WIDGET_DRAW_SPRITE;
    w->pressed = WIDGET_DRAW_SPRITE;
    w->selected = WIDGET_DRAW_SPRITE;
    w->width = sprite_width(normal) << 3;
    w->height = sprite_height(normal);
    w->flags = (WIDGET_LEFT_PRESS | WIDGET_RIGHT_PRESS | WIDGET_KEEPS_CAPTURE |
                WIDGET_CLICKS_ONLY | WIDGET_SHOWS_PRESS | WIDGET_0080);
    w->image[0] = normal;
    w->image[1] = normal;
    w->image[2] = down;
    if (forward)
        w->click = scroll_down;
    else
        w->click = scroll_up;
    w->data = track->data;
    return w;
}

/* [3320:0223] Release an arrow. The state belongs to the track. */
void far scroll_free_arrow(Widget far *w)
{
    memory_release(w);
}

/* [3320:0235] Make the track of a bar and its state, showing one entry of
 * one.
 *
 *   width, height  of the track; the longer one is the direction
 *   changed        called with the track after every draw, may be null */
Widget far *far scroll_create(int id, int parent, int x, int y, int width,
                              int height, Action changed)
{
    Widget far *w = memory_allocate(sizeof(Widget), MEMORY_CLEAR);
    Bar b;
    w->id = id;
    w->parent = parent;
    w->x = x;
    w->y = y;
    w->width = width;
    w->height = height;
    w->selected_ink = 10; /* the thumb while it is dragged */
    w->selected_paper = 12;
    w->ink = 15;   /* the thumb */
    w->paper = 12; /* the track */
    w->flags = (WIDGET_LEFT_PRESS | WIDGET_LEFT_HELD | WIDGET_LEFT_RELEASE |
                WIDGET_KEEPS_CAPTURE);
    w->state = 32; /* a bit without a name */
    w->normal = WIDGET_DRAW_ROUTINE;
    w->selected = WIDGET_DRAW_ROUTINE;
    w->image[0] = scroll_draw;
    w->image[1] = scroll_draw;
    w->click = scroll_press;
    b = memory_allocate(sizeof(struct Scroll), MEMORY_CLEAR);
    w->data = b;
    b->control = w;
    b->total = 1;
    b->page = 1;
    b->position = 0;
    b->dragging = 0;
    b->dirty = 0;
    b->changed = changed;
    scroll_size(b);
    scroll_to_pixel(b);
    return w;
}

/* [3320:039B] Release a track and the state of its bar. */
void far scroll_free(Widget far *w)
{
    if (w) {
        memory_release(w->data);
        memory_release(w);
    }
}

/* [3320:03C7] Click routine of the arrow that moves back by one. */
int far scroll_up(Widget far *w)
{
    scroll_move(w->data, -1);
    return 0;
}

/* [3320:03E7] Click routine of the arrow that moves on by one. */
int far scroll_down(Widget far *w)
{
    scroll_move(w->data, 1);
    return 0;
}

/* [3320:0407] Click routine of the track. A press on the thumb starts a
 * drag, a press before or after it moves by one page; while a button is
 * held the thumb follows the pointer; a release ends the drag.
 *
 * ORIGINAL: the pixel just past the thumb still counts as the thumb. */
int far scroll_press(Widget far *w)
{
    int parent, x, y, width, height;
    Bar b = w->data;
    int limit, pixel;
    parent = w->parent;
    ORIGIN(w);
    /* The high byte of Widget.state has the button events. */
    if (w->state & (WIDGET_LEFT_RELEASE | WIDGET_RIGHT_RELEASE)) {
        b->dragging = 0;
        scroll_draw(w);
    }
    /* A press: where on the track? */
    if (w->state & (WIDGET_LEFT_PRESS | WIDGET_RIGHT_PRESS)) {
        int point, start, end;
        b->dragging = 0;
        if (w->width > w->height) {
            point = mouse_x;
            start = x + b->pixel + 1;
        } else {
            point = mouse_y;
            start = y + b->pixel + 1;
        }
        end = start + b->size;
        if (point <= end && point >= start) {
            b->dragging = 1;
            b->offset = point - start;
        }
        if (point > end) scroll_move(b, b->page);
        if (point < start) scroll_move(b, -b->page);
    }
    /* The thumb is dragged: keep the pointer at the same place on it. */
    if ((w->state & (WIDGET_LEFT_HELD | WIDGET_RIGHT_HELD)) && b->dragging) {
        width = w->width;
        height = w->height;
        if (width > height) {
            limit = width;
            pixel = mouse_x - (b->offset + x + 1);
        } else {
            limit = height;
            pixel = mouse_y - (b->offset + y + 1);
        }
        /* The last start of the thumb. EXACT: two subtractions. */
        limit -= 2;
        limit -= b->size;
        if (pixel < 0)
            pixel = 0;
        else if (pixel > limit)
            pixel = limit;
        if (b->pixel != pixel) {
            b->pixel = pixel;
            b->dirty = 1;
        }
        scroll_from_pixel(b);
        if (b->dirty) scroll_draw(b->control);
    }
    return 0;
}

/* [3320:062C] Move by a number of entries, stay within the list and draw. */
void far scroll_move(Bar b, int change)
{
    int maximum;
    b->position += change;
    maximum = b->total - b->page;
    b->position = MINIMUM(b->position, maximum);
    b->position = MAXIMUM(b->position, 0);
    scroll_to_pixel(b);
    scroll_draw(b->control);
}

/* [3320:06A2] Draw routine of the track: the track, the thumb inside a
 * border of one pixel, then the owner's change routine. Nothing happens
 * for a disabled widget. */
void far scroll_draw(Widget far *w)
{
    int parent, width, height, left, top, right, bottom;
    Bar b;
    int x, y;
    if (!w) return;
    if (w->flags & WIDGET_DISABLED) return;
    parent = w->parent;
    b = w->data;
    width = w->width;
    height = w->height;
    ORIGIN(w);
    if (width > height) {
        left = b->pixel + 1;
        top = 1;
        right = left + b->size - 1;
        bottom = height - 2;
    } else {
        left = 1;
        top = b->pixel + 1;
        right = width - 2;
        bottom = top + b->size - 1;
    }
    /* The pointer matters only when the drawing goes to the screen. */
    if (!page_selected)
        mouse_hide_in_area(x, y, x + width - 1, y + height - 1);
    rectangle_fill(x, y, x + width - 1, y + height - 1, w->paper);
    rectangle_fill(x + left, y + top, x + right, y + bottom,
                   b->dragging ? w->selected_ink : w->ink);
    if (!page_selected) mouse_show_from_area();
    if (b->changed) b->changed(w);
    b->dirty = 0;
}

/* [3320:085F] Work out the length of the thumb: the visible part of the
 * list as a part of the track.
 *
 *   returns  the length, 0 without a track widget
 *
 * ORIGINAL: page * track is cut to 16 bits before the division. */
int far scroll_size(Bar b)
{
    int extent;
    Widget far *w;
    int result = 0;
    w = b->control;
    if (w) {
        /* EXACT: the room is kept in a local of its own. */
        extent = TRACK(w);
        result = (int)((long)b->page * extent) / b->total;
        if (b->size != result) {
            b->size = result;
            b->dirty = 1;
        }
    }
    return result;
}

/* [3320:08E6] Set the position from the place of the thumb.
 *
 *   returns  the position, -1 without a track widget
 *
 * DEFECT: when the thumb fills the track (page equal to total) the
 * division is by zero; scroll_press reaches this if that thumb is
 * dragged. The product is cut to 16 bits first. */
int far scroll_from_pixel(Bar b)
{
    Widget far *w = b->control;
    int travel;
    if (w) {
        /* EXACT: two statements. */
        travel = TRACK(w);
        travel -= b->size;
        b->position = (int)((long)b->pixel * (b->total - b->page)) / travel;
        return b->position;
    }
    return -1;
}

/* [3320:096E] Place the thumb for the position.
 *
 *   returns  the start of the thumb, -1 without a track widget
 *
 * ORIGINAL: position * travel is cut to 16 bits before the division. */
int far scroll_to_pixel(Bar b)
{
    int range;
    Widget far *w;
    int result = -1, travel;
    w = b->control;
    if (w) {
        /* EXACT: two statements. */
        travel = TRACK(w);
        travel -= b->size;
        range = b->total - b->page;
        if (range)
            result = (int)((long)b->position * travel) / range;
        else
            result = 0;
        if (b->pixel != result) {
            b->pixel = result;
            b->dirty = 1;
        }
    }
    return result;
}
