/* The side panel and the other texts of the game screen: framed windows,
 * hints and dialogs, the credit counter, the message bar, the meter,
 * formatted text, and the full redraw of the screen.
 *
 * Resident segment 0EB1 (directory row 21), 000F..21EB. One original
 * source file; the names are assigned, not historical. The bytes
 * 0EB1:0000..000E are the end of the last routine of row 20.
 *
 * Main data
 *   screen_windows  the windows by number (gui.h). This file uses 1 for
 *                   dialogs, 4 to compose the credits and 5 where they
 *                   show, 6 for the side panel, 7 for the message bar
 *   panel_cache     what the side panel shows; it is drawn again when
 *                   that has changed
 *   credit_...      the counter on its way to the credits of the house
 *   msg_...         the message bar: a text on show and two waiting
 *   text_font_selector, text_remap_selector
 *                   the font and the edge of letters set last by
 *                   text_format_draw
 *
 * How the routines relate
 *   The main loop calls panel_draw, credit_draw and message_bar_update
 *   in every pass; each finds out for itself whether there is something
 *   to do. panel_draw asks panel_state what to show, and
 *   panel_button_text_set for the label of the build button.
 *   hint_show shows a hint through dialog_show, which breaks its text
 *   into lines with dialog_wrap and draws its frame with window_draw.
 *   screen_redraw draws everything again.
 *
 * Build: bcc -ml -y -d.
 * EXACT: the option -d is needed; it merges the equal string literals. */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "dune2.h"
#include "g_data.h"
#include "g_flow.h"
#include "g_units.h"
#include "g_struct.h"
#include "g_houses.h"
#include "g_tiles.h"
#include "g_view.h"
#include "g_widget.h"
#include "g_menus.h"
#include "g_scenes.h"
#include "g_sounds.h"
#include "e_data.h"
#include "e_video.h"
#include "e_text.h"
#include "e_memory.h"
#include "e_input.h"
#include "e_time.h"

/* What the side panel shows: the result of panel_state and
 * panel_cache.mode. */
enum {
    PANEL_UNCHANGED, /* nothing to draw */
    PANEL_EMPTY,
    PANEL_UNIT,      /* the selected unit and its orders */
    PANEL_STRUCTURE, /* the structure on the selected tile */
    PANEL_ATTACK,    /* the player picks the target of an attack, */
    PANEL_MOVE,      /* the destination of a move, */
    PANEL_HARVEST,   /* the place of a harvest */
    PANEL_PLACE,     /* or the place of a structure */
    PANEL_MISSILE    /* the player aims a missile */
};

/* A frame inside the frame of a window. */
typedef struct {
    int color; /* 1 raised, 2 sunken: a row of bevel_colors, or the
                * second one after it for the other colours */
    int inset; /* pixels from the outer frame, 0 for no inner frame */
} BevelStyle;

/* The initialized data of this file, DS:31A4..3325, stands in front of
 * the routines that use it; the string literals come last. The static
 * variables inside the routines are its uninitialized data,
 * DS:7EB2..82B7.
 * EXACT: static inside the routines; that gives their order. */

/* [DS:31A4] What a dialog covers, null while none is open. */
void far *dialog_backing = 0;

/* [DS:31A8] The colours of a frame: fill, lower and right edge, upper
 * and left edge, corners. Row 0 is flat, rows 1 and 2 are raised and
 * sunken, 3 and 4 the same in the colours 232..235. score.c exchanges
 * the whole table. */
/* clang-format off */
BevelColors bevel_colors[5] = {
    { 26,  29,  29,  29},
    { 20,  26,  16,  20},
    { 20,  16,  26,  20},
    {233, 235, 232, 233},
    {233, 232, 235, 233}
};
/* clang-format on */

/* [DS:31D0] The styles of window_draw. */
BevelStyle bevel_styles[4] = {{0, 0}, {2, 4}, {1, 1}, {2, 1}};

/* [0EB1:000F] Draw a frame with a light and a dark side.
 *
 *   index  row of bevel_colors
 *   fill   nonzero to fill the inside as well */
void far bevel_draw(register int left, register int top, int width, int height,
                    int index, int fill)
{
    BevelColors far *c;

    width--;
    height--;
    c = &bevel_colors[index];
    if (fill) rectangle_fill(left, top, left + width, top + height, c->fill);
    line_draw(left, top + height, left + width, top + height, c->lower);
    line_draw(left + width, top, left + width, top + height, c->lower);
    line_draw(left, top, left + width, top, c->upper);
    line_draw(left, top, left, top + height, c->upper);
    /* The two corners where a light and a dark edge meet. */
    pixel_write(left, top + height, c->corner);
    pixel_write(left + width, top, c->corner);
}

/* [0EB1:011E] Show a hint, once for each number: hints_shown has a bit
 * for each hint seen.
 *
 *   index    number of a text in the file MESSAGE; 0 is no hint
 *   sprite   picture beside the text, -1 for none
 *   returns  the character of the key that closed it (dialog_show); 0
 *            when no hint was shown: seen before, hints switched off,
 *            debug_mode or UI_MODE_OFF */
int far hint_show(int index, int sprite)
{
    long mask;
    register int message = index; /* EXACT: the copy */
    register int row;

    if (!debug_mode && message && game_options.hints &&
        ui_mode != UI_MODE_OFF) {
        row = message / 32;
        mask = 1L << (message % 32);
        if (!(hints_shown[row] & mask)) {
            hints_shown[row] |= mask;
            return dialog_show(text_at(message_text, message), sprite);
        }
    }
    return 0;
}

/* [0EB1:01BF] Break a text into lines, in place: the space or control
 * character at the end of each line becomes the separator.
 *
 *   width      of a line in pixels
 *   separator  the character to write: 13 for a new line, 0 to make
 *              each line a string of its own
 *   returns    the number of lines
 *
 * DEFECT: a word wider than a line is not handled. The way back stops
 * at the separator in front of the word, and the same word is taken
 * again, without end; on the first line it goes on into the memory in
 * front of the text. */
int far dialog_wrap(char far *text, int width, int separator)
{
    register int advance;
    register int lines = 0;
    if (!text) return 0;
    while (*text) {
        advance = 0;
        ++lines;
        /* v1.07: tests for the three ends of a line, not for characters
         * below a blank: a letter with an accent is negative as a char
         * and ended the line in v1.0. */
        while (advance < width && *text != separator && *text != 13 && *text)
            advance += character_width(*text++);
        if (advance >= width) /* go back to the start of the word */
            while (*text != ' ' && *text != separator && *text != 13 && *text)
                advance -= character_width(*text--);
        if (*text) *text++ = separator;
    }
    return lines;
}

/* [0EB1:0241] Show a text in window 1, with a frame, and wait for a key
 * or a mouse button.
 *
 *   format   as for printf, with its arguments after the sprite
 *   sprite   picture at the left, -1 for none
 *   returns  the character of the key, or the code that input_key_read
 *            gives for the mouse button
 *
 * The window gets the height of the text, three lines at least. Keys
 * count only after half a second (30 ticks). What the window covers is
 * kept and put back; when there is no memory for it, view_redraw_all
 * has the map drawn again.
 *
 * DEFECT: the test for 800h (a key let go) never applies, because
 * input_key_read returns no high byte.
 *
 * EXACT: the U of 5U to 16U; the plain numbers give other code. */
int far dialog_show(const char far *format, int sprite, ...)
{
    static char dialog_text[768]; /* [DS:7EB2] */
    int window, key, page;
    va_list arguments;
    register unsigned size = 0;
    register int lines;
    va_start(arguments, sprite);
    vsprintf(dialog_text, format, arguments);
    va_end(arguments);

    /* Break the text into lines and make the window high enough. */
    mouse_hide();
    page = page_select(PAGE_SCREEN);
    text_format_draw(0, 0, 0, 0, 0, TEXT_SHADOW | TEXT_FONT_DEFAULT);
    window = window_select(1);
    lines = dialog_wrap(dialog_text,
                        ((window_width - (sprite != -1 ? 7 : 2)) << 3) - 6U,
                        13);
    lines = lines > 3 ? lines : 3;
    screen_windows[1].height = font_height * lines + 18;
    window_select(1);

    /* Keep what the window will cover, if there is memory for it. */
    if (!dialog_backing) {
        size = rectangle_size(window_width, window_height);
        if (memory_largest_free() >= size)
            dialog_backing = memory_allocate(size, 0);
        else
            size = 0;
    }
    if (dialog_backing)
        rectangle_from_page(window_x, window_y, window_width, window_height,
                            dialog_backing);
    window_draw(1, 1, 1);
    /* Print the text, in the part of the window beside the picture. */
    if (sprite != -1) {
        raster_draw(page_selected, sprites[sprite], 7, 8, 1, DRAW_IN_WINDOW);
        window_geometry(1, window_x + 5, window_y + 8, window_width - 7U,
                        window_height - 16U);
    } else {
        window_geometry(1, window_x + 1, window_y + 8, window_width - 2U,
                        window_height - 16U);
    }
    window_paper = 0;
    window_cursor_x = window_cursor_row = 0;
    /* v1.07: draws the text as it is. v1.0 gave it to window_print, as
     * the format: there a character from 128 on, such as a letter with an
     * accent, stands for a packed pair, and a % for another value. */
    text_draw_backend(dialog_text, window_x << 3, window_y, window_ink,
                      window_paper);
    palette_set(palette_active);
    mouse_show();

    /* Wait half a second, then for a key. */
    clock_countdown = 30;
    while (clock_countdown)
        palette_animate();
    input_queue_reset();
    do {
        palette_animate();
        key = input_key_read();
    } while (!key || (key & KEY_RELEASED));
    input_event_helper(0x841); /* event: left mouse button let go */
    mouse_hide();
    /* Give the window its place and size again. */
    if (sprite != -1)
        window_geometry(1, window_x - 5U, window_y - 8U, window_width + 7,
                        window_height + 16);
    else
        window_geometry(1, window_x - 1, window_y - 8U, window_width + 2,
                        window_height + 16);
    if (dialog_backing)
        rectangle_to_page(window_x, window_y, window_width, window_height,
                          dialog_backing);
    window_select(window);
    if (size) {
        memory_release(dialog_backing);
        dialog_backing = 0;
    } else {
        view_redraw_all = 1;
    }
    page_select(page);
    mouse_show();
    return key;
}

/* [0EB1:0538] Draw the frame of a window and fill it.
 *
 *   number     of the window in screen_windows
 *   style      row of bevel_styles: the inner frame
 *   alternate  nonzero for the rows 3 and 4 of bevel_colors in place of
 *              1 and 2 */
void far window_draw(int number, int style, int alternate)
{
    int x, y, w, h, base, color;
    register int inset;

    x = screen_windows[number].x << 3;
    y = screen_windows[number].y;
    w = screen_windows[number].width << 3;
    h = screen_windows[number].height;
    base = alternate ? 2 : 0;
    if (!page_selected) mouse_hide_in_area(x, y, x + w, y + h);
    bevel_draw(x, y, w, h, base + 1, 1);
    color = bevel_styles[style].color;
    inset = bevel_styles[style].inset;
    if (inset)
        bevel_draw(x + inset, y + inset, w - 2 * inset, h - 2 * inset,
                   color + base, 0);
    if (!page_selected) mouse_show_from_area();
}

int credit_count = 0;     /* [DS:31E0] the amount the counter shows */
int credit_phase = 0;     /* [DS:31E2] eighths on the way to the next
                           * amount, negative when it falls */
long credit_deadline = 0; /* [DS:31E4] tick of the next step */

/* Draw the sprite of a digit in its column, ypos pixels below the top of
 * window 4. */
#define DRAW_DIGIT(ypos)                                                      \
    raster_draw(page_selected, sprites[sprite], x, (ypos), 4, DRAW_IN_WINDOW)

/* [0EB1:062E] Draw the credits of a house as a counter with rolling
 * digits, and move the counter one step towards the real amount: as many
 * eighths of a credit as a quarter of the difference, 1 to 128. A step
 * that reaches a whole amount makes a sound (EFFECT_CREDIT_UP rising,
 * EFFECT_CREDIT_DOWN falling). CREDIT_DRAW_STEP does nothing before the
 * next tick, nor when the counter stands at the real amount.
 *
 *   mode  CREDIT_DRAW_...
 *
 * The digits are composed in window 4 on PAGE_BACK and copied to window
 * 5, 40 pixels higher, of the page in use, if that is another page.
 * credit_visible gets the amount shown; level.c tests the quota of a
 * scenario against it.
 *
 * DEFECT: a counter that falls has to start on the next credit before
 * the last one counts as done. So a slow fall makes the sound twice for
 * each credit, and at the end the digits go one pixel too far and back;
 * for that tick credit_visible is 1 below the amount. */
void far credit_draw(int owner, int mode)
{
    char digit;
    int window;
    char upper[8], lower[8];
    int first, second, x, y, sprite, page;
    House far *house;
    register int delta, i;

    if (credit_deadline > clock_ui_ticks && mode == CREDIT_DRAW_STEP) return;
    credit_deadline = clock_ui_ticks + 1;
    house = house_get(owner);
    if (mode == CREDIT_DRAW_JUMP) {
        credit_visible = house->credits;
        credit_count = house->credits;
    }
    if (mode == CREDIT_DRAW_STEP && house->credits == credit_count &&
        !credit_phase)
        return;
    page = page_select(PAGE_BACK);
    window = window_select(4);

    /* The step: a quarter of the difference, in eighths of a credit. */
    delta = house->credits - credit_count;
    if (delta) {
        delta >>= 2;
        if (!delta) delta = 1;
        delta = delta > 128 ? 128 : delta;
        delta = delta < -128 ? -128 : delta;
        credit_phase += delta;
    } else {
        credit_phase = 0;
    }
    if (delta && (credit_phase > 7 || credit_phase < -7))
        driver_sequence_play(delta > 0 ? EFFECT_CREDIT_UP
                                       : EFFECT_CREDIT_DOWN);
    if (credit_phase < 0 && !credit_count) credit_phase = 0;

    /* Take the whole amounts out of the phase. When the counter falls
     * the phase stays in -8..-1: -8 is a full step to the amount below. */
    credit_count += credit_phase >> 3;
    if (credit_phase < 0) ++credit_count;
    if (credit_phase > 0) credit_phase &= 7;
    if (credit_phase < 0) credit_phase |= -8;

    /* The two amounts between which the counter stands. The digits of
     * first are drawn 8 rows above those of second. */
    first = second = credit_count;
    y = 1;
    if (credit_phase < 0) {
        --first;
        first = first < 0 ? 0 : first;
        y -= 8;
    }
    if (credit_phase > 0) ++second;

    /* Draw the two amounts, digit by digit. Equal digits stand still.
     * Sprite 12 is the background of the counter (v1.07: 5 more than in
     * v1.0, like all picture numbers from 7 on). */
    raster_draw(page_selected, sprites[12], 0, 0, 4, DRAW_IN_WINDOW);
    credit_visible = first;
    sprintf(upper, "%6d", first);
    sprintf(lower, "%6d", second);
    for (i = 0; i < 6; ++i) {
        x = i * 10 + 4;
        /* Sprite 13 is a blank, 14..23 are the digits. */
        digit = upper[i]; /* EXACT: the copy */
        if (digit == ' ')
            sprite = 13;
        else
            sprite = digit - '0' + 14;
        if (upper[i] != lower[i]) {
            DRAW_DIGIT(y - credit_phase);
            if (credit_phase) {
                digit = lower[i];
                if (digit == ' ')
                    sprite = 13;
                else
                    sprite = digit - '0' + 14;
                DRAW_DIGIT(y + 8 - credit_phase);
            }
        } else {
            DRAW_DIGIT(1);
        }
    }

    /* Show it at the top of the screen. */
    if (page != page_selected) {
        mouse_hide_in_window(5);
        page_copy_rect(window_x, window_y, window_x, window_y - 40U,
                       window_width, window_height, page_selected, page);
        mouse_show_from_window();
    }
    page_select(page);
    window_select(window);
}

/* The message bar shows one text, and two can wait. A text moves from
 * pending to next and from there to current. A priority below 0 means
 * that the place is empty. */
char msg_current[80] = "";     /* [DS:31E8] on show */
char msg_next[80] = "";        /* [DS:3238] scrolls in next */
char msg_pending[80] = "";     /* [DS:3288] comes after that */
int msg_priority = -1;         /* [DS:32D8] of the text on show: one less
                                * than it had while it waited (0
                                * stays 0), so that a later text of the
                                * same priority can take its place */
int msg_next_priority = -1;    /* [DS:32DA] */
int msg_pending_priority = -1; /* [DS:32DC] */
int msg_active = 0;            /* [DS:32DE] the bar scrolls */
long msg_deadline = 0;         /* [DS:32E0] tick of the next step, or the
                                * end of the text on show */
unsigned msg_row = 0;          /* [DS:32E4] rows left to scroll */

/* [0EB1:0964] Show a text in the message bar, when its turn comes, and
 * move the bar on.
 *
 *   format    as for printf, with its arguments after the priority;
 *             null or an empty text only moves the bar on
 *   priority  0 or more; the higher one goes first, of two equal ones the
 *             later. Or a command: MESSAGE_CLEAR empties the bar,
 *             MESSAGE_DROP_WAITING the places of the waiting texts, but
 *             not the one that scrolls in
 *
 * A text that is on show or waits already is not taken again; while the
 * bar scrolls the new text is compared with the next one only. Of the
 * waiting texts, two at most are kept.
 *
 * Rows 0..23 of PAGE_BACK hold the next text above the current one;
 * window 7 shows 14 rows of them, from row 10 up to row 0 while the bar
 * scrolls. A text stays for 900 ticks, or until one waits whose priority
 * is above msg_priority.
 *
 * DEFECT: a text that comes in while the bar scrolls gets no colour of
 * its own: msg_pending_color keeps what it had, which can be 0, and
 * pixels of colour 0 are not drawn. The formatted text is not checked
 * against the 80 bytes of its buffer. */
void far message_bar_update(const char far *format, int priority, ...)
{
    int page, window;
    unsigned height;
    va_list ap;
    char text[80];
    /* [DS:81B2] The colours of the three texts. */
    static unsigned msg_color, msg_next_color, msg_pending_color;
    va_start(ap, priority);
    text[0] = 0;
    if (format) vsprintf(text, format, ap);
    va_end(ap);

    /* The two commands. */
    if (priority == MESSAGE_CLEAR) {
        msg_priority = msg_next_priority = msg_pending_priority = -1;
        msg_current[0] = msg_next[0] = msg_pending[0] = 0;
        msg_active = 0;
        msg_deadline = 0;
        return;
    }
    if (priority == MESSAGE_DROP_WAITING) {
        if (msg_active) {
            msg_pending_priority = -1;
            msg_pending[0] = 0;
        } else {
            msg_next_priority = msg_pending_priority = -1;
            msg_next[0] = msg_pending[0] = 0;
        }
    }

    /* While the bar scrolls: the new text can only wait as the last one. */
    if (msg_active) {
        if (text[0] && stricmp(text, msg_next) &&
            priority >= msg_pending_priority) {
            strcpy(msg_pending, text);
            msg_pending_priority = priority;
        }
        if (msg_deadline > clock_ui_ticks) return;
        /* Compose the two texts anew if the back page lost them. */
        window = window_select(7);
        if (message_bar_redraw) {
            page = page_select(PAGE_BACK);
            rectangle_fill(0, 0, 319, 23, window_paper);
            text_format_draw(msg_next, window_x << 3, 2, msg_next_color, 0,
                             TEXT_PLAIN | TEXT_FONT_DEFAULT);
            text_format_draw(msg_current, window_x << 3, 13, msg_color, 0,
                             TEXT_PLAIN | TEXT_FONT_DEFAULT);
            message_bar_redraw = 0;
            page_select(page);
        }
        /* Show the next step. */
        mouse_hide_in_window(7);
        height = msg_row + window_height > 24 ? 24 - msg_row : window_height;
        page_copy_rect(window_x, msg_row, window_x, window_y, window_width,
                       height, PAGE_BACK, PAGE_SCREEN);
        mouse_show_from_window();
        window_select(window);
        if (msg_row) {
            /* One row further, at once if a more important text waits. */
            if (msg_pending_priority <= msg_next_priority)
                msg_deadline = clock_ui_ticks + 1;
            msg_row--;
        } else {
            /* The next text is in place: every text moves up by one. */
            strcpy(msg_current, msg_next);
            msg_color = msg_next_color;
            msg_priority = msg_next_priority ? msg_next_priority - 1 : 0;
            strcpy(msg_next, msg_pending);
            msg_next_priority = msg_pending_priority;
            msg_next_color = msg_pending_color;
            msg_pending[0] = 0;
            msg_pending_priority = -1;
            message_bar_redraw = 1;
            if (msg_next_priority > msg_priority)
                msg_deadline = clock_ui_ticks + 1;
            else {
                msg_active = 0;
                msg_deadline = clock_ui_ticks + 900;
            }
            msg_active = 0; /* EXACT: here and three lines up */
        }
        return;
    }

    /* While the bar rests: take the new text as the next one, or behind
     * the next one, by its priority. */
    if (text[0]) {
        if (stricmp(text, msg_current) && stricmp(text, msg_next) &&
            stricmp(text, msg_pending)) {
            if (priority >= msg_next_priority) {
                strcpy(msg_pending, msg_next);
                msg_pending_color = msg_next_color;
                msg_pending_priority = msg_next_priority;
                strcpy(msg_next, text);
                msg_next_color = 12;
                msg_next_priority = priority;
            } else if (priority >= msg_pending_priority) {
                strcpy(msg_pending, text);
                msg_pending_priority = priority;
                msg_pending_color = 12;
            }
        }
    } else if (!msg_current[0] && !msg_next[0])
        return;

    /* Start to scroll when the next text is more important, or when the
     * one on show has had its time; an empty next text clears the bar. */
    if (msg_next_priority > msg_priority || msg_deadline < clock_ui_ticks) {
        msg_active = 1;
        msg_row = 10;
        msg_deadline = 0;
    }
}

/* [0EB1:0D11] Draw a meter: a bar as long as the part that the value is
 * of the limit, in the colour for at least a half, for less, or for less
 * than a quarter. It is one pixel long at least.
 *
 *   index    row of ui_meters; there is one, for the hit points
 *   amount   the value, below 0 for the one drawn last
 *   maximum  the limit, 0 or less for the one drawn last */
void far draw_meter(int index, register int amount, register int maximum)
{
    Meter far *meter;
    int width, height, color;

    meter = &ui_meters[index];
    if (maximum > 0) meter->limit = maximum;
    if (amount >= 0) meter->value = amount;
    amount = meter->value;
    maximum = meter->limit;
    /* The length of the bar: a part of the width, or of the height. */
    amount = maximum < amount ? maximum : amount;
    maximum = maximum > 1 ? maximum : 1;
    width = meter->width;
    height = meter->height;
    if (!meter->vertical) {
        width = (long)meter->width * amount / maximum;
        width = width > 1 ? width : 1;
    } else {
        height = (long)meter->height * amount / maximum;
        height = height > 1 ? height : 1;
    }
    color = meter->normal;
    if ((maximum >> 1) > amount) color = meter->low;
    if ((maximum >> 2) > amount) color = meter->critical;
    if (!width && amount) width = 1;
    if (!height && amount) height = 1;
    if (meter->bevel)
        bevel_draw(meter->x - 1, meter->y - 1, meter->width + 2,
                   meter->height + 2, 1, 1);
    if (width)
        rectangle_fill(meter->x, meter->y + meter->height - height,
                       meter->x + width - 1, meter->y + meter->height - 1,
                       color);
}

/* The widget of the game screen with this number. */
#define FIND(n) ui_widget_find(player_ui_list, n)

/* Draw a sprite of the side panel. */
#define ICON(n, x, y) raster_draw(page_selected, sprites[n], x, y, 0, 0)

/* The line above the figures of a structure. */
#define LINE() line_draw(261, 95, 312, 95, 16)

/* [0EB1:0ED3] Draw the side panel, if what it shows has changed.
 *
 *   force  nonzero to draw it in any case
 *
 * The panel has the name, the picture and for a unit or structure the
 * hit points. Below come the orders of a unit, the buttons and figures
 * of a structure, or what the player has to pick; they are left out for
 * a unit or structure of another house, unless debug_mode is set. All
 * is composed on PAGE_BACK and then copied to the screen.
 *
 * It does more than draw. Only the buttons it shows are left enabled, so
 * it decides which of them react. And a structure on show whose
 * upgrade_left is 0 gets 100 when structure_can_upgrade allows an upgrade
 * by now; without that structure_upgrade does not start one.
 *
 * DEFECT: for PANEL_EMPTY the page and the window in use before are
 * not selected again; PAGE_BACK and window 6 stay selected. */
void far panel_draw(int force)
{
    int mode;
    int page, window;
    int enemy; /* it belongs to another house */
    Object far *item = 0;
    ObjectType far *info = 0;          /* the type row of what is shown */
    StructureType far *definition = 0; /* the same row for a structure */
    Structure far *building = 0;
    char far *title = 0;
    int sprite;
    House far *house = 0;
    Widget far *repair_button = 0, *icon_button = 0, *build_button = 0,
               *cancel_button = 0, *center_button = 0;
    union {
        struct {
            int spare[3];    /* EXACT: the space in front of orders */
            int far *orders; /* four actions */
        } unit;
        struct {
            int percent, time; /* of a repair */
            Unit far *linked;
            int power; /* power made */
        } structure;
    } work;
    Widget far *order_buttons[4] = {0, 0, 0, 0};
    /* v1.07: value, in a register, where v1.0 has mode; there it is two
     * members of work, current and value. */
    register int i, value;

    /* What there is to show: the record, its type row, its house, and
     * whether that is another house than the player's. */
    mode = panel_state(force);
    switch (mode) {
    case PANEL_MISSILE:
        item = (Object far *)missile_unit;
        info = (ObjectType far *)&unit_types[missile_unit->type];
        house = player_house_record;
        enemy = unit_house(missile_unit) != player_house;
        break;
    case PANEL_UNIT:
        item = (Object far *)selected_unit;
        info = (ObjectType far *)&unit_types[selected_unit->type];
        enemy = unit_house(selected_unit) != player_house;
        house = house_get(item->owner);
        break;
    case PANEL_PLACE:
        definition = &structure_types[placement_type];
        house = player_house_record;
        info = (ObjectType far *)definition;
        enemy = 0;
        break;
    case PANEL_STRUCTURE:
        building = Cell_Building(selected_tile);
        item = (Object far *)building;
        definition = &structure_types[building->type];
        info = (ObjectType far *)definition;
        house = house_get(item->owner);
        enemy = item->owner != player_house;
        if (!building->upgrade_left)
            building->upgrade_left = structure_can_upgrade(building) ? 100 : 0;
        panel_button_text_set();
        break;
    default:
        enemy = 0;
        house = 0;
        break;
    }

    /* The empty panel. All its buttons are disabled; the ones it will
     * show are enabled again below. */
    page = page_selected;
    window = window_index;
    if (mode != PANEL_UNCHANGED) {
        page = page_select(PAGE_BACK);
        window = window_select(6);
        cancel_button = FIND(PANEL_BUTTON_CANCEL);
        ui_widget_disable(cancel_button);
        repair_button = FIND(PANEL_BUTTON_REPAIR);
        ui_widget_disable(repair_button);
        icon_button = FIND(PANEL_BUTTON_ICON);
        ui_widget_disable(icon_button);
        build_button = FIND(PANEL_BUTTON_BUILD);
        ui_widget_disable(build_button);
        center_button = FIND(PANEL_BUTTON_CENTER);
        ui_widget_disable(center_button);
        for (i = 0; i < 4; i++) {
            order_buttons[i] = FIND(i + PANEL_BUTTON_ORDER);
            ui_widget_disable(order_buttons[i]);
        }
        window_draw(window_index, 0, 0);
    }
    if (mode > PANEL_EMPTY) {
        /* The name of the unit or structure, or of the order that waits
         * for its place. */
        switch (mode) {
        case PANEL_HARVEST: title = text_string(STR_HARVEST); break;
        case PANEL_ATTACK: title = text_string(STR_TARGET); break;
        case PANEL_MOVE: title = text_string(STR_MOVEMENT); break;
        case PANEL_UNIT:
        case PANEL_STRUCTURE:
        case PANEL_PLACE:
        case PANEL_MISSILE: title = text_string(info->label_text); break;
        default: break; /* EXACT */
        }
        if (title)
            text_format_draw(title, 288, 43, 29, 0,
                             TEXT_CENTRED | TEXT_PLAIN | TEXT_FONT_SMALL);

        /* The picture. For a factory of the player it is a button, which
         * opens the list of what can be built. */
        sprite = -1;
        switch (mode) {
        /* v1.07: picture numbers 5 higher. */
        case PANEL_MISSILE: sprite = 30; break;
        case PANEL_ATTACK: sprite = 28; break;
        case PANEL_MOVE:
        case PANEL_HARVEST: sprite = 29; break;
        case PANEL_UNIT:
        case PANEL_PLACE: sprite = info->icon; break;
        case PANEL_STRUCTURE:
            if ((info->flags & TYPE_FACTORY) && !enemy)
                ui_widget_enable(icon_button);
            else
                sprite = info->icon;
            break;
        default: break; /* EXACT */
        }
        if (sprite != -1) ICON(sprite, 258, 51);

        /* The hit points. */
        switch (mode) {
        case PANEL_UNIT:
        case PANEL_STRUCTURE:
            draw_meter(0, item->hitpoints, info->hitpoints);
            ICON(27, 292, 60); /* v1.07: 5 higher */
            text_format_draw(text_string(STR_DMG), 296, 65, 29, 0,
                             TEXT_PLAIN | TEXT_FONT_SMALL);
            break;
        default: break; /* EXACT */
        }

        /* What to pick, the orders of a unit, or the buttons and figures
         * of a structure. */
        if (!enemy || debug_mode) {
            switch (mode) {
            case PANEL_PLACE:
                ui_widget_enable(cancel_button);
                text_format_draw(text_string(STR_SELECT_LOCATION_TO_BUILD),
                                 259, 84, window_ink, 0,
                                 TEXT_PLAIN | TEXT_FONT_SMALL);
                break;
            case PANEL_MISSILE:
                text_format_draw(text_string(STR_PICK_TARGET_T_MINUS), 259, 84,
                                 window_ink, 0, TEXT_PLAIN | TEXT_FONT_SMALL,
                                 missile_countdown - 1 > 0
                                     ? missile_countdown - 1
                                     : 0); /* seconds left */
                break;
            case PANEL_HARVEST:
                ui_widget_enable(cancel_button);
                text_format_draw(text_string(STR_SELECT_PLACE_TO_HARVEST), 259,
                                 84, window_ink, 0,
                                 TEXT_PLAIN | TEXT_FONT_SMALL);
                break;
            case PANEL_ATTACK:
                ui_widget_enable(cancel_button);
                text_format_draw(text_string(STR_SELECT_TARGET), 259, 84,
                                 window_ink, 0, TEXT_PLAIN | TEXT_FONT_SMALL);
                break;
            case PANEL_MOVE:
                ui_widget_enable(cancel_button);
                text_format_draw(text_string(STR_SELECT_DESTINATION), 259, 84,
                                 window_ink, 0, TEXT_PLAIN | TEXT_FONT_SMALL);
                break;
            case PANEL_UNIT:
                /* The four order buttons. The order in force, or the one
                 * that waits its turn, is shown as selected. */
                ui_widget_enable(center_button);
                value = selected_unit->queued;
                if (value == -1)
                    value = selected_unit->action;
                work.unit.orders = info->actions;
                if (enemy && item->type != UNIT_HARVESTER)
                    work.unit.orders = other_orders;
                for (i = 0; i < 4; i++) {
                    order_buttons[i]->text =
                        action_types[work.unit.orders[i]].text;
                    order_buttons[i]->shortcut = ui_shortcut_translate(
                        *text_string(order_buttons[i]->text));
                    ui_widget_enable(order_buttons[i]);
                    if (work.unit.orders[i] == value)
                        ui_widget_select(order_buttons[i], 0);
                    else
                        ui_widget_deselect(order_buttons[i], 0);
                }
                break;
            case PANEL_STRUCTURE:
                /* The repair button: a running upgrade, else a repair
                 * when there is damage, else an upgrade to be had. */
                ui_widget_enable(center_button);
                if (item->events & STRUCTURE_EVENT_UPGRADING) {
                    repair_button->text = STR_UPGRADING;
                    ui_widget_enable(repair_button);
                    ui_widget_select(repair_button, 0);
                } else if (item->hitpoints != info->hitpoints) {
                    if (item->flags & STRUCTURE_FLAG_REPAIRING) {
                        repair_button->text = STR_REPAIRING;
                        ui_widget_enable(repair_button);
                        ui_widget_select(repair_button, 0);
                    } else {
                        repair_button->text = STR_REPAIR;
                        ui_widget_enable(repair_button);
                        ui_widget_deselect(repair_button, 0);
                    }
                } else if (building->upgrade_left) {
                    repair_button->text = STR_UPGRADE;
                    ui_widget_enable(repair_button);
                    ui_widget_deselect(repair_button, 0);
                }
                /* The build button: for a factory, and for a palace whose
                 * weapon is ready. */
                if (item->type != STRUCTURE_STARPORT &&
                    ((info->flags & TYPE_FACTORY) ||
                     (item->type == STRUCTURE_PALACE &&
                      !building->countdown))) {
                    ui_widget_enable(build_button);
                    ui_widget_draw(build_button);
                }
                /* The figures of a structure of this type. */
                switch (item->type) {
                case STRUCTURE_REPAIR: /* how far the unit in it is */
                    work.structure.linked = linked_unit(item);
                    if (work.structure.linked) {
                        ICON(unit_types[work.structure.linked->type].icon,
                             260, 89);
                        work.structure.time =
                            unit_types[work.structure.linked->type]
                                .build_time >> 2;
                        work.structure.percent = Fixed_To_Cardinal(
                            100,
                            Cardinal_To_Fixed(work.structure.time,
                                              work.structure.time -
                                                  (building->countdown >> 8)));
                        text_format_draw(text_string(STR_DONE), 258, 116, 29,
                                         0, TEXT_PLAIN | TEXT_FONT_SMALL,
                                         work.structure.percent);
                    }
                    break;
                case STRUCTURE_WINDTRAP:
                    /* Its share of the power the house needs, and what it
                     * makes itself, less the more it is damaged. */
                    work.structure.power = Cardinal_To_Fixed(info->hitpoints,
                                                             item->hitpoints);
                    work.structure.power = Fixed_To_Cardinal(
                        -definition->power, work.structure.power);
                    if (house->windtraps)
                        value = house->power_required / house->windtraps;
                    else
                        value = 0;
                    LINE();
                    text_format_draw(text_string(STR_POWER_INFO_NEEDED_OUTPUT),
                                     258, 88, 29, 0,
                                     TEXT_PLAIN | TEXT_FONT_SMALL);
                    text_format_draw("%d", 296, 80 + 2 * font_height, 29, 0,
                                     TEXT_PLAIN | TEXT_FONT_SMALL,
                                     value);
                    text_format_draw(
                        "%d", 296, 80 + 3 * font_height,
                        work.structure.power < value ? 6 : 29,
                        0, TEXT_PLAIN | TEXT_FONT_SMALL, work.structure.power);
                    break;
                case STRUCTURE_OUTPOST:
                    /* Units seen: of the own house and its allies, and of
                     * the enemies. */
                    LINE();
                    text_format_draw(text_string(STR_RADAR_SCAN_FRIEND_ENEMY),
                                     258, 88, 29, 0,
                                     TEXT_PLAIN | TEXT_FONT_SMALL,
                                     house->allies, house->enemies);
                    break;
                case STRUCTURE_STARPORT:
                    /* Time until the frigate brings what is ordered, or
                     * that it waits for an order. */
                    if (house->delivery_head != -1)
                        text_format_draw(
                            text_string(STR_FRIGATE_ARRIVAL_IN_T_MINUS), 258,
                            88, 29, 0, TEXT_PLAIN | TEXT_FONT_SMALL,
                            house->delivery_delay);
                    else
                        text_format_draw(text_string(STR_FRIGATE_IN_ORBIT_AND),
                                         258, 88, 29, 0,
                                         TEXT_PLAIN | TEXT_FONT_SMALL);
                    break;
                case STRUCTURE_REFINERY:
                case STRUCTURE_SILO:
                    /* Its share of the credits of the house, and how much
                     * it can hold. */
                    value = Cardinal_To_Fixed(house->storage, house->credits);
                    /* v1.07: never more than all of it. */
                    value = value < 256 ? value : 256;
                    value = Fixed_To_Cardinal(definition->storage, value);
                    LINE();
                    text_format_draw(text_string(STR_SPICE_HOLDS_MAX), 258, 88,
                                     29, 0, TEXT_PLAIN | TEXT_FONT_SMALL,
                                     value,
                                     definition->storage > 1000
                                         ? 1000
                                         : definition->storage);
                    break;
                default: break; /* EXACT */
                }
                break;
            default: break; /* EXACT */
            }
        }
    }

    /* Bring the panel to the screen. */
    if (mode != PANEL_UNCHANGED) {
        mouse_hide_in_window(6);
        page_copy_rect(window_x, window_y, window_x, window_y, window_width,
                       window_height, page_selected, PAGE_SCREEN);
        mouse_show_from_window();
    }
    if (mode > PANEL_EMPTY) {
        window_select(window);
        page_select(page);
    }
}

/* [DS:32F6] What the side panel shows. index is -1 when it is neither a
 * unit nor a structure. */
/* clang-format off */
struct {
    int mode;                       /* +00 PANEL_... */
    unsigned hitpoints, index;      /* +02 */
    int countdown, product;         /* +06 of a structure */
    unsigned flags;                 /* +0A of a structure */
    int link;                       /* +0C of a structure */
    int action;                     /* +0E of a unit */
    int missile_countdown;          /* +10 or -1 */
    int upgrade;                    /* +12 Structure.upgrade_left */
    unsigned events;                /* +14 of a structure */
    int delivery_delay;             /* +16 of the house */
    int owner;                      /* +18 */
} panel_cache = {PANEL_EMPTY, -1, -1, -1, -1, 0, -1, -1, -1, -1, 0, -1, -1};
/* clang-format on */

/* [0EB1:1B07] What the side panel has to show, PANEL_...; it is noted in
 * panel_cache.
 *
 *   force    nonzero to have it drawn in any case
 *   returns  PANEL_UNCHANGED when the panel shows it already */
int far panel_state(register int force)
{
    int terrain;
    Structure far *building = 0;
    register int mode = PANEL_UNCHANGED;
    int order;

    /* What the panel is about, and whether that has changed since it was
     * drawn last. */
    if (ui_mode == UI_MODE_PLACE) {
        if (panel_cache.mode != PANEL_PLACE || force) mode = PANEL_PLACE;
    } else if (missile_unit) {
        if (panel_cache.missile_countdown != missile_countdown || force)
            mode = PANEL_MISSILE;
    } else if (selected_unit) {
        if (ui_mode == UI_MODE_TARGET) {
            /* The player picks the target of an order. */
            order = order_action;
            if (order != panel_cache.action || force) {
                if (order == ACTION_ATTACK)
                    mode = PANEL_ATTACK;
                else if (order == ACTION_MOVE)
                    mode = PANEL_MOVE;
                else
                    /* the only other order that asks for a tile */
                    mode = PANEL_HARVEST;
            }
            if (mode == panel_cache.mode && !force) mode = PANEL_UNCHANGED;
        } else if (force || selected_unit->index != panel_cache.index ||
                   selected_unit->hitpoints != panel_cache.hitpoints ||
                   selected_unit->owner != panel_cache.owner ||
                   selected_unit->action != panel_cache.action)
            mode = PANEL_UNIT;
    } else if (map_records[selected_tile].flags & TILE_UNVEILED ||
               editor_mode) {
        /* No unit is selected: a structure on the selected tile? */
        terrain = Terrain_Type(selected_tile);
        if (terrain == LANDSCAPE_STRUCTURE) {
            building = Cell_Building(selected_tile);
            if (force || building->hitpoints != panel_cache.hitpoints ||
                building->index != panel_cache.index ||
                building->countdown != panel_cache.countdown ||
                building->upgrade_left != panel_cache.upgrade ||
                building->link != panel_cache.link ||
                building->product != panel_cache.product ||
                building->events != panel_cache.events ||
                building->owner != panel_cache.owner ||
                house_get(building->owner)->delivery_delay !=
                    panel_cache.delivery_delay ||
                building->flags != panel_cache.flags) {
                /* v1.07: colour 239, that of "Repair" and "Place it",
                 * blinks only at half of the hit points or less
                 * (palette_animate). */
                if (structure_types[building->type].hitpoints >> 1 >=
                    building->hitpoints)
                    selection_healthy = 0;
                else
                    selection_healthy = 1;
                mode = PANEL_STRUCTURE;
            }
        } else
            mode = PANEL_EMPTY; /* EXACT: here and below */
    } else
        mode = PANEL_EMPTY;

    /* Note what will be on show. */
    switch (mode) {
    case PANEL_MISSILE:
        panel_cache.missile_countdown = missile_countdown;
        panel_cache.index = -1;
        break;
    case PANEL_EMPTY:
    case PANEL_ATTACK:
    case PANEL_MOVE:
    case PANEL_HARVEST:
    case PANEL_PLACE:
        panel_cache.index = -1;
        panel_cache.missile_countdown = -1;
        if (!force && mode == panel_cache.mode) mode = PANEL_UNCHANGED;
        break;
    case PANEL_UNIT:
        panel_cache.hitpoints = selected_unit->hitpoints;
        panel_cache.index = selected_unit->index;
        panel_cache.action = selected_unit->action;
        panel_cache.missile_countdown = -1;
        panel_cache.owner = selected_unit->owner;
        break;
    case PANEL_STRUCTURE:
        panel_cache.hitpoints = building->hitpoints;
        panel_cache.index = building->index;
        panel_cache.product = building->product;
        panel_cache.countdown = building->countdown;
        panel_cache.upgrade = building->upgrade_left;
        panel_cache.events = building->events;
        panel_cache.link = building->link;
        panel_cache.flags = building->flags;
        panel_cache.owner = building->owner;
        panel_cache.missile_countdown = -1;
        panel_cache.delivery_delay =
            house_get(building->owner)->delivery_delay;
        break;
    case PANEL_UNCHANGED: /* EXACT: this label and the default */
    default: break;
    }
    if (mode != PANEL_UNCHANGED) panel_cache.mode = mode;
    return mode;
}

/* The font bits and the edge bits of the flags for which text_format_draw
 * made a selection last, -1 before the first. */
int text_font_selector = -1;  /* [DS:3310] */
int text_remap_selector = -1; /* [DS:3312] */

/* [0EB1:1DE6] Draw a text made with a format, or only select a font and
 * an edge.
 *
 *   format      as for printf, with its arguments after the flags; null
 *               draws nothing and selects even what is in use already
 *   x           the left end of the text, its middle or its right end
 *   flags       TEXT_... added up: font, edge and place
 *
 * The edge also sets width_base, which is added to the width of each
 * letter: letters without an edge stand one pixel closer.
 *
 * ORIGINAL: the formatted text is not checked against the 240 bytes of
 * its buffer. */
void far text_format_draw(char far *format, int x, int y, int foreground,
                          int background, unsigned flags, ...)
{
    static unsigned char text_remap_codes[16]; /* [DS:81B8] */
    static char text_format_buffer[240];       /* [DS:81C8] */
    int effect;
    void far *font;
    va_list arguments;
    register unsigned left = x; /* EXACT: the copy */
    register int number = flags & 0x0f;

    /* The font. */
    if ((number != text_font_selector && number) || !format) {
        font = font_default;
        switch (number) {
        case TEXT_FONT_SMALL: font = text_font1; break;
        case TEXT_FONT_DEFAULT: font = text_font2; break;
        default: break; /* EXACT */
        }
        font_bind(font);
        text_font_selector = number;
    }

    /* The edge of the letters. */
    effect = flags & 0xf0;
    if ((effect != text_remap_selector && effect) || !format) {
        /* The colour of each pixel value of a glyph; 0 is not drawn. */
        memset(text_remap_codes, 0, 16);
        text_remap_codes[4] = 6;
        switch (effect) {
        case TEXT_PLAIN:
            text_remap_codes[2] = 0;
            text_remap_codes[3] = 0;
            width_base = -2;
            break;
        case TEXT_SHADOW:
            text_remap_codes[2] = 12;
            text_remap_codes[3] = 0;
            width_base = -1;
            break;
        case TEXT_HIGHLIGHT:
            text_remap_codes[2] = 232;
            text_remap_codes[3] = 0;
            width_base = -1;
            break;
        case TEXT_OUTLINE:
            text_remap_codes[2] = 12;
            text_remap_codes[3] = 12;
            width_base = -1;
            break;
        default: break; /* EXACT */
        }
        text_remap_codes[0] = background;
        text_remap_codes[1] = foreground;
        glyph_colors_set(text_remap_codes);
        text_remap_selector = effect;
    }

    /* The text, moved to the left by its width or half of it. */
    if (format) {
        va_start(arguments, flags);
        vsprintf(text_format_buffer, format, arguments);
        va_end(arguments);
        switch (flags & 0xf00) {
        case TEXT_CENTRED:
            /* EXACT: the cast */
            left -= (unsigned)string_width(text_format_buffer) / 2;
            break;
        case TEXT_RIGHT: left -= string_width(text_format_buffer); break;
        default: break; /* EXACT */
        }
        text_draw_backend(text_format_buffer, left, y, foreground, background);
    }
}

/* [0EB1:1F8E] Draw the whole game screen again: frame, map, radar map,
 * side panel, structures, units and credits.
 *
 *   requested  the page to draw on; PAGE_SCREEN composes the picture on
 *              PAGE_BACK, copies it and fades the palette in */
void far screen_redraw(int requested)
{
    Unit far *unit;
    Structure far *structure;
    register int page = requested; /* EXACT: the copy */
    register int previous;

    if (page)
        previous = page_select(page);
    else
        previous = page_select(PAGE_BACK);
    view_redraw_all = 1;
    picture_load("SCREEN.CPS", SLOT_BACK, SLOT_BACK, 0, 1);
    page_rect_remap(0, 0, 320, 200, PAGE_BACK, remap_house);
    /* v1.07: the word "Credits", which is part of the picture as well; the
     * file BTTN.<language> has it in the language of the player. */
    raster_draw(PAGE_BACK, sprites[11], 192, 0, 0, 0);
    message_bar_redraw = 1;
    minimap_draw(page_selected);
    map_render_update(page_selected);
    panel_draw(1);
    for (structure = structure_first(0, -1, -1); structure;
         structure = structure_next(0))
        structure_stamp(structure);
    for (unit = unit_first(0, -1, -1); unit; unit = unit_next(0))
        Unit_Mark(MARK_ENTER, unit);
    if (!page) {
        page_select(PAGE_SCREEN);
        mouse_hide();
        page_copy_rect(0, 0, 0, 0, 40, 200, PAGE_BACK, PAGE_SCREEN);
        credit_draw(player_house, credit_visible == -1 ? CREDIT_DRAW_JUMP
                                                       : CREDIT_DRAW_FORCE);
        palette_fade(palette_active, 15);
        mouse_show();
    }
    page_select(previous);
    credit_draw(player_house, CREDIT_DRAW_JUMP);
    input_queue_reset();
}

/* [0EB1:2123] Set panel_button_text, the text number on the build button,
 * for the structure on the selected tile.
 *
 *   returns  the same number; 0 when there is no structure, or one that
 *            neither builds nor is a palace
 *
 * The number also says what a click on the button does
 * (ui_build_button). The names of the numbers are the PANEL_TEXT_ ones of
 * gui.h. */
int far panel_button_text_set(void)
{
    StructureType far *definition;
    Structure far *item;
    register int status = 0;

    item = Cell_Building(selected_tile);
    if (item) {
        definition = &structure_types[item->type];
        if (definition->flags & TYPE_FACTORY) {
            if (item->events & STRUCTURE_EVENT_UPGRADING) {
                status = 144; /* PANEL_TEXT_UPGRADING: an upgrade runs */
                panel_button_text = status; /* EXACT: returned here */
                return status;
            }
            if (item->link != -1) {
                if (item->flags & STRUCTURE_FLAG_ON_HOLD)
                    status = 40; /* on hold: a click resumes it */
                else if (item->countdown)
                    status = 46; /* in work: the part done, in percent */
                else if (item->type == STRUCTURE_CONSTRUCTION_YARD)
                    status = 38; /* place the structure */
                else
                    status = 39; /* the unit is complete */
            } else
                status = 41; /* build */
        } else if (item->type == STRUCTURE_PALACE)
            /* 42..44: the special weapon of the palace */
            status = house_info[item->owner].palace_action + 41;
    }
    panel_button_text = status;
    return status;
}
