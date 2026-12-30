/* A one-line text editor with a blinking cursor, in a screen window.
 *
 * Overlay segment 3327 (directory row 213), 0000..036B. One original
 * source file; the names are assigned, not historical.
 *
 * Main data
 *   edit_deadline  [DS:2840] clock tick at which the cursor changes again
 *   edit_cursor    [DS:2844] nonzero while the cursor is shown
 *
 * edit_run edits a string and calls edit_cursor_draw to blink, move and
 * erase the cursor.
 *
 * Build: bcc -ml -y. */
#include "dune2.h"

typedef int(far *EditIdle)(void);
typedef void far *EditList;
/* Order of first declaration, which is the order of the entries in the
 * overlay's stub segment. */
int far edit_run(char far *text, int limit, int window, EditList nodes,
                 EditIdle idle, int options);
void far edit_cursor_draw(int column, int blink);

unsigned long edit_deadline = 0; /* [DS:2840] */
int edit_cursor = 1;             /* [DS:2844] */

/* Bit of the options of edit_run: clear the window before editing. */
#define EDIT_CLEAR 4

#include "g_widget.h"
#include "g_menus.h"
#include "e_data.h"
#include "e_video.h"
#include "e_text.h"
#include "e_input.h"
#include "e_time.h"

/* [3327:0000] Let the player edit a string on the top row of a window.
 * Characters are appended at and removed from the end.
 *
 *   text     the string; it is changed in place
 *   limit    the most characters that typing can reach
 *   window   number of the screen window, current during the edit
 *   nodes    widget list polled for input
 *   idle     called in every round, may be null; a nonzero result ends
 *            the edit
 *   options  EDIT_CLEAR; bit 0001h sets that bit too
 *   returns  6Eh (Esc; the string is emptied), 2Bh (Enter), the
 *            WIDGET_EVENT result of a widget, or the result of idle
 *
 * The text is also held to the width of the window less a W and one
 * pixel: the string handed in is cut after the character that reaches
 * that width, and a typed character that would reach it is refused. A
 * space cannot be typed first.
 *
 * ORIGINAL: the limit is not applied to the string handed in.
 * ORIGINAL: the string and each typed character are passed to
 * text_format_draw as a format, so a % in them is read as one.
 * ORIGINAL: the input flags 0002h and 2000h are not restored but cleared
 * and set at the end. */
int far edit_run(char far *text, int limit, int window, EditList nodes,
                 EditIdle idle, int options)
{
    int key;
    char far *end;
    int previous, extent, width, result = 0, done, page, x;
    int pixels, length;
    /* While typing: the cursor keys keep their own numbers and do not
     * count as keys of the keypad (0002h), and Enter and space do not act
     * as the left mouse button (2000h). */
    input_flags_add(INPUT_ENHANCED_KEYS);
    input_flags_remove(INPUT_ENTER_CLICKS);

    /* Cut the string to the width of the window and show it. */
    page = page_select(PAGE_SCREEN);
    previous = window_select(window);
    x = window_x << 3;
    extent = (window_width << 3) - (character_width('W') + 1);
    end = text;
    length = pixels = 0;
    while (pixels < extent && *end) {
        pixels += character_width(*end++);
        length++;
    }
    *end = 0;
    if (options & 1) options |= EDIT_CLEAR;
    mouse_hide();
    if (options & EDIT_CLEAR) window_clear();
    text_format_draw(text, x, window_y, window_ink, window_paper, 0);
    edit_cursor_draw(x + pixels, 1);
    mouse_show();

    /* Take a key, a click or an answer of idle in each round. */
    done = 0;
    while (!done) {
        if (idle) {
            /* EXACT: assigned in a statement of its own. */
            result = idle();
            if (result) {
                done = 1;
                continue;
            }
        }
        key = ui_list_poll(nodes);
        edit_cursor_draw(x + pixels, 1);
        if (key & WIDGET_EVENT) {
            done = 1;
            result = key;
            continue;
        }
        switch (key) {
        case 0: break;
        case KEY_ESCAPE: /* Esc */
            done = 1;
            *text = 0;
            result = KEY_ESCAPE;
            break;
        case KEY_ENTER: /* Enter */
            done = 1;
            result = KEY_ENTER;
            break;
        case KEY_BACKSPACE: /* Backspace */
            if (length) {
                end--;
                edit_cursor_draw(x + pixels, 0);
                pixels -= character_width(*end);
                edit_cursor_draw(x + pixels, 1);
                *end = 0;
                length--;
            }
            break;
        default: /* a character, if it is one that can be typed */
            key = input_translate(key) & 255;
            if ((key != ' ' || length) && key >= ' ' && key <= '~') {
                width = character_width(key);
                if (pixels + width < extent && length < limit) {
                    *end = key;
                    end[1] = 0;
                    length++;
                    mouse_hide();
                    edit_cursor_draw(x + pixels, 0);
                    /* 20h: the effect of the text, the font stays. */
                    text_format_draw(end, x + pixels, window_y, window_ink,
                                     window_paper, TEXT_SHADOW);
                    mouse_show();
                    pixels += width;
                    edit_cursor_draw(x + pixels, 1);
                    end++;
                    *end = 0;
                }
            }
            break;
        }
    }
    input_flags_remove(INPUT_ENHANCED_KEYS);
    input_flags_add(INPUT_ENTER_CLICKS);
    window_select(previous);
    page_select(page);
    return result;
}

/* [3327:02CB] Blink or erase the cursor, a block one pixel wider than a W
 * and as high as the current window.
 *
 *   column  its left edge in screen pixels
 *   blink   nonzero: change between shown and hidden every 20 ticks;
 *           zero: erase it now, so that the next call shows it at once */
void far edit_cursor_draw(int column, int blink)
{
    if (!blink) {
        edit_deadline = 0;
        edit_cursor = 1;
    }
    if (edit_deadline <= clock_ui_ticks) {
        edit_cursor = !edit_cursor;
        if (blink) edit_deadline = clock_ui_ticks + 20;
        mouse_hide();
        rectangle_fill(column, window_y, column + character_width('W'),
                       window_y + window_height - 1,
                       edit_cursor ? window_ink : window_paper);
        mouse_show();
    }
}
