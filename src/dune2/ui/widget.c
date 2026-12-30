/* Widgets: what the mouse and the keys do to a list of them, and how one
 * is drawn. A widget is a button or another click area (Widget, gui.h);
 * a list is linked through Widget.next.
 *
 * Overlay segment 32A1 (directory row 186), 0000..0A2F. One original
 * source file; the names are assigned, not historical.
 *
 * Main data
 *   Widget.flags     what the widget reacts to, and how
 *   Widget.state     low byte: selected, pressed, and both as they were
 *                    before; high byte: the button events it was last
 *                    notified of
 *   widget_head      the list of the last scan
 *   widget_capture   the widget that a mouse button or a key acts on;
 *                    the scan starts there until the buttons are up
 *   widget_buttons   which mouse buttons are held
 *
 * How the routines relate
 *   A screen or dialog calls ui_list_poll in its loop. ui_list_dispatch
 *   does the work: it turns the event into button events, updates the
 *   state of each widget, draws those whose state changed
 *   (ui_widget_draw) and calls their click routines. widglist.c builds
 *   the lists and changes single widgets.
 *
 * Build: bcc -ml -y. */

#include "dune2.h"

/* The initialized data of this file, DS:136E..1395. */
Widget far *widget_capture = 0; /* [DS:136E] */
Widget far *widget_head = 0;    /* [DS:1372] */

/* [DS:1376] Which event counts when several come together: a press before
 * a release, a release before a held button, that before an idle one.
 * The index has bit 0 for a press, 1 held, 2 release, 3 up. */
/* clang-format off */
unsigned widget_priority[16] = {
    0,                   WIDGET_LEFT_PRESS,     /* 0, 1 */
    WIDGET_LEFT_HELD,    WIDGET_LEFT_PRESS,     /* 2, 3 */
    WIDGET_LEFT_RELEASE, WIDGET_LEFT_PRESS,     /* 4, 5 */
    WIDGET_LEFT_RELEASE, WIDGET_LEFT_PRESS,     /* 6, 7 */
    WIDGET_LEFT_UP,      WIDGET_LEFT_PRESS,     /* 8, 9 */
    WIDGET_LEFT_HELD,    WIDGET_LEFT_PRESS,     /* 10, 11 */
    WIDGET_LEFT_RELEASE, WIDGET_LEFT_PRESS,     /* 12, 13 */
    WIDGET_LEFT_RELEASE, WIDGET_LEFT_PRESS      /* 14, 15 */
};
/* clang-format on */

/* [DS:76D4] The mouse buttons that are held: WIDGET_LEFT_HELD and
 * WIDGET_RIGHT_HELD. EXACT: defined in front of the declaration headers
 * (dune2.h). */
unsigned widget_buttons;

/* EXACT: the routines of this file in the order of their overlay entries;
 * the first declaration of each decides it (dune2.h). */
void far ui_widget_draw(Widget far *widget);
int far ui_list_poll_key(Widget far *list);
int far ui_list_poll(Widget far *list);
void far ui_list_mark_dirty(void);
int far ui_list_dispatch(Widget far *widget, int event);

#include "g_data.h"
#include "g_widget.h"
#include "e_data.h"
#include "e_video.h"
#include "e_text.h"
#include "e_input.h"

/* clang-format off */

/* The event given to ui_list_dispatch, 0 for none: the number of a key,
 * or with EVENT_CHARACTER the character of the key. The mouse buttons
 * have a number and a character like keys. */
#define EVENT_CHARACTER         0x8000
#define CHARACTER_MOUSE_LEFT    0xc6
#define CHARACTER_MOUSE_RIGHT   0xc7

/* Bits of Widget.state that the scan handles together. STATE_NOW moved
 * up by 3 bits is STATE_BEFORE. */
#define PRESSED_BITS    (WIDGET_STATE_PRESSED | WIDGET_STATE_DRAWN_PRESSED)
#define STATE_NOW       (WIDGET_STATE_SELECTED | WIDGET_STATE_PRESSED)
#define STATE_BEFORE    (WIDGET_STATE_WAS_SELECTED | WIDGET_STATE_WAS_PRESSED)

/* clang-format on */

/* [32A1:0000] Have the next scan draw its whole list again and forget the
 * captured widget. Nothing in the program calls it. */
void far ui_list_mark_dirty(void)
{
    ui_list_dirty = 1;
}

/* [32A1:000B] As ui_list_poll, but with the character of the key in place
 * of its number. Nothing in the program calls it.
 *
 * DEFECT: a key or button let go is not taken out of the queue
 * (input_key_poll gives 0 for it), and no later event is seen. */
int far ui_list_poll_key(Widget far *list)
{
    int key = 0;

    if (input_key_poll()) {
        key = input_event_read();
        key |= EVENT_CHARACTER;
    }
    return ui_list_dispatch(list, key);
}

/* [32A1:0039] Take the next event of the input queue, if there is one,
 * and scan a widget list with it.
 *
 *   returns  as ui_list_dispatch */
int far ui_list_poll(Widget far *list)
{
    int key = 0;

    if (input_ready()) key = input_event_raw();
    return ui_list_dispatch(list, key);
}

/* [32A1:0063] Scan a widget list: bring the state of its widgets up to
 * date with the event, the pointer and the mouse buttons, draw the ones
 * that changed and call their click routines.
 *
 *   widget   the head of the list
 *   event    a key or button event (EVENT_CHARACTER, above), 0 for none
 *   returns  WIDGET_EVENT and the number of the widget when one was
 *            clicked (the last, if several); else the event when no
 *            widget took it; else 0
 *
 * A list that is not the one of the last scan, or a list marked dirty, is
 * drawn whole first. The scan starts at the captured widget if there is
 * one, else at the head. It ends early when a click routine returns
 * nonzero, after a notified WIDGET_ENDS_SCAN widget, and at the captured
 * widget if that has WIDGET_KEEPS_CAPTURE.
 *
 * A key of a widget works like the mouse events of its flags with the
 * pointer inside: Widget.shortcut like those of the left button,
 * Widget.alternate like those of the right one, or of the left one if the
 * flags have none of the right. Only the low 7 bits of the keys are
 * compared.
 *
 * ORIGINAL: the events a key stands for replace the state of the mouse
 * buttons for the rest of the scan, not only for the widget with that key.
 * ORIGINAL: when the captured widget has been disabled the scan still
 * starts there, so the widgets in front of it are left out once.
 * ORIGINAL: the area of a widget takes in one column and one row more
 * here than ui_widget_draw gives it.
 * DEFECT: `pressed` is not cleared for the next widget: every widget
 * after the one that set it loses WIDGET_STATE_SELECTED, and is not drawn
 * again for that. */
int far ui_list_dispatch(Widget far *widget, int event)
{
    int pressed = 0;
    int pointer_x;
    int pointer_y;
    unsigned mask;
    int key;
    int result;
    unsigned buttons;
    int inside;

    if (!widget) return event & 0x7fff;

    /* A new or changed list: start afresh and draw all of it. */
    if (widget != widget_head || ui_list_dirty) {
        widget_capture = 0;
        widget_buttons = 0;
        if (input_key_down(KEY_MOUSE_LEFT)) widget_buttons |= WIDGET_LEFT_HELD;
        if (input_key_down(KEY_MOUSE_RIGHT))
            widget_buttons |= WIDGET_RIGHT_HELD;
        widget_head = widget;
        ui_list_dirty = 0;
        while (widget) {
            ui_widget_draw(widget);
            widget = widget->next;
        }
    }

    /* Work out the button events, and the pointer at that moment. */
    pointer_x = mouse_x;
    pointer_y = mouse_y;
    buttons = 0;
    if (!mouse_disabled) {
        int edge = 0;

        key = event & 0xff;
        if (event < 0) {
            if (key == CHARACTER_MOUSE_RIGHT) edge = WIDGET_RIGHT_PRESS;
            if (key == CHARACTER_MOUSE_LEFT) edge = WIDGET_LEFT_PRESS;
        } else {
            if (key == KEY_MOUSE_RIGHT) edge = WIDGET_RIGHT_PRESS;
            if (key == KEY_MOUSE_LEFT) edge = WIDGET_LEFT_PRESS;
        }
        if (event & KEY_RELEASED) edge <<= 2; /* press to release */
        buttons |= edge;
        if (edge) {
            pointer_x = mouse_click_x;
            pointer_y = mouse_click_y;
        }
        /* A press starts the held state, a release ends it. A button that
         * is not held is up. */
        widget_buttons &= ~((edge & WIDGET_RELEASE) >> 1);
        widget_buttons |= (edge & WIDGET_PRESS) << 1;
        buttons |= widget_buttons;
        buttons |= (widget_buttons << 2) ^ WIDGET_UP;
    }

    widget = widget_head;
    if (widget_capture) widget = widget_capture;
    if (widget_capture && (widget_capture->flags & WIDGET_DISABLED))
        widget_capture = 0;
    result = 0;

    while (widget) {
        if (!(widget->flags & WIDGET_DISABLED)) {
            int left;
            int top;
            int notify;
            int active;

            /* Keep the state it has, to see a change below. */
            widget->state &= ~STATE_BEFORE;
            widget->state |= (widget->state & STATE_NOW) << 3;

            /* Its place on the screen. A negative x or y counts from the
             * right or lower edge of its window. */
            left = widget->x;
            if (left < 0) left += screen_windows[widget->parent].width << 3;
            left += screen_windows[widget->parent].x << 3;
            top = widget->y;
            if (top < 0) top += screen_windows[widget->parent].height;
            top += screen_windows[widget->parent].y;

            /* Is the pointer on it? */
            if (pointer_x < left || pointer_y < top ||
                left + widget->width < pointer_x ||
                top + widget->height < pointer_y)
                inside = 0;
            else
                inside = 1;

            /* One of its keys counts as its mouse events, with the pointer
             * on it, and is then used up. */
            widget->state &= ~WIDGET_STATE_BY_KEY;
            key = event & 0x7f;
            if (key) {
                if ((widget->shortcut & 0x7f) == key) {
                    buttons = widget->flags & WIDGET_LEFT;
                    inside = 1;
                    widget->state |= WIDGET_STATE_BY_KEY;
                    event = 0;
                    widget_capture = widget;
                } else if ((widget->alternate & 0x7f) == key) {
                    buttons = widget->flags & WIDGET_RIGHT;
                    if (!buttons) buttons = widget->flags & WIDGET_LEFT;
                    inside = 1;
                    widget->state |= WIDGET_STATE_BY_KEY;
                    event = 0;
                    widget_capture = widget;
                }
            }

            /* The look of a widget under the pointer. */
            notify = 0;
            if (!inside) widget->state &= ~PRESSED_BITS;
            if ((buttons & (WIDGET_PRESS | WIDGET_HELD)) &&
                (widget->flags & WIDGET_SHOWS_PRESS) && inside &&
                (widget == widget_capture || !widget_capture)) {
                widget->state |= PRESSED_BITS;
                if (!widget_capture) widget_capture = widget;
            } else if ((buttons & WIDGET_UP) &&
                       !(widget->flags & WIDGET_SHOWS_PRESS) && inside) {
                widget->state |= PRESSED_BITS;
            } else {
                widget->state &= ~PRESSED_BITS;
            }

            /* May it be notified? A captured widget that keeps the
             * capture shuts out the others and needs no pointer. */
            active = 0; /* EXACT: set again on each path */
            if (!widget_capture)
                active = inside;
            else if (widget_capture->flags & WIDGET_KEEPS_CAPTURE)
                active = widget_capture == widget;
            else
                active = inside;

            if (active) {
                if ((buttons & WIDGET_PRESS) && inside && !widget_capture) {
                    event = 0;
                    widget_capture = widget;
                }
                /* An event it reacts to. A press or a release is a click
                 * and gives the result of the scan. */
                if ((widget->flags & buttons) &&
                    (inside || !(widget->flags & WIDGET_CLICKS_ONLY))) {
                    /* Join the events of both buttons in four bits. */
                    mask = buttons & widget->flags;
                    mask = (mask & WIDGET_LEFT) | ((mask & WIDGET_RIGHT) >> 4);
                    mask >>= 8;
                    switch (widget_priority[mask]) {
                    default:
                    case WIDGET_LEFT_PRESS:
                        widget->state ^= WIDGET_STATE_SELECTED;
                        result = widget->id | WIDGET_EVENT;
                        notify = 1;
                        if (widget->flags & WIDGET_SHOWS_PRESS) {
                            /* EXACT: two statements, here and below. */
                            widget->state |= WIDGET_STATE_DRAWN_PRESSED;
                            widget->state |= WIDGET_STATE_PRESSED;
                        }
                        widget_capture = widget;
                        break;
                    case WIDGET_LEFT_RELEASE:
                        /* With WIDGET_CLICKS_ONLY the press must have
                         * been on this widget too. */
                        if (((widget->flags & WIDGET_CLICKS_ONLY) &&
                             widget_capture == widget) ||
                            !(widget->flags & WIDGET_CLICKS_ONLY)) {
                            widget->state ^= WIDGET_STATE_SELECTED;
                            result = widget->id | WIDGET_EVENT;
                            notify = 1;
                        }
                        if (!(widget->flags & WIDGET_SHOWS_PRESS)) {
                            widget->state &= ~WIDGET_STATE_DRAWN_PRESSED;
                            widget->state &= ~WIDGET_STATE_PRESSED;
                        }
                        break;
                    case WIDGET_LEFT_UP: /* the mere pointer */
                        if (!(widget->flags & WIDGET_SHOWS_PRESS)) {
                            widget->state |= WIDGET_STATE_DRAWN_PRESSED;
                            widget->state |= WIDGET_STATE_PRESSED;
                        }
                        if (!(widget->flags & WIDGET_CLICKS_ONLY)) notify = 1;
                        break;
                    case WIDGET_LEFT_HELD:
                        if (widget->flags & WIDGET_SHOWS_PRESS) {
                            widget->state |= WIDGET_STATE_DRAWN_PRESSED;
                            widget->state |= WIDGET_STATE_PRESSED;
                        }
                        if (!(widget->flags & WIDGET_CLICKS_ONLY)) notify = 1;
                        break;
                    }
                }
            }

            /* A widget that looks pressed under the mere pointer is also
             * selected while a button is held, only for the drawing. */
            if ((buttons & WIDGET_HELD) && inside) {
                widget->state |= PRESSED_BITS;
                if (!(widget->flags & WIDGET_SHOWS_PRESS) &&
                    !(widget->state & WIDGET_STATE_SELECTED)) {
                    pressed = 1;
                    widget->state |= WIDGET_STATE_SELECTED;
                }
            }
            if ((buttons & WIDGET_UP) == WIDGET_UP) { /* no button held */
                widget_capture = 0;
                if (!inside || (widget->flags & WIDGET_SHOWS_PRESS))
                    widget->state &= ~PRESSED_BITS;
            }
            if (!inside && widget == widget_capture &&
                !(widget->flags & WIDGET_KEEPS_CAPTURE))
                widget_capture = 0;

            /* Draw it if its look has changed, then call its routine. */
            if ((widget->state & STATE_BEFORE) !=
                (widget->state & STATE_NOW) << 3)
                ui_widget_draw(widget);
            if (pressed) widget->state &= ~WIDGET_STATE_SELECTED;

            if (notify) {
                widget->state &= 0xff;
                widget->state |= buttons;
                if (widget->click && widget->click(widget)) break;
                if (widget->flags & WIDGET_ENDS_SCAN) break;
            }
            if (widget_capture == widget &&
                (widget->flags & WIDGET_KEEPS_CAPTURE))
                break;
        }
        widget = widget->next;
    }

    if (!result) result = event & 0x7fff;
    return result;
}

/* [32A1:0729] Draw a widget in its present state: pressed, selected or
 * normal, each with its own image, colours and way of drawing. A disabled
 * widget is drawn stippled if it has WIDGET_STIPPLED, else not at all.
 * When the screen page is selected the pointer is hidden meanwhile; a
 * draw routine of a widget has to see to that itself. */
void far ui_widget_draw(Widget far *widget)
{
    void far *data;
    int rel_x;
    int right;
    int rel_y;
    int bottom;
    int mode;
    int fg;
    int bg;
    int x;
    int y;

    if (!widget) return;
    if (widget->flags & WIDGET_DISABLED) {
        if (widget->flags & WIDGET_STIPPLED)
            ui_widget_draw_stippled(widget, widget_stipple_color);
        return;
    }

    /* The image, colours and way of drawing for its state. */
    switch (widget->state &
            (WIDGET_STATE_SELECTED | WIDGET_STATE_DRAWN_PRESSED)) {
    case WIDGET_STATE_DRAWN_PRESSED:
    case WIDGET_STATE_SELECTED | WIDGET_STATE_DRAWN_PRESSED:
        mode = widget->pressed;
        data = widget->image[2];
        fg = widget->pressed_ink;
        bg = widget->pressed_paper;
        break;
    case WIDGET_STATE_SELECTED:
        mode = widget->selected;
        data = widget->image[1];
        fg = widget->selected_ink;
        bg = widget->selected_paper;
        break;
    default:
        mode = widget->normal;
        data = widget->image[0];
        fg = widget->ink;
        bg = widget->paper;
        break;
    }

    /* rel_x and rel_y count from the corner of the window, x, y, right and
     * bottom from that of the screen. */
    x = widget->x;
    if (x < 0) x += screen_windows[widget->parent].width << 3;
    rel_x = x;
    x += screen_windows[widget->parent].x << 3;
    right = x + widget->width - 1;
    y = widget->y;
    if (y < 0) y += screen_windows[widget->parent].height;
    rel_y = y;
    y += screen_windows[widget->parent].y;
    bottom = y + widget->height - 1;

    /* Draw it. */
    switch (mode) {
    case WIDGET_DRAW_SPRITE:
        if (!page_selected) mouse_hide_in_area(x, y, right, bottom);
        raster_draw(page_selected, data, rel_x, rel_y, widget->parent,
                    DRAW_IN_WINDOW);
        if (!page_selected) mouse_show_from_area();
        break;
    case WIDGET_DRAW_TEXT:
        if (!page_selected) mouse_hide_in_area(x, y, right, bottom);
        text_draw_backend(data, x, y, fg, bg);
        if (!page_selected) mouse_show_from_area();
        break;
    case WIDGET_DRAW_ROUTINE:
        if (data) ((void(far *)(Widget far *))data)(widget);
        break;
    case WIDGET_DRAW_BORDER:
        if (!page_selected) mouse_hide_in_area(x, y, right, bottom);
        /* EXACT: right and bottom are worked out again, here and below. */
        border_draw(x, y, x + widget->width - 1, y + widget->height - 1, fg);
        if (!page_selected) mouse_show_from_area();
        break;
    case WIDGET_DRAW_XOR:
        if (!page_selected) mouse_hide_in_area(x, y, right, bottom);
        rectangle_xor(x, y, x + widget->width - 1, y + widget->height - 1, fg);
        if (!page_selected) mouse_show_from_area();
        break;
    case WIDGET_DRAW_TILE:
        if (!page_selected) mouse_hide_in_area(x, y, right, bottom);
        /* DEFECT: the routine behind tile_draw reads a fourth argument,
         * the house; it gets the word that lies above these three on the
         * stack. original-defects-notes.txt. */
        ((void(far *)(int, int, int))tile_draw)((int)data, x >> 3, y);
        if (!page_selected) mouse_show_from_area();
        break;
    default: break; /* EXACT */
    }
}
