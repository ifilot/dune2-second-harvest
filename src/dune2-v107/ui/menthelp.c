/* The help screen of the advisor: a list of topics, eleven of them in
 * view, with a scroll bar. The selection follows the pointer; a press
 * on the selected topic, or a key, reads it.
 *
 * Overlay of directory row 200, stub segment 32DF, offsets 0000..0E94,
 * the whole overlay. One original source file; the names are assigned,
 * not historical.
 *
 * Main data
 *   help_names     the topic records of the house, from the NAME chunk
 *                  of MENTATx.<language>, x the first letter of the
 *                  house name
 *   help_first     the record in the top row
 *   help_widgets   13 rows (the first and last are disabled), the
 *                  scroll bar, its two arrows and the exit button
 *
 * A topic record is
 *   +0   its length in bytes
 *   +1   offset of the article in the file, 4 bytes, high byte first
 *   +5   the group, '0' to '4'; the texts of group '0' (Briefing) are
 *        those of the present stage of the campaign
 *   +6   '0' for a heading, else a topic that can be chosen
 *   +7   the title, NUL terminated
 *   end  the stage of the campaign from which the topic is listed,
 *        counted from 1 (campaign_level counts from 0); replaced by the
 *        length in memory, to walk backwards
 *
 * How the routines relate
 *   help_open builds the screen and runs help_poll, the event loop.
 *   help_choose is the routine of the rows and calls help_read.
 *   help_draw paints; help_scroll (the scroll bar) calls help_move.
 *   help_index loads the records, help_next and help_prev walk them.
 *
 * Build: bcc -ml -i64 -d, with #pragma option -a-.
 * EXACT: -d is needed, so that the empty string of help_build shares the
 * NUL of the literal before it. */
#include <string.h>
#include <stdio.h>
#include "dune2.h"

/* Numbers of the widgets. */
#define HELP_EXIT_ID        1   /* the exit button */
#define HELP_FIRST_ROW_ID   2   /* of the 13 rows, the hidden one above */
#define HELP_TOP_ROW_ID     3   /* the first row in view */
#define HELP_BAR_ID         15
#define HELP_DOWN_ID        16
#define HELP_UP_ID          17

/* EXACT: the order of these prototypes is the order of the entries of the
 * overlay in its stub segment. */
void far help_open(int alternate);
void far help_poll(void);
int far help_choose(Widget far *row);
void far help_index(int reset);
void far help_read(void);
void far help_draw(int force);
int far help_scroll(Widget far *bar);
void far help_move(int amount);
Text far help_next(Text p);
Text far help_prev(Text p);
void far help_build(void);

/* The initialized data of this file, DS:203A..2051: the three variables
 * below and the two file name patterns written in the routines. */
/* [DS:203A] Nonzero while help_poll handles a key: help_choose then
 * reads a topic chosen twice without a click. */
int help_keyboard = 0;
/* [DS:203C] The topic records, in resource slot 3. */
Text help_names = 0;
/* [DS:2040] The number of the top topic when help_draw last painted. */
int help_prior = 0;

/* EXACT: the file's own uninitialized variables are declared here, from
 * the highest address to the lowest; the order sets their places. */
/* [DS:775D] The record in the top row. */
Text help_first;
/* [DS:7750] Name of the topic file. */
char help_file[13];
/* [DS:774E] Number of the topic in the top row. */
Word help_top;
/* [DS:774C] Row in view (0..10) of the selected topic. */
Word help_selected;
/* [DS:774A] Number of topics listed. */
Word help_count;
/* [DS:7746] The scroll bar. */
Widget far *help_bar;
/* [DS:7742] The arrow below it. */
Widget far *help_down;
/* [DS:773E] The arrow above it. */
Widget far *help_up;
/* [DS:773A] The list of all widgets of the screen. */
Widget far *help_widgets;
/* [DS:7736] The exit button. */
Widget far *help_button;

#include "g_data.h"
#include "g_flow.h"
#include "g_tiles.h"
#include "g_saves.h"
#include "g_widget.h"
#include "g_menus.h"
#include "g_mentat.h"
#include "e_data.h"
#include "e_video.h"
#include "e_text.h"
#include "e_files.h"
#include "e_memory.h"
#include "e_input.h"

/* [32DF:0000] Show the help screen until the exit button is used.
 *
 *   alternate   nonzero: sprites 6 and 7 for the exit button, else 4
 *               and 5. The one caller, help_run, gives 0 */
void far help_open(int alternate)
{
    int page = page_select(PAGE_BACK);
    input_flags_add(INPUT_REPEATS);
    input_queue_reset();
    mentat_open(0, player_house);
    /* The text gives the shortcut key; the second key, 110, is Escape. */
    help_button = widget_create(HELP_EXIT_ID,
                                ui_shortcut_translate(*text_string(STR_EXIT)),
                                200, 168, alternate ? 6 : 4, 5, 1);
    help_button->alternate = 110;
    help_build();
    mouse_hide();
    page_copy_rect(0, 0, 0, 0, 40, 200, PAGE_BACK, PAGE_SCREEN);
    mouse_show();
    help_index(1);
    help_draw(1);
    page_select(PAGE_SCREEN);
    help_poll();
    memory_release(help_button);
    mentat_close();
    scroll_free(help_bar);
    scroll_free_arrow(help_down);
    scroll_free_arrow(help_up);
    help_bar = help_down = help_up = 0;
    input_flags_remove(INPUT_REPEATS);
    page_select(page);
    return; /* EXACT */
}

/* [32DF:0151] The event loop, until the exit button is used. Arrow keys
 * move the selection and scroll the list at its ends, the page keys
 * scroll by eleven, Enter and the space bar choose the selected topic.
 * The numbers are key codes; 8000h marks a clicked widget, 800h a
 * released key.
 *
 * DEFECT: the codes with 400h are never matched, as the mask before the
 * switch clears that bit. */
void far help_poll(void)
{
    register Word key = 0;
    register int i;
    while (key != (0x8000 | HELP_EXIT_ID)) {
        mentat_animate(MENTAT_LISTEN);
        key = ui_list_poll(help_widgets);
        if (key & KEY_RELEASED) key = 0;
        if (key == (0x8000 | HELP_EXIT_ID)) break;
        key &= 0x80ff;
        help_keyboard = 1;
        switch (key) {
        case 0: break;
        case KEY_UP: /* up arrow, keypad 8 */
        case KEY_PAD_8:
        case 0x453:
        case 0x460:
            if (help_selected)
                help_choose(ui_widget_find(
                    help_widgets, help_selected + (HELP_TOP_ROW_ID - 1)));
            else
                scroll_up(help_bar->next);
            break;
        case KEY_DOWN: /* down arrow, keypad 2 */
        case KEY_PAD_2:
        case 0x454:
        case 0x462:
            if (help_selected < 10)
                help_choose(ui_widget_find(
                    help_widgets, help_selected + HELP_TOP_ROW_ID + 1));
            else
                scroll_down(help_bar->next);
            break;
        case KEY_PAGE_UP: /* page up */
        case KEY_PAD_9:
        case 0x455:
        case 0x465:
            for (i = 0; i < 11; i++)
                scroll_up(help_bar->next);
            break;
        case KEY_PAGE_DOWN: /* page down */
        case KEY_PAD_3:
        case 0x456:
        case 0x467:
            for (i = 0; i < 11; i++)
                scroll_down(help_bar->next);
            break;
        case KEY_MOUSE_LEFT: /* the left button's key */
            if (game_config.mouse == 1) break;
            /* fall through */
        case KEY_ENTER: /* Enter, space */
        case KEY_SPACE:
        case KEY_ALT | KEY_ENTER:
        case 0x43d:
            help_choose(ui_widget_find(
                    help_widgets, help_selected + HELP_TOP_ROW_ID));
            break;
        default: break; /* EXACT */
        }
        help_keyboard = 0;
    }
}

/* The two ways this file sets the colour of a row. */
/* DEFECT (original-defects-notes.txt, 32DF:0300): COLOR sets ink,
 * pressed_ink and the byte +2C, which nothing reads, where TITLE_COLOR
 * below sets ink, pressed_ink and selected_ink. */
#define COLOR(p, c) (p)->ink = (p)->pressed_ink = (p)->unused_ink[0] = (c)
/* [32DF:0300] The routine of the rows. A row is notified also while the
 * pointer only stands on it with the button up (WIDGET_LEFT_UP), so the
 * pointer on another row moves the selection to it; a press on the
 * selected topic, or a key, reads it.
 * The member `text` of a row holds '1' for a topic, '0' for a heading.
 *
 *   returns  0 after a topic was read, else 1 */
int far help_choose(Widget far *row)
{
    Widget far *old;
    register Word current = help_selected + HELP_TOP_ROW_ID;
    if (row->id != current) {
        old = ui_widget_find(help_widgets, current);
        ui_widget_deselect(row, 0);
        ui_widget_deselect(old, 0);
        if (old->text == '1') {
            COLOR(old, 15);
            ui_widget_draw(old);
        }
        if (row->text == '1') {
            COLOR(row, 8);
            ui_widget_draw(row);
        }
        help_selected = row->id - 3U; /* from HELP_TOP_ROW_ID */
    } else if (((row->state & (WIDGET_LEFT_PRESS | WIDGET_RIGHT_PRESS)) ||
                help_keyboard) &&
               row->text == '1') {
        ui_widget_deselect(row, 0);
        help_read();
        help_draw(1);
        /* Queue the release of both mouse buttons. */
        input_event_helper(0x841);
        input_event_helper(0x842);
        return 0;
    }
    return 1;
}

/* [32DF:041D] Load the topic records of the player's house and blank out
 * those of later campaign stages.
 *
 *   reset   nonzero: also start at the top of the list and make the file
 *           name */
void far help_index(int reset)
{
    long size, used;
    Text p;
    int length;
    register Word i;
    register int file;
    if (reset) {
        help_names = resource_slot(SLOT_BACK);
        help_top = 0;
        help_selected = 0;
        sprintf(help_file, "MENTAT%c", *house_info[player_house].name);
        strcpy(help_file, language_file_name(help_file));
    }
    file = chunk_open(help_file);
    size = chunk_read(file, CHUNK_NAME, help_names, page_sizes[SLOT_BACK]);
    chunk_close(file);
    used = 0;
    help_count = 0;
    p = help_names;
    while (used < size) {
        length = (Byte)*p;
        used += length;
        if ((Byte)p[length - 1] > campaign_level + 1) {
            while (length--)
                *p++ = 0;
        } else {
            p[length - 1] = length;
            p += length;
            help_count++;
        }
    }
    /* Blanked records are zero bytes; skip those at the start. */
    help_first = help_names;
    while (!*help_first)
        help_first++;
    for (i = 0; i < help_top; i++)
        help_first = help_next(help_first);
}

/* [32DF:059B] Let the advisor present the selected topic, then build the
 * list again (resource slot 3, which holds the topic records, is used for
 * the article).
 *
 * An article is "name*caption\ftext" or "name?caption\ftext": name of a
 * movie, '*' to repeat it, the caption and, after a form feed, the text
 * for the strip. For a topic with '0' at +5 the first character of the
 * article is a number; the movie is then the briefing picture of the
 * scenario and the text is entry 4 * stage + 4 + number of TEXTx. */
void far help_read(void)
{
    Text title, text, compressed, movie;
    int loop;
    Text entry;
    long offset;
    int mission;
    long far *field;
    struct {
        long count, expanded, packed;
    } info;
    register int handle, index = help_selected;
    /* Find the record of the topic. */
    entry = help_first;
    while (index--)
        entry = help_next(entry);
    mission = entry[5] == '0';
    field = (long far *)(entry + 1);
    offset = long_swap_bytes(*field);
    /* How much to read. */
    handle = chunk_open(help_file);
    chunk_read(handle, CHUNK_INFO, &info, 12);
    chunk_close(handle);
    info.expanded = long_swap_bytes(info.expanded);
    info.packed = long_swap_bytes(info.packed);
    /* The article is expanded into the voice buffer. info.packed is
     * the size of the largest packed article of the file. */
    movie = title = audio_voice_buffer;
    compressed = resource_slot(SLOT_BACK);
    handle = file_open(help_file, FILE_READ);
    file_seek(handle, offset, FILE_SEEK_START);
    file_read(handle, compressed, info.packed);
    text_decode(compressed, title);
    text_unescape(title, title); /* v1.07: letters with accents */
    file_close(handle);
    /* Cut the article into movie, caption and text. */
    while (*title != '*' && *title != '?')
        title++;
    loop = *title == '*';
    *title++ = 0;
    if (mission) {
        index = *movie - '0';
        movie = scenario.brief_picture;
        title = 0;
        text = audio_voice_buffer;
        sprintf(text_buffer, "TEXT%c", *house_info[player_house].name);
        help_text(language_file_name(text_buffer),
                  (int)(((Word)campaign_level << 2) + 4) + index, text,
                  audio_voice_capacity);
        text_unescape(text, text); /* v1.07: letters with accents */
    } else {
        text = title;
        while (*text && *text != 12) /* form feed */
            text++;
        if (*text) *text++ = 0;
    }
    /* Present it, then bring the list back. */
    mentat_speak(movie, title, text, loop, help_button);
    ui_widget_deselect(help_button, 0);
    help_index(0);
    help_build();
    help_draw(1);
}

#define TITLE_COLOR(p, c) (p)->ink = (p)->pressed_ink = (p)->selected_ink = (c)
/* [32DF:081F] Paint the eleven rows in view and the scroll bar in window
 * 8, on the back page, and copy it to the screen.
 *
 *   force   nonzero paints even when the top topic has not changed */
void far help_draw(int force)
{
    Widget far *row;
    Text entry;
    int page;
    register Word i;
    if (!force && help_top == help_prior) return;
    help_prior = help_top;
    page = page_select(PAGE_BACK);
    window_select_clear(8);
    mentat_detail(PAGE_BACK);
    /* The title of the list. */
    text_format_draw(text_string(STR_SELECT_SUBJECT), (window_x << 3) + 16,
                     window_y + 2, 12, 0, TEXT_FONT_DEFAULT | TEXT_PLAIN);
    text_format_draw(0, 0, 0, 0, 0, TEXT_FONT_SMALL | TEXT_PLAIN);
    row = ui_widget_find(help_widgets, HELP_TOP_ROW_ID);
    entry = help_first;
    for (i = 0; i < 11; i++) {
        row->image[0] = row->image[1] = row->image[2] = entry + 7;
        /* A heading is not indented; the selected topic has its own
         * colour. */
        if (entry[6] == '0') {
            row->x = 16;
            TITLE_COLOR(row, 11);
            row->text = '0';
        } else {
            row->x = 24;
            row->text = '1';
            if (i == help_selected)
                TITLE_COLOR(row, 8);
            else
                TITLE_COLOR(row, 15);
        }
        ui_widget_deselect(row, 0);
        ui_widget_draw(row);
        row = row->next;
        entry = help_next(entry);
    }
    scroll_set(ui_widget_find(help_widgets, HELP_BAR_ID), help_count, 11,
               help_top);
    ui_widget_draw(ui_widget_find(help_widgets, HELP_DOWN_ID));
    ui_widget_draw(ui_widget_find(help_widgets, HELP_UP_ID));
    mouse_hide();
    page_copy_rect(window_x, window_y, window_x, window_y, window_width,
                   window_height, PAGE_BACK, PAGE_SCREEN);
    mouse_show();
    page_select(page);
    return; /* EXACT */
}

/* [32DF:0A5E] Called by the scroll bar whenever it is drawn or set.
 *
 * ORIGINAL: declared int, returns nothing in particular. */
int far help_scroll(Widget far *bar)
{
    help_move(scroll_get(bar) - help_top);
    help_draw(0);
    return; /* EXACT */
}

/* [32DF:0A85] Move the top of the list by a signed number of topics,
 * stopping at its ends. */
void far help_move(register int amount)
{
    if (amount > 0) {
        if (amount + help_top + 11 > help_count)
            amount = help_count - (help_top + 11);
        help_top += amount;
        while (amount--)
            help_first = help_next(help_first);
    } else if (amount < 0) {
        amount = -amount;
        if ((int)help_top - amount < 0) amount = help_top;
        help_top -= amount;
        while (amount--)
            help_first = help_prev(help_first);
    }
}

/* [32DF:0B0D] The record after p; blanked records are skipped. */
Text far help_next(Text p)
{
    p += (Byte)*p;
    while (!*p)
        p++;
    return p;
}

/* [32DF:0B35] The record before p: the byte in front of a record, past
 * any blanked ones, is the length of that record. */
Text far help_prev(Text p)
{
    while (!*--p)
        ;
    return p - (*p - 1);
}

/* [32DF:0B5E] Build the widgets anew: 13 rows in resource slot 5, of
 * which the first and last are disabled, the scroll bar with its two
 * arrows, and the exit button at the end of the list. */
void far help_build(void)
{
    Widget far *row, far *arrow;
    register Word i;
    register int y;
    if (help_bar) scroll_free(help_bar);
    if (help_down) scroll_free_arrow(help_down);
    if (help_up) scroll_free_arrow(help_up);
    help_widgets = 0;
    y = 8;
    row = (Widget far *)resource_slot(SLOT_WORK);
    memset(row, 0, 13 * sizeof(*row));
    for (i = 0; i < 13; i++) {
        row->id = (int)i + HELP_FIRST_ROW_ID;
        row->flags =
            (WIDGET_LEFT_PRESS | WIDGET_LEFT_UP | WIDGET_RIGHT_PRESS);
        row->click = help_choose;
        row->image[0] = row->image[1] = row->image[2] = "";
        row->normal = WIDGET_DRAW_TEXT;
        row->unused_0d = 1;
        row->state = 0;
        row->x = 24;
        row->y = y;
        row->width = 136;
        row->height = 8;
        row->parent = 8;
        if (help_widgets)
            help_widgets = ui_list_append(help_widgets, row);
        else
            help_widgets = row;
        y += 8;
        row++;
    }
    row--;
    ui_widget_disable(help_widgets);
    ui_widget_disable(row);
    row++;
    help_bar = scroll_create(HELP_BAR_ID, 8, 168, 24, 8, 72, help_scroll);
    help_widgets = ui_list_append(help_widgets, help_bar);
    row++;
    row++;
    help_down = arrow =
        scroll_arrow(HELP_DOWN_ID, 0, 168, 96, sprites[12], sprites[13],
                     ui_widget_find(help_widgets, HELP_BAR_ID), 1);
    arrow->shortcut = 0;
    arrow->alternate = 0;
    arrow->parent = 8;
    help_widgets = ui_list_append(help_widgets, arrow);
    row++;
    help_up = arrow =
        scroll_arrow(HELP_UP_ID, 0, 168, 16, sprites[10], sprites[11],
                     ui_widget_find(help_widgets, HELP_BAR_ID), 0);
    arrow->shortcut = 0;
    arrow->alternate = 0;
    arrow->parent = 8;
    help_widgets = ui_list_append(help_widgets, arrow);
    help_widgets = ui_list_append(help_widgets, help_button);
    ui_widget_draw(help_button);
    return; /* EXACT */
}
