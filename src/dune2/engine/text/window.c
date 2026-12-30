/* The text window printer: formatted text in the current screen
 * window, with word wrap, scrolling, a page prompt and control codes.
 *
 * Resident segment 23D4 (directory row 72), 0000..0A3D. One original
 * source file; the names are assigned, not historical.
 *
 * Main data
 *   screen_windows  the screen windows (Window, gui.h). The
 *                         current one is copied to window_x,
 *                         _y, _width, ... by window_select; x
 *                         and width count 8 pixels.
 *   the cursor            window_cursor_x (pixels in the
 *                         window), window_cursor_column and
 *                         window_cursor_row (text cells)
 *   the pending text      characters not drawn yet, with their length
 *                         and pixel width
 *
 * How the routines relate
 *   window_print takes a format with %s and %d. It reads one
 *   character at a time with window_next_character, which keeps
 *   one character of look-ahead over window_pair_read; that one
 *   takes bytes from the insertion or the format and expands a packed
 *   pair. Ordinary characters collect in the pending text until it is
 *   wider than the rest of the line or a control code arrives; then
 *   window_flush draws it, breaking at a space, and calls
 *   window_scroll at the bottom. With paging on, the scroll
 *   waits at each full page through the prompt callback, by default
 *   window_prompt_wait. Paging is on at first; gameinit.c turns it off.
 *
 * Build: bcc -ml -y -i64 -d. */
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <stdarg.h>
#include "dune2.h"

/* The initialized data of this file, DS:6538..654B; the two string
 * literals "<MORE>" and "%d" come last. */
int window_page_lines = 0;    /* [DS:6538] rows since the last stop */
char window_word_wrapped = 0; /* [DS:653A] 1: a word went to a new row */
int window_prompt_length = 7; /* [DS:653B] characters, plus one */
int window_prompt_ink = 0;    /* [DS:653D] */
int window_prompt_paper = 0;  /* [DS:653F] */

/* The uninitialized data of this file, DS:90F4..9159.
 * EXACT: defined in front of the declaration headers, highest address first;
 * the compiler lays these out in the reverse order of their first
 * declaration (dune2.h). The buffer is public and the scalars are static to
 * get this order; the original declarations are not known, and 85 is the
 * space up to the next owner, not a proven length. */
char window_pending_text[85];                 /* [DS:9105] */
static int window_pending_length;             /* [DS:9103] */
static int window_pending_width;              /* [DS:9101] */
static int window_cursor_column;              /* [DS:90FF] */
static const char far *window_format_pointer; /* [DS:90FB] */
static char far *window_insert_pointer;       /* [DS:90F7] */
static char window_lookahead_second;          /* [DS:90F6] */
static char window_lookahead;                 /* [DS:90F5] */
static char window_saved_second;              /* [DS:90F4] */

#include "g_data.h"
#include "e_data.h"
#include "e_video.h"
#include "e_text.h"
#include "e_input.h"

/* The size of a text cell in pixels. */
#define COLUMN_WIDTH (font_width + width_base)
#define LINE_HEIGHT (font_height + font_line_spacing)

/* The control codes of a text. "The next character" is the number itself,
 * not a digit. */
enum {
    CODE_PROMPT = 1,     /* wait for a key at the page prompt */
    CODE_PAPER = 2,      /* the next character is the paper colour */
    CODE_INK = 6,        /* the next character is the ink colour */
    CODE_TAB = 9,        /* to the last column before a multiple of 8 */
    CODE_CLEAR = 12,     /* clear the window */
    CODE_NEWLINE = 13,   /* to the start of the next row */
    CODE_TAB_CLEAR = 19, /* as CODE_TAB, and fill what is skipped */
    CODE_COLUMN = 24,    /* the next character is the column */
    CODE_ROW = 25,       /* the next character is the row */
    CODE_HIGH = 27,      /* take the next character plus 128 */
    CODE_LITERAL = 29    /* take the next character as it is */
};

/* [23D4:0000] Draw a prompt at the right end of the row above the
 * cursor, wait for a key and erase the prompt. This is the default
 * prompt callback.
 *
 *   length      width of the prompt in characters, plus one
 *   ink, paper  colours; 0 takes the other colour of the window, so
 *               the prompt is drawn reversed */
void far window_prompt_wait(const char far *text, int length, int ink,
                            int paper)
{
    int width = COLUMN_WIDTH * (length - 1);
    int x = ((window_x + window_width) << 3) - width;
    int y = window_y + LINE_HEIGHT * (window_cursor_row - 1);
    text_draw_backend(text, x, y,
                      ink ? ink : screen_windows[window_index].paper,
                      paper ? paper : screen_windows[window_index].ink);
    if (!page_selected) mouse_show_from_window();
    input_queue_reset();
    input_key_read();
    if (!page_selected) mouse_hide_in_window(window_index);
    rectangle_fill(x, y, x + width - 1, y + LINE_HEIGHT - 1, window_paper);
}

/* [23D4:00D3] Set the text, length and colours of the page prompt;
 * a null text restores the default, "<MORE>" in reversed colours.
 * Nothing in the program calls it. */
void far window_prompt_set(const char far *text, int length, int ink,
                           int paper)
{
    if (text) {
        window_prompt = text;
        window_prompt_length = length;
        window_prompt_ink = ink;
        window_prompt_paper = paper;
    } else {
        window_prompt = "<MORE>";
        window_prompt_length = 7;
        window_prompt_ink = window_prompt_paper = 0;
    }
}

/* [23D4:0119] Wait at each full page from now on. Nothing in the program
 * calls it. */
void far window_paging_enable(void)
{
    window_paging = 1;
    window_page_lines = 0;
}

/* [23D4:0129] Do not wait at a full page. */
void far window_paging_disable(void)
{
    window_paging = 0;
}

/* [23D4:0133] Make a window the current one: copy its record to
 * the window_ variables and work out the text cell counts.
 *
 *   returns  the index of the window that was current
 *
 * ORIGINAL: the index is not checked, nor the divisions for a font
 * of size 0. */
int far window_select(int index)
{
    int old = window_index;
    unsigned int far *fields;
    window_index = index;
    /* EXACT: the record is read through a moving pointer, not member
     * by member. */
    fields = (unsigned int far *)&screen_windows[index];
    window_x = *fields++;
    window_y = *fields++;
    window_width = *fields++;
    window_height = *fields++;
    window_ink = *fields++;
    window_paper = *fields++;
    window_cursor_x = *fields++;
    window_cursor_row = *fields++;
    window_page_lines = 0;
    window_cursor_column = (unsigned int)window_cursor_x / COLUMN_WIDTH;
    window_text_rows = ((unsigned)window_height - font_line_spacing) /
                       LINE_HEIGHT;
    window_pixel_width = window_width << 3;
    window_text_columns = window_pixel_width / COLUMN_WIDTH;
    return old;
}

/* [23D4:0217] Make a window current and clear it.
 *
 *   returns  the index of the window that was current */
int far window_select_clear(int index)
{
    int old = window_select(index);
    window_clear();
    return old;
}

/* [23D4:0236] Fill the current window with its paper colour and
 * put the cursor at its top left. */
void far window_clear(void)
{
    int left = window_x << 3;
    int top = window_y;
    int right = (window_x + window_width) << 3;
    int bottom = window_y + window_height;
    rectangle_fill(left, top, right - 1, bottom - 1, window_paper);
    window_cursor_x = window_cursor_column = 0; /* EXACT */
    window_cursor_row = 0;
    window_page_lines = 0;
}

/* [23D4:029D] Print a number in the current window. Nothing in the
 * program calls it. */
void far window_number_print(int value)
{
    window_print("%d", value);
}

/* [23D4:02B2] Print formatted text in the current window.
 *
 *   format  text with %s (a far string) and %d (an int) and the
 *           control codes CODE_...; any other character after % is
 *           printed with the %
 *
 * The cursor is stored back in the window record. The colours that
 * CODE_INK and CODE_PAPER change last for this call only: the old ones
 * are put back at the end.
 *
 * ORIGINAL: for a null string the two characters %s are printed.
 *
 * ORIGINAL: a string whose last character is % is taken to have ended
 * there, so an s or d that follows %s in the format is read as a second
 * insertion.
 *
 * ORIGINAL: text and CODE_NEWLINE do not change window_cursor_column, only
 * the codes for a column or tab, window_select, window_clear and a new
 * line made by window_flush. A tab counts from there and not from the text
 * in front of it, and from column 7, 15, ... it goes nowhere.
 *
 * ORIGINAL: CODE_CLEAR does not draw or drop the pending text in front of
 * it; that text appears in the cleared window. */
void far window_print(const char far *format, ...)
{
    int old_x;
    char character;
    char number[10];
    int foreground, background;
    va_list arguments;
    int x, y;

    /* Start with no pending text and no look-ahead. */
    va_start(arguments, format);
    window_word_wrapped = 0;
    window_pending_length = window_pending_width = 0;
    window_pending_text[0] = 0;
    window_lookahead = window_lookahead_second = 0;
    window_format_pointer = format;
    window_insert_pointer = 0;
    foreground = window_ink;
    background = window_paper;
    if (!page_selected) mouse_hide_in_window(window_index);
    while (1) {
        character = window_next_character();
        if (!character) break;

        /* %s and %d: read on from the string or the number. What the
         * look-ahead holds behind the letter is kept for later. */
        if (!window_insert_pointer && character == '%') {
            switch (tolower(window_lookahead)) {
            case 's':
                window_insert_pointer = va_arg(arguments, char far *);
                if (window_insert_pointer) {
                    window_saved_second = window_lookahead_second;
                    window_lookahead = window_lookahead_second = 0;
                    character = window_next_character();
                }
                break;
            case 'd':
                window_insert_pointer = number;
                sprintf(number, "%d", va_arg(arguments, int));
                window_saved_second = window_lookahead_second;
                window_lookahead = window_lookahead_second = 0;
                character = window_next_character();
                break;
            default: break; /* EXACT */
            }
        }

        /* The control codes draw the pending text first, all but
         * CODE_CLEAR. */
        switch (character) {
        case CODE_COLUMN:
            window_flush();
            window_cursor_column = window_next_character();
            window_cursor_column = MAXIMUM(0, window_cursor_column);
            window_cursor_column = MINIMUM(window_text_columns - 1,
                                           window_cursor_column);
            window_cursor_x = COLUMN_WIDTH * window_cursor_column;
            break;
        case CODE_ROW:
            window_flush();
            window_cursor_row = window_next_character();
            window_cursor_row = MINIMUM(window_text_rows - 1,
                                        window_cursor_row);
            break;
        case CODE_PROMPT:
            window_flush();
            if (window_prompt_callback) {
                if (!page_selected) mouse_show_from_window();
                window_prompt_callback(window_prompt, window_prompt_length,
                                       window_prompt_ink, window_prompt_paper);
                if (!page_selected) mouse_hide_in_window(window_index);
            }
            break;
        case CODE_CLEAR: window_clear(); break;
        case CODE_NEWLINE:
            window_flush();
            window_page_lines++;
            window_cursor_x = 0;
            window_cursor_row++;
            break;
        case CODE_PAPER:
            window_flush();
            window_paper = window_next_character();
            break;
        case CODE_INK:
            window_flush();
            window_ink = window_next_character();
            break;
        case CODE_TAB:
            window_flush();
            window_cursor_column = ((window_cursor_column + 8) & 0xFFF8) - 1;
            if (window_cursor_column >= window_text_columns)
                window_cursor_column = 0;
            window_cursor_x = COLUMN_WIDTH * window_cursor_column;
            break;
        case CODE_TAB_CLEAR:
            window_flush();
            old_x = window_cursor_x;
            x = window_x << 3;
            y = window_y + LINE_HEIGHT * window_cursor_row;
            window_cursor_column = ((window_cursor_column + 8) & 0xFFF8) - 1;
            if (window_cursor_column >= window_text_columns) {
                /* past the last column: clear to the edge, next row */
                window_cursor_x = window_cursor_column = 0;
                rectangle_fill(x + old_x, y, x + window_pixel_width - 1,
                               y + LINE_HEIGHT - 1, window_paper);
                window_page_lines++;
                window_cursor_row++;
            } else {
                window_cursor_x = COLUMN_WIDTH * window_cursor_column;
                rectangle_fill(x + old_x, y, x + window_cursor_x - 1,
                               y + LINE_HEIGHT - 1, window_paper);
            }
            break;
        case CODE_HIGH:
            character = (char)128;
            /* falls through */
        case CODE_LITERAL:
            if (character != (char)128) character = 0;
            character += window_next_character();
            /* falls through */
        default:
            /* An ordinary character: collect it until the line is full. */
            window_pending_width += character_width(character);
            window_pending_text[window_pending_length] = character;
            window_pending_length++;
            window_pending_text[window_pending_length] = 0;
            if (window_cursor_x + window_pending_width >
                (unsigned int)window_pixel_width)
                window_flush();
            break;
        }
    }

    /* Draw what is left; store the cursor, put the colours back. */
    if (window_pending_length != 0) window_flush();
    screen_windows[window_index].cursor_x = window_cursor_x;
    screen_windows[window_index].cursor_row = window_cursor_row;
    /* EXACT: the value stays in AX while the window index is loaded.
     * A chained assignment or a second load of the local gives other
     * bytes. */
    window_ink = foreground;
    screen_windows[window_index].ink = _AX;
    window_paper = background;
    screen_windows[window_index].paper = _AX;
    if (!page_selected) mouse_show_from_window();
}

/* [23D4:06A3] Scroll the current window up by one text line and
 * clear the last line. With paging on, a full page first waits at the
 * prompt callback. */
void far window_scroll(void)
{
    int bottom;
    if (window_page_lines >= (int)window_text_rows - 1 && window_paging) {
        window_page_lines = 0;
        if (window_prompt_callback) {
            if (!page_selected) mouse_show_from_window();
            window_prompt_callback(window_prompt, window_prompt_length,
                                   window_prompt_ink, window_prompt_paper);
            if (!page_selected) mouse_hide_in_window(window_index);
        }
    }
    bottom = ((unsigned)window_height / LINE_HEIGHT - 1) * LINE_HEIGHT;
    /* EXACT: the cast in the second argument. */
    page_copy_rect(window_x, (unsigned)window_y + LINE_HEIGHT, window_x,
                   window_y, window_width, window_height - LINE_HEIGHT,
                   page_selected, page_selected);
    rectangle_fill(window_x << 3, window_y + bottom,
                   ((window_x + window_width) << 3) - 1,
                   window_y + window_height - 1, window_paper);
}

/* [23D4:079C] Draw the pending text at the cursor. Text that does
 * not fit the line (less the room of the prompt on the last line of a
 * page) is cut at its last space that fits; without a space the whole
 * text moves to the next line once, and is cut where it fits after
 * that. The rest stays pending and is drawn on the next line by a
 * call of the routine to itself. */
void far window_flush(void)
{
    int fit, width, maximum, x, y;
    char character;
    int length, scan;

    /* Make room when the cursor is below the last row. */
    while (window_cursor_row >= window_text_rows) {
        window_scroll();
        if (window_cursor_row >= window_text_rows) window_cursor_row--;
    }
    x = (window_x << 3) + window_cursor_x;
    y = window_y + LINE_HEIGHT * window_cursor_row;

    /* How much of the text fits the line: `length` characters. */
    maximum = window_pixel_width;
    if (window_page_lines >= (int)window_text_rows - 1 && window_paging)
        maximum -= COLUMN_WIDTH * window_prompt_length;
    length = window_pending_length;
    width = window_pending_width;
    if (window_cursor_x + width > (unsigned int)maximum) {
        maximum -= (unsigned)window_cursor_x; /* EXACT: the cast */
        fit = 0;
        for (scan = length - 1; scan > 0; scan--) {
            character = window_pending_text[scan];
            width -= character_width(character);
            if (fit == 0 && width <= maximum) fit = scan;
            if (fit != 0 && character == ' ') {
                length = scan;
                window_word_wrapped = 0;
                break;
            }
        }
        if (scan == 0) {
            if (window_cursor_x != 0 && !window_word_wrapped) {
                length = width = 0;
                window_word_wrapped = 1;
            } else
                length = fit;
        }
    }

    /* Draw that much and drop it, with up to two spaces behind it. */
    character = window_pending_text[length];
    window_pending_text[length] = 0;
    text_draw_backend(window_pending_text, x, y, window_ink, window_paper);
    window_cursor_x += width;
    window_pending_text[length] = character;
    if (character == ' ') length++;
    if (window_pending_text[length] == ' ') length++;
    strcpy(window_pending_text, window_pending_text + length);
    window_pending_length = strlen(window_pending_text);
    window_pending_width = string_width(window_pending_text);

    /* The rest goes to the next line. */
    if (window_pending_length != 0 ||
        window_cursor_x >= (unsigned int)window_pixel_width) {
        window_cursor_x = window_cursor_column = 0;
        window_cursor_row++;
        window_flush();
        window_page_lines++;
    }
}

/* [23D4:0937] Fetch the next character and, for a packed pair, the
 * one that follows it.
 *
 *   destination  two bytes: the character and its follower or 0
 *
 * The byte comes from the insertion while one is active (then the
 * character saved when it began), else from the format; 0 at the end.
 * A byte with bit 7 set is a pair: bits 3..6 index text_first,
 * and those with bits 0..2 index text_second. */
void far window_pair_read(char far *destination)
{
    char extra;
    register char character = extra = 0; /* EXACT: one statement */
    if (window_insert_pointer != 0) {
        if (*window_insert_pointer == 0) {
            window_insert_pointer = 0;
            character = window_saved_second;
        } else
            character = *window_insert_pointer++;
    }
    if (!character && window_format_pointer != 0) {
        if (*window_format_pointer == 0)
            window_format_pointer = 0;
        else
            character = *window_format_pointer++;
    }
    if (character & 128) {
        character &= 127;
        extra = character & 7;
        character = (character & 120) >> 3;
        extra = text_second[(character << 3) + extra];
        character = text_first[character];
    }
    *destination = character;
    destination++; /* EXACT: not destination[1] */
    *destination = extra;
}

/* [23D4:09F7] The next character of the text, 0 at the end. One
 * character is read ahead, so window_lookahead holds the one
 * that follows the result. */
char far window_next_character(void)
{
    char character;
    if (!window_lookahead) window_pair_read(&window_lookahead);
    character = window_lookahead;
    window_lookahead = window_lookahead_second;
    window_lookahead_second = 0;
    if (!window_lookahead) window_pair_read(&window_lookahead);
    return character;
}
