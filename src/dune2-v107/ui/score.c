/* The results of a mission that was won, and the Hall of Fame: the eight
 * best scores, kept in the file SAVEFAME.DAT.
 *
 * FBOV row 211, stub segment 3318, 0000..15BE. One original source file;
 * the names are assigned, not historical.
 *
 * Main data
 *   Entry         a row of the Hall of Fame, 16 bytes. The table is read
 *                 into slot 5, which has room for the copy that
 *                 fame_insert makes behind it
 *   fame_ranks    the ranks and the scores that end them (globals.c)
 *   fame_channel  the byte of palette_active that fame_blink changes: one
 *                 of the three parts of colour 255, which has the colour
 *                 of the player's house on these screens
 *
 * How the routines relate
 *   results  fame_results is called when a level is won. fame_score works
 *            out the points, fame_heading and fame_label draw the page,
 *            the routine itself lets the bars grow and then calls
 *            fame_open
 *   table    fame_open, also called from the main menu, reads the file,
 *            has fame_insert find a place for the score and fame_table
 *            draw the list, lets the player type a name, writes the file
 *            and polls the two buttons of fame_buttons
 *   colour   every wait calls fame_blink; v1.07: but the one for the
 *            buttons of the table
 *
 * Build: bcc -ml -d.
 * EXACT: -d (merge equal strings) is needed; the file name and "%u" are
 * used several times and stored once. */

#include <string.h>
#include <stdio.h>
#include "dune2.h"

/* A row of the Hall of Fame, 16 bytes.
 * v1.07: the name has 5 letters and its 0; it had 25, in a row of 36
 * bytes. */
typedef struct Entry {
    char name[6];
    int score; /* +06 */
    int rank;  /* +08 row of fame_ranks */
    int stage; /* +0A campaign_level */
    int owner; /* +0C house */
    int total; /* +0E never read, see fame_insert */
} Entry;
typedef Entry far *Table;

/* The uninitialized data of this file, DS:7928..795A.
 * EXACT: defined in front of the declaration headers, highest address first;
 * the compiler lays these out in the reverse order of their first
 * declaration (dune2.h). */
Byte fame_saved[40]; /* [DS:7933] bevel_colors while the buttons exist */
Bytes fame_channel;  /* [DS:792F] the byte that blinks */
int fame_minutes;    /* [DS:792D] duration of the mission */
Byte fame_old[3];    /* [DS:792A] what goes back into colour 255;
                      * v1.07: always 0 */
int fame_done;       /* [DS:7928] a button has ended the Hall of Fame */

/* The initialized data of this file, DS:27F2..281F; the string literals
 * follow. */

/* [DS:27F2] The frame colours of the buttons, in place of bevel_colors:
 * five styles of fill, lower, upper and corner colour. */
Word fame_colors[20] = {226, 228, 228, 228, 116, 226, 105, 116, 116, 105,
                        226, 116, 233, 235, 232, 233, 233, 232, 235, 233};
int fame_step = 1;      /* [DS:281A] direction of the blinking, 1 or -1 */
long fame_deadline = 0; /* [DS:281C] tick of the last step + 2 */

/* The public routines of this file.
 * EXACT: declared here, in front of the declaration headers and in this
 * order; it is the order of the entries of the overlay. */
void far fame_results(Word allied_units_lost, Word enemy_units_lost,
                      Word allied_structures_lost, Word enemy_structures_lost,
                      Word allied_spice, Word enemy_spice, int points,
                      int owner);
void far fame_open(int score);
Widget far *far fame_buttons(Table entries);
void far fame_release(Widget far *head);
int far fame_clear(Widget far *b);
int far fame_close(Widget far *b);
void far fame_heading(int score, int hall);
void far fame_label(Text text, int top);
void far fame_rank_text(int score, int reveal);
int far fame_rank(int score);
int far fame_score(int points, Word far *allies, Word far *enemies, int owner);
int far fame_insert(Table entries, int score);
int far fame_table(Table entries, int show);
void far fame_wait(int ticks);
int far fame_blink(void);
void far fame_pack(Table entries);
void far fame_unpack(Table entries);

#include "g_data.h"
#include "g_flow.h"
#include "g_units.h"
#include "g_struct.h"
#include "g_houses.h"
#include "g_widget.h"
#include "g_menus.h"
#include "g_mentat.h"
#include "g_scenes.h"
#include "g_sounds.h"
#include "e_data.h"
#include "e_video.h"
#include "e_text.h"
#include "e_files.h"
#include "e_memory.h"
#include "e_input.h"
#include "e_time.h"

/* The text styles of these screens. */
#define SMALL_CENTRED (TEXT_CENTRED | TEXT_SHADOW | TEXT_FONT_SMALL)
#define SMALL_RIGHT (TEXT_RIGHT | TEXT_SHADOW | TEXT_FONT_SMALL)
#define NORMAL_LEFT (TEXT_SHADOW | TEXT_FONT_DEFAULT)
#define NORMAL_CENTRED (TEXT_CENTRED | TEXT_SHADOW | TEXT_FONT_DEFAULT)
#define NORMAL_RIGHT (TEXT_RIGHT | TEXT_SHADOW | TEXT_FONT_DEFAULT)

/* The file of the Hall of Fame and its table: 8 records of 16 bytes.
 * v1.07: a file that v1.0 wrote has records of 36 bytes; nothing tells
 * the two apart. */
#define FAME_FILE "SAVEFAME.DAT"
#define FAME_ROWS 8
#define FAME_BYTES 128
#define NAME_BYTES 6

/* v1.07: the most spice that is counted and shown. */
#define SPICE_MAXIMUM 65000U

/* In place of a score: show the Hall of Fame, there is nothing to add. */
#define NO_SCORE (-1)

/* The colour that blinks and its place in a palette. */
#define BLINK_COLOR 255
#define BLINK_BYTES (BLINK_COLOR * 3)

/* The flags of the two buttons: they act when a mouse button comes up. */
#define BUTTON_FLAGS                                                          \
    (WIDGET_LEFT_RELEASE | WIDGET_RIGHT_RELEASE | WIDGET_KEEPS_CAPTURE |      \
     WIDGET_CLICKS_ONLY | WIDGET_SHOWS_PRESS | WIDGET_0080)

/* The width of a text in pixels.
 * EXACT: unsigned, for the comparisons and shifts it stands in. */
#define WIDTH(id) (unsigned)string_width(text_string(id))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define MIN(a, b) ((a) < (b) ? (a) : (b))

/* The window in which the name is typed. */
#define NAME_WINDOW 19
#define EDIT screen_windows[NAME_WINDOW]

/* [3318:0000] Show the results of a mission: score, time, rank and, for
 * spice, units and (not in mission 1) buildings, a bar for the player and
 * one for the enemy that grow together with their numbers. A key then
 * leads to the Hall of Fame.
 *
 *   points  the score of the mission so far; fame_score adds to it
 *   owner   the house of the player */
void far fame_results(Word allied_units_lost, Word enemy_units_lost,
                      Word allied_structures_lost, Word enemy_structures_lost,
                      Word allied_spice, Word enemy_spice, int points,
                      int owner)
{
    int side, x;
    Word width, a, b, value, total, step;
    int ink, page, rows, origin;
    Word available;
    struct {
        Word count, step;
    } bars[6];
    register int y, i;

    /* Work out the time and the score. */
    fame_minutes = (clock_game_ticks - scenario_start_ticks) / 3600L + 1;
    points = fame_score(points, &allied_spice, &enemy_spice, owner);
    rows = scenario_number == 1 ? 2 : 3; /* bar groups */
    /* v1.07: two divisions by 1 that did nothing are gone. */
    /* Draw the page, still without the rank and the bars, and show it. */
    mouse_hide();
    ui_state_transition(UI_MODE_OFF);
    page = page_select(PAGE_BACK);
    fame_heading(points, 0);
    fame_label(text_string(STR_SPICE_HARVESTED_BY), 83);
    fame_label(text_string(STR_UNITS_DESTROYED_BY), 119);
    if (scenario_number != 1)
        fame_label(text_string(STR_BUILDINGS_DESTROYED_BY), 155);
    /* The bars start to the right of "You:" and "Enemy:". */
    width = MAX(WIDTH(STR_YOU), WIDTH(STR_ENEMY));
    origin = width + 19;
    available = 261 - origin;
    for (i = 0; i < rows; i++) {
        text_format_draw(text_string(STR_YOU), origin - 4, i * 36 + 92, 15, 0,
                         SMALL_RIGHT);
        text_format_draw(text_string(STR_ENEMY), origin - 4, i * 36 + 101, 15,
                         0, SMALL_RIGHT);
    }
    audio_sequence_select(MUSIC_BATTLE_1 + random_range(0, 5));
    page_copy_rect(0, 0, 0, 0, 40, 200, PAGE_BACK, PAGE_SCREEN);
    input_queue_reset();
    /* What each bar shows. */
    bars[0].count = allied_spice;
    bars[1].count = enemy_spice;
    bars[2].count = enemy_units_lost; /* the player's bar */
    bars[3].count = allied_units_lost;
    bars[4].count = enemy_structures_lost;
    bars[5].count = allied_structures_lost;
    /* The step is what one pixel of a bar stands for: 1, or more if the
     * longer bar of the group would not fit. */
    for (i = 0; i < rows * 2; i += 2) {
        a = bars[i].count;
        b = bars[i + 1].count;
        a = MIN(a, SPICE_MAXIMUM); /* v1.07: 65000, was 64000 */
        b = MIN(b, SPICE_MAXIMUM);
        bars[i].count = a;
        bars[i + 1].count = b;
        width = MAX(a, b);
        if (width > available) {
            bars[i].step = width / available + 1;
            bars[i + 1].step = width / available + 1;
        } else {
            bars[i].step = 1;
            bars[i + 1].step = 1;
        }
    }
    /* Reveal the rank. */
    fame_wait(45);
    fame_rank_text(points, 1);
    fame_wait(45);
    /* Let the bars grow one after the other, the player's first in each
     * group. */
    for (i = 0; i < rows; i++) {
        fame_blink();
        for (side = 0; side < 2; side++) {
            fame_blink();
            if (side == 0) /* EXACT: not a conditional expression */
                ink = BLINK_COLOR;
            else
                ink = 209;
            x = origin;
            y = i * 36 + side * 9 + 93;
            total = bars[i * 2 + side].count;
            step = bars[i * 2].step;
            for (value = 0; value < total; value = value + step) { /* EXACT */
                rectangle_fill(271, y, 303, y + 5, 226);
                text_format_draw("%u", 287, y - 1, 20, 0, SMALL_CENTRED,
                                 value);
                fame_blink();
                clock_countdown = 1;
                /* A column of the bar and its shadow. */
                line_draw(x, y, x, y + 5, ink);
                x++;
                line_draw(x, y + 1, x, y + 6, 12);
                rectangle_copy(origin, y, origin, y, 304, 7, PAGE_BACK,
                               PAGE_SCREEN);
                driver_sequence_play(EFFECT_CREDIT_UP);
                fame_wait(clock_countdown);
            }
            /* The bar is complete: its number turns white. */
            rectangle_fill(271, y, 303, y + 5, 226);
            text_format_draw("%u", 287, y - 1, 15, 0, SMALL_CENTRED, total);
            rectangle_copy(origin, y, origin, y, 304, 7, PAGE_BACK,
                           PAGE_SCREEN);
            driver_sequence_play(EFFECT_SCORE_BAR_END);
            fame_wait(12);
        }
        fame_wait(60);
    }
    /* Wait for a key, then go on to the Hall of Fame. */
    mouse_show();
    input_queue_reset();
    do {
        fame_blink();
    } while (!input_ascii_poll());
    input_queue_reset();
    fame_open(points);
    memcpy(palette_active + BLINK_BYTES, fame_old, 3);
    page_select(page);
    driver_fade_b();
}

/* [3318:0572] The Hall of Fame. A score that has a place in the table is
 * put in, and the player types a name for it; an empty name is not
 * accepted. Ends with one of the two buttons.
 *
 *   score  the points, or NO_SCORE to look at the table only: then
 *          nothing happens if there is no file yet
 *
 * DEFECT: when the routine returns early because an empty file could not
 * be written, the pointer stays hidden.
 * v1.07: it no longer does when there is no file. */
void far fame_open(register int score)
{
    int width;
    Table entries, placed;
    int position;
    long written;
    Widget far *buttons;
    Text end;
    int page;
    Window saved;
    int handle;
    mouse_hide();
    if (score == NO_SCORE) {
        if (!file_find(FAME_FILE)) {
            mouse_show(); /* v1.07: the pointer comes back */
            return;
        }
        fame_minutes = 0;
    }
    /* Read the table; make an empty file first if there is none. */
    entries = resource_slot(SLOT_WORK);
    if (!file_find(FAME_FILE)) {
        memset(entries, 0, FAME_BYTES);
        fame_pack(entries);
        handle = file_open(FAME_FILE, FILE_WRITE);
        written = file_write(handle, entries, FAME_BYTES);
        file_close(handle);
        if (written != FAME_BYTES) return;
    }
    /* v1.07: one call in place of open, read and close. */
    resource_read_file(FAME_FILE, entries, FAME_BYTES);
    fame_unpack(entries);
    /* Put the score into the table and show it. */
    fame_heading(score, 1);
    /* v1.07: not called to look at the table only. */
    if (score == NO_SCORE)
        position = 0;
    else
        position = fame_insert(entries, score);
    width = fame_table(entries, 0);
    page_copy_rect(0, 0, 0, 0, 40, 200, PAGE_BACK, PAGE_SCREEN);
    /* Let the player type a name, and write the file. */
    if (position) {
        placed = &entries[position - 1];
        /* The window for the name lies over the empty row. */
        memcpy(&saved, &EDIT, sizeof saved);
        EDIT.x = 4;
        EDIT.y = 90 + (position - 1) * 11;
        EDIT.width = width >> 3;
        EDIT.height = 11;
        EDIT.ink = 6;
        EDIT.paper = pixel_read(8, 80);
        text_format_draw(0, 0, 0, 0, 0, NORMAL_LEFT);
        while (!*placed->name) {
            page = page_select(PAGE_SCREEN);
            window_select_clear(NAME_WINDOW);
            page_select(page);
            edit_run(placed->name, NAME_BYTES - 1, NAME_WINDOW, 0, fame_blink,
                     0);
            if (*placed->name) {
                /* Cut off blanks at the end. */
                end = placed->name + (strlen(placed->name) - 1);
                while ((Byte)*end <= ' ' && end >= placed->name)
                    *end-- = 0;
            }
        }
        memcpy(&EDIT, &saved, sizeof saved);
        fame_table(entries, 1);
        fame_pack(entries);
        handle = file_open(FAME_FILE, FILE_WRITE);
        written = file_write(handle, entries, FAME_BYTES);
        file_close(handle);
    }
    /* Wait for one of the two buttons. */
    mouse_show();
    buttons = fame_buttons(entries);
    input_queue_reset();
    page_select(PAGE_SCREEN);
    fame_done = 0;
    do {
        /* v1.07: colour 255 does not blink here any more. */
        ui_list_poll(buttons);
    } while (!fame_done);
    fame_release(buttons);
    input_queue_reset();
    /* v1.07: colour 255 is left alone when the table was only looked at. */
    if (score != NO_SCORE) memcpy(palette_active + BLINK_BYTES, fame_old, 3);
}

/* [3318:08CD] Make the buttons Clear List and Resume Game, equally wide,
 * and return them as a list. Their colours are set in bevel_colors;
 * fame_release puts the old ones back. */
Widget far *far fame_buttons(Table entries)
{
    Widget far *button, far *head;
    register int width;
    memcpy(fame_saved, bevel_colors, sizeof(fame_saved));
    memcpy(bevel_colors, fame_colors, sizeof(fame_colors));
    width = MAX(WIDTH(STR_CLEAR_LIST), WIDTH(STR_RESUME_GAME_2)) + 6;
    head = button = widget_create(100, *text_string(STR_CLEAR_LIST),
                                  160 - (width + 18), 180,
                                  WIDGET_IMAGE_TEXT_BUTTON, STR_CLEAR_LIST, 0);
    button->width = width;
    button->height = 10;
    button->click = fame_clear;
    button->flags = BUTTON_FLAGS;
    button->data = entries;
    button = widget_create(101, *text_string(STR_RESUME_GAME_2), 178, 180,
                           WIDGET_IMAGE_TEXT_BUTTON, STR_RESUME_GAME_2, 0);
    button->width = width;
    button->height = 10;
    button->click = fame_close;
    button->flags = BUTTON_FLAGS;
    button->data = entries;
    head = ui_list_insert(head, button); /* EXACT: through the variable */
    return head;
}

/* [3318:0A6F] Free the list of buttons and restore bevel_colors. */
void far fame_release(Widget far *head)
{
    Widget far *p;
    while (head) {
        p = head;
        head = head->next;
        memory_release(p);
    }
    memcpy(bevel_colors, fame_saved, sizeof(fame_saved));
}

/* [3318:0AC2] Click on Clear List: ask, then empty the table, remove the
 * file and end the Hall of Fame. */
int far fame_clear(Widget far *b)
{
    if (menu_confirm_dialog(STR_ARE_YOU_SURE_CLEAR_SCORES)) {
        memset(b->data, 0, FAME_BYTES);
        if (file_find(FAME_FILE)) file_remove(FAME_FILE);
        fame_table(b->data, 1);
        fame_done = 1;
    }
    ui_widget_deselect(b, 0);
    return 1;
}

/* [3318:0B3E] Click on Resume Game: end the Hall of Fame. */
int far fame_close(Widget far *b)
{
    fame_done = 1;
    return 1;
}

/* [3318:0B4E] Draw the background of either screen on the back page, with
 * the crest of the player's house on both sides and the upper lines, and
 * give colour 255 the colour of the house for the blinking.
 *
 *   score  the points; NO_SCORE writes "Hall of Fame" in place of score
 *          and time
 *   hall   1: the page of the Hall of Fame, with the area of the table
 *          cleared; 0: the page of the results, with a panel for each bar
 *          group
 *
 * v1.07: two defects are gone. Colour and channel have a value without a
 * house too, as in the main menu. And fame_old is no longer read through
 * fame_channel before that is set. But nothing fills fame_old now, so that
 * the routines that put it back into colour 255 write black. */
void far fame_heading(int score, int hall)
{
    int page, color, channel;
    Text zero;
    register int points = score; /* EXACT: a copy */
    register int crest;
    page = page_select(PAGE_BACK);
    picture_load("FAME.CPS", SLOT_BACK, SLOT_BACK, graphics_palette, 1);
    if (player_house < HOUSE_HARKONNEN || player_house > HOUSE_ORDOS)
        crest = 1; /* v1.07: Harkonnen on the left, Atreides on the right;
                    * it was 8, Atreides and Ordos */
    else
        crest = (player_house * 56 + 8) >> 3;
    page_copy_rect(crest, 136, 0, 8, 7, 56, PAGE_BACK, PAGE_BACK);
    if (player_house < HOUSE_HARKONNEN || player_house > HOUSE_ORDOS)
        crest += 7;
    page_copy_rect(crest, 136, 33, 8, 7, 56, PAGE_BACK, PAGE_BACK);
    rectangle_fill(8, 136, 175, 191, pixel_read(8, 80));
    if (hall == 1) {
        rectangle_fill(8, 80, 311, 191, pixel_read(8, 80));
        if (points != NO_SCORE) fame_rank_text(points, 0);
    } else {
        rectangle_copy(8, 80, 8, 116, 304, 36, PAGE_BACK, PAGE_BACK);
        if (scenario_number != 1)
            rectangle_copy(8, 80, 8, 152, 304, 36, PAGE_BACK, PAGE_BACK);
    }
    if (points != NO_SCORE) {
        sprintf(text_buffer, text_string(STR_TIME_H_M), fame_minutes / 60,
                fame_minutes % 60);
        if (fame_minutes < 60) {
            /* Take out the "0h". */
            zero = strchr(text_buffer, '0');
            while (*zero != ' ')
                strcpy(zero, zero + 1);
        }
        text_format_draw(text_string(STR_SCORE), 72, 15, 15, 0, NORMAL_LEFT,
                         points);
        text_format_draw(text_buffer, 248, 15, 15, 0, NORMAL_RIGHT);
        text_format_draw(text_string(STR_YOU_HAVE_ATTAINED_THE_RANK), 160, 38,
                         15, 0, NORMAL_CENTRED);
    } else
        text_format_draw(text_string(STR_HALL_OF_FAME_2), 160, 15, 15, 0,
                         NORMAL_CENTRED, points);
    /* The channel is the part of the colour that blinks: 0 red, 1 green,
     * 2 blue. */
    switch (player_house) {
    case HOUSE_HARKONNEN:
        color = 149;
        channel = 0;
        break;
    case HOUSE_ATREIDES:
    default: /* v1.07: without a house, the values of Atreides */
        color = 165;
        channel = 2;
        break;
    case HOUSE_ORDOS:
        color = 181;
        channel = 1;
        break;
    }
    /* v1.07: fame_old was filled here. */
    fame_channel = palette_active + BLINK_BYTES;
    memcpy(fame_channel, palette_active + color * 3, 3);
    fame_channel += channel;
    if (!hall) fame_blink();
    page_select(page);
}

/* [3318:0E99] Write the title of a bar group into the frame of its panel:
 * centred on the screen, on a rectangle in the colour found there.
 * The first call selects the font, so that the width is right. */
void far fame_label(Text text, int top)
{
    register int y = top; /* EXACT: a copy */
    register int half;
    text_format_draw(0, 0, 0, 0, 0, SMALL_CENTRED);
    /* EXACT: two statements. */
    half = string_width(text);
    half = (half >> 1) + 4;
    rectangle_fill(160 - half, y, 160 + half, y + 6, pixel_read(160, y));
    text_format_draw(text, 160, y, 15, 0, SMALL_CENTRED);
}

/* [3318:0F2B] Write the rank for a score on the current page.
 *
 *   reveal  nonzero: copy the line from the back page to the screen in
 *           shuffled order */
void far fame_rank_text(int score, int reveal)
{
    int rank = fame_rank(score);
    text_format_draw(text_string(fame_ranks[rank].text), 160, 49, 6, 0,
                     NORMAL_CENTRED);
    if (reveal)
        graphics_shuffled_copy(10, 49, 10, 49, 20, 12, PAGE_BACK, PAGE_SCREEN);
}

/* [3318:0F9C] The rank for a score: the first whose limit is above it, or
 * the last. Returns a row of fame_ranks. */
int far fame_rank(int score)
{
    int rank;
    /* v1.07: the number of ranks is a constant, not the variable
     * fame_count. */
    for (rank = 0; rank < FAME_RANKS; rank++)
        if (fame_ranks[rank].limit > score) break;
    rank = MIN(rank, FAME_RANKS - 1);
    return rank;
}

/* [3318:0FD3] The final score of a mission. To the points so far, not
 * less than 0, come a hundredth of the cost of every structure and of the
 * credits of the house, and a point for each minute by which the mission
 * was shorter than 45 minutes for each level.
 *
 *   allies, enemies  the spice harvested; what the harvesters still carry
 *                    is added, times 7
 *
 * scenario_end_check has raised campaign_level already, so the first
 * mission is allowed 45 minutes.
 * v1.07: v1.0 took 36 minutes and one level more, 72 for the first
 * mission. */
int far fame_score(register int points, Word far *allies, Word far *enemies,
                   int owner)
{
    Structure far *building;
    Unit far *unit;
    int target;
    Word allied_load, enemy_load;
    if (points < 0) points = 0;
    for (building = structure_first(0, owner, -1); building;
         building = structure_next(0))
        points += structure_types[building->type].cost / 100;
    /* v1.07: harvesters that are off the map count too; the load of the
     * enemies counts 7 times, not 10; and the sums end at 65000, where
     * they started again at 0. */
    allied_load = enemy_load = 0;
    checks_suspended++;
    for (unit = unit_first(0, -1, UNIT_HARVESTER); unit; unit = unit_next(0))
        if (allied(unit_house(unit), player_house))
            allied_load += unit->load * 7;
        else
            enemy_load += unit->load * 7;
    checks_suspended--;
    if ((long)*enemies + enemy_load > SPICE_MAXIMUM)
        *enemies = SPICE_MAXIMUM;
    else
        *enemies += enemy_load;
    if ((long)*allies + allied_load > SPICE_MAXIMUM)
        *allies = SPICE_MAXIMUM;
    else
        *allies += allied_load;
    points += house_get(owner)->credits / 100;
    points = MAX(points, 0);
    /* v1.07: was (campaign_level + 1) * 36. */
    target = campaign_level * 45;
    if (fame_minutes < target) points += target - fame_minutes;
    return points;
}

/* [3318:10FC] Put a score into the table, in front of the first lower one.
 *
 *   returns  the place, 1 to 8, or 0 if the score is not high enough
 *
 * The rows are moved by way of a copy behind the table: eight rows from
 * the place found, although fewer are left in the table.
 *
 * DEFECT: `total` adds up the first byte of the name 14 times, which has
 * just been set to 0. 14 is the length of the record in front of total. */
int far fame_insert(Table entries, register int score)
{
    int k;
    Text first;
    register int i;
    for (i = 1; i <= FAME_ROWS; entries++, i++) {
        if (entries->score < score) {
            memory_copy(entries, entries + FAME_ROWS, FAME_BYTES);
            memory_copy(entries + FAME_ROWS, entries + 1, FAME_BYTES);
            memset(entries->name, 0, NAME_BYTES);
            entries->score = score;
            entries->owner = player_house;
            entries->rank = fame_rank(score);
            entries->stage = campaign_level;
            first = entries->name;
            entries->total = 0;
            for (k = 0; k < 14; k++) /* v1.07: 34 with the longer name */
                entries->total += *first;
            return i;
        }
    }
    return 0;
}

/* [3318:11E6] Draw the table on the back page, up to the first row without
 * points.
 *
 *   show     nonzero: copy it to the screen
 *   returns  the pixels left for the name in the row that has none yet
 *
 * ORIGINAL: without such a row the result is not set. */
int far fame_table(Table entries, int show)
{
    int space, stage, score, page;
    register int y, i;
    page = page_select(PAGE_BACK);
    rectangle_fill(8, 80, 311, 178, pixel_read(8, 80));
    text_format_draw(0, 0, 0, 0, 0, NORMAL_LEFT);
    score = 320 - ((WIDTH(STR_SCORE_2) >> 1) + 12);
    stage = score - ((WIDTH(STR_BATTLE) >> 1) + (WIDTH(STR_SCORE_2) >> 1) + 8);
    y = 80;
    text_format_draw(text_string(STR_NAME_AND_RANK), 32, y, 8, 0, NORMAL_LEFT);
    text_format_draw(text_string(STR_BATTLE), stage, y, 8, 0, NORMAL_CENTRED);
    text_format_draw(text_string(STR_SCORE_2), score, y, 8, 0, NORMAL_CENTRED);
    y = 90;
    for (i = 1; i <= FAME_ROWS; i++) {
        if (entries->score == 0) break;
        strcpy(text_buffer, entries->name);
        strcat(text_buffer, ", ");
        strcat(text_buffer, house_info[entries->owner].name);
        strcat(text_buffer, " ");
        strcat(text_buffer, text_string(fame_ranks[entries->rank].text));
        if (!*entries->name) {
            /* EXACT: two statements. */
            space = stage - 4;
            space = space - 32 - (unsigned)string_width(text_buffer);
        } else
            text_format_draw(text_buffer, 32, y, 15, 0, NORMAL_LEFT);
        text_format_draw("%u.", 24, y, 15, 0, NORMAL_RIGHT, i);
        text_format_draw("%u", stage, y, 15, 0, NORMAL_CENTRED,
                         entries->stage);
        text_format_draw("%u", score, y, 15, 0, NORMAL_CENTRED,
                         entries->score);
        y += 11;
        entries++;
    }
    if (show) {
        mouse_hide();
        page_copy_rect(1, 80, 1, 80, 38, 100, PAGE_BACK, PAGE_SCREEN);
        mouse_show();
    }
    page_select(page);
    return space;
}

/* [3318:14B0] Wait, and keep the colour blinking. */
void far fame_wait(int ticks)
{
    clock_countdown = ticks;
    do {
        fame_blink();
    } while (clock_countdown);
}

/* [3318:14CE] Move one part of colour 255 up or down between 35 and 63, a
 * step for each three ticks at most. Returns 0, which lets the text entry
 * go on when it calls this routine. */
int far fame_blink(void)
{
    if (fame_deadline < clock_ui_ticks) {
        fame_deadline = clock_ui_ticks + 2;
        if (*fame_channel >= 63)
            fame_step = -1;
        else if (*fame_channel <= 35)
            fame_step = 1;
        *fame_channel += fame_step;
        palette_transfer(palette_active, BLINK_COLOR, BLINK_COLOR);
    }
    return 0;
}

/* [3318:154C] Encode the table for the file. */
void far fame_pack(Table entries)
{
    Bytes p = entries;
    int i;
    for (i = 0; i < FAME_BYTES; i++) {
        *p += i;
        *p++ ^= 0xa7;
    }
}

/* [3318:1585] Decode the table read from the file. */
void far fame_unpack(Table entries)
{
    Bytes p = entries;
    int i;
    for (i = 0; i < FAME_BYTES; i++) {
        *p ^= 0xa7;
        *p -= i;
        p++;
    }
}
