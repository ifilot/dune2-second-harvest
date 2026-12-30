/* Menu lists: a column of text rows chosen with the keyboard or the
 * mouse.
 *
 * Overlay segment 32E5 (directory row 201), 0000..0547. One original
 * source file; the names are assigned, not historical.
 *
 * Main data
 *   menu_lists  MenuList records (gui.h): place in the current window,
 *               size, inks and the row of the cursor
 *   menu_hover  [DS:2052] the pointer moves the cursor
 *   menu_gap    [DS:7762] extra pixels between two rows
 *   menu_key    [DS:7764] a key the list did not use, or the letter
 *               that chose an item
 *
 * A list shows the items whose bits are set in a mask of 32, so a row
 * number and an item number differ; menu_index converts. MenuList.selected
 * holds a row, the routines answer with an item.
 *
 * How the routines relate
 *   menu_draw paints a list once; menu_poll is then called until it
 *   returns an item; it shows the choice with menu_flash.
 *
 * Build: bcc -ml -y -i64. */

#include <ctype.h>
#include "dune2.h"

typedef unsigned long Mask;

int menu_hover = 1; /* [DS:2052] pointer moves the cursor */
/* EXACT: in this order; the compiler lays out uninitialized variables in
 * the reverse order of their declaration. */
int menu_key; /* [DS:7764] key left for the caller */
int menu_gap; /* [DS:7762] set by the last draw */

/* The public routines of this file, in the order in which the compiler
 * must see them first: the overlay's stub table follows it. Keep above
 * the declaration headers. */
int far menu_inside(int x, int y, int left, int top, int right, int bottom);
void far menu_draw(int id, Text far *labels, Mask mask, register int shift,
                   int gap);
int far menu_poll(int id, Text far *labels, long unused, Mask mask, int shift);

#include "g_data.h"
#include "g_widget.h"
#include "g_menus.h"
#include "e_data.h"
#include "e_input.h"
#include "e_time.h"

/* [32E5:0000] The item number that stands in a visible row.
 *
 *   mask   which items are shown; bit item + shift stands for an item,
 *          all bits set shows every item
 *   shift  first bit of the mask that belongs to the list
 *
 * ORIGINAL: the mask must have a bit set for every visible row; nothing
 * ends the search otherwise. */
static int far menu_index(int row, Mask mask, int shift)
{
    int item;
    if (mask == ~0UL) return row;
    for (item = 0; row; item++)
        if (mask & (1UL << (item + shift))) row--;
    while (!(mask & (1UL << (item + shift))))
        item++;
    return item;
}

/* [32E5:0074] Flash a chosen row: three times in the active ink and back
 * in the normal ink, waiting 3 to 4 ticks after each (clock_wait counts
 * steps of up to 2 ticks). */
static void far menu_flash(Text text, int x, int y, int normal, int active,
                           int paper)
{
    int i;
    for (i = 0; i < 3; i++) {
        mouse_hide();
        text_format_draw(text, x, y, active, paper,
                         TEXT_FONT_DEFAULT | TEXT_SHADOW);
        clock_wait(2);
        text_format_draw(text, x, y, normal, paper,
                         TEXT_FONT_DEFAULT | TEXT_SHADOW);
        mouse_show();
        clock_wait(2);
    }
}

/* [32E5:00E0] Is the point in the rectangle? All four edges belong to it.
 * Returns 1 or 0. */
int far menu_inside(int x, int y, int left, int top, int right, int bottom)
{
    return x >= left && x <= right && y >= top && y <= bottom;
}

/* [32E5:0108] Paint all rows of a list and empty the input queue.
 *
 *   labels  text of each item
 *   gap     extra pixels between rows, kept for menu_poll
 *
 * The cursor row is shown in the active ink if the pointer can move the
 * cursor or there is no mouse. */
void far menu_draw(int id, Text far *labels, Mask mask, int shift, int gap)
{
    MenuList far *list;
    int top, x, item, selected, rows, y;
    int row;

    list = &menu_lists[id];
    top = window_y + list->y;
    x = (window_x + list->x) << 3;
    selected = menu_index(list->selected, mask, shift);
    rows = list->rows;
    mouse_hide();
    for (row = 0; row < rows; row++) {
        item = menu_index(row, mask, shift);
        y = top + font_height * row + row * gap;
        /* EXACT: the record is read as an array of int here; [5] is
         * ink, [6] is active_ink. 22h: font 2 with effect 20h. */
        text_format_draw(
            labels[item], x, y,
            ((int far *)
                 list)[item == selected && (menu_hover || mouse_disabled) ? 6
                                                                          : 5],
            0, TEXT_FONT_DEFAULT | TEXT_SHADOW);
    }
    menu_gap = gap;
    mouse_show();
    input_queue_reset();
}

/* [32E5:0200] Take one input event, if there is one, and move or confirm
 * the cursor.
 *
 *   unused   not read
 *   returns  the chosen item, after flashing it, or -1
 *
 * The pointer over the list moves the cursor. Keys: keypad 8 and 2 move by
 * one row and wrap; keypad 7 and 9 go to the first row, keypad 1 and 3 to
 * the last; Enter, space, keypad 5 or a click on the list choose the row;
 * the first letter of an item chooses it. Every key that neither moves
 * nor chooses a row, also a letter that chooses an item, and a click
 * outside the list are left in menu_key.
 *
 * DEFECT: the pointer area starts menu_gap / 2 above the first row, and
 * its left edge and width count font_width pixels for each column of
 * MenuList.x and .columns, while the text is placed at 8 pixels each.
 * ORIGINAL: the release of a letter key chooses an item too, because the
 * comparison of first letters drops the release bit. This shows only
 * while input is recorded: otherwise releases are not queued
 * (INPUT_RELEASES, keyboard.asm). */
int far menu_poll(int id, Text far *labels, long unused, Mask mask, int shift)
{
    int last, result, key, base, x, left, right, top, bottom, py, y, step,
        half;
    int normal, active, old;
    MenuList far *list;
    int current, item;

    /* The list, the row of the cursor and the place of the rows. */
    list = &menu_lists[id];
    last = list->rows - 1;
    current = old = list->selected % (last + 1);
    result = -1;
    step = font_height + menu_gap;
    half = menu_gap >> 1;
    base = window_y + list->y;
    x = (window_x + list->x) << 3;
    normal = list->ink;
    active = list->active_ink;
    key = 0;
    menu_key = 0;
    /* The key number with the release bit, 800h, KEY_RELEASED. */
    if (input_ready()) key = input_event_raw() & 0x8ff;
    /* The pointer over the list moves the cursor there. */
    left = (window_x << 3) + font_width * list->x;
    top = window_y + list->y - half;
    right = left + font_width * list->columns - 1;
    bottom = top + list->rows * step - 1;
    if (!mouse_disabled) {
        py = mouse_y;
        if (menu_inside(mouse_x, py, left, top, right, bottom) && menu_hover)
            current = (py - top) / step;
    }
    /* What the key does. */
    switch (key) {
    case KEY_PAD_8: /* keypad 8 */
        current--;
        if (current < 0) current = last;
        break;
    case KEY_PAD_2: /* keypad 2 */
        current++;
        if (current > last) current = 0;
        break;
    case KEY_PAD_7:                        /* keypad 7 */
    case KEY_PAD_9: current = 0; break;    /* keypad 9 */
    case KEY_PAD_1:                        /* keypad 1 */
    case KEY_PAD_3: current = last; break; /* keypad 3 */
    case KEY_MOUSE_LEFT:                        /* left mouse button */
    case KEY_MOUSE_RIGHT:                        /* right mouse button */
        if (menu_inside(mouse_click_x, mouse_click_y, left, top, right,
                        bottom))
            current = (mouse_click_y - top) / step;
        else {
            menu_key = key;
            break;
        }
        /* a click on the list: on to the choice */
    case KEY_ENTER:                          /* Enter */
    case KEY_SPACE:                          /* space */
    case KEY_PAD_5: result = current; break; /* keypad 5 */
    default: /* the first letter of an item */
        for (item = 0; list->rows > item; item++) {
            if (toupper(*labels[menu_index(item, mask, shift)]) ==
                toupper(input_translate(key & 255))) {
                current = result = item;
                break;
            }
        }
        menu_key = key;
        break;
    }
    /* Move the cursor on the screen, and flash a chosen row. */
    if (current != old) {
        mouse_hide();
        item = menu_index(old, mask, shift);
        y = base + old * step;
        text_format_draw(labels[item], x, y, normal, 0,
                         TEXT_FONT_DEFAULT | TEXT_SHADOW);
        item = menu_index(current, mask, shift);
        y = base + current * step;
        text_format_draw(labels[item], x, y, active, 0,
                         TEXT_FONT_DEFAULT | TEXT_SHADOW);
        mouse_show();
    }
    if (result != -1) {
        item = menu_index(result, mask, shift);
        mouse_hide();
        y = base + current * step;
        menu_flash(labels[item], x, y, normal, active, 0);
        mouse_show();
        result = item;
    }
    list->selected = current;
    return result;
}
