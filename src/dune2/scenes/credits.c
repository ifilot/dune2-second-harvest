/* The end credits: a text that scrolls up the screen while pictures fade
 * in and out beside it, repeated until a key is pressed. finale_show
 * (finale.c) starts them.
 *
 * FBOV row 183, stub segment 3290, 0000..0DD6. One original source file;
 * the names are assigned, not historical.
 *
 * Main data
 *   credits_text    the whole text, in a data segment of its own. It is
 *                   written to the file CREDITS once and read back for
 *                   every pass, because drawing cuts it into strings.
 *   credits_buffer  the copy that is scrolled
 *   credits_shadow  what the screen shows, for page_show_changes
 *   credits_stage, credits_timer   the state of the picture
 *
 * How the routines relate
 *   credits_play frees the game's memory (credits_release, which uses
 *   credits_drop), prepares buffers, palettes and pictures (credits_load)
 *   and calls credits_scroll for one pass of the text after the other.
 *
 * The text: a CR ends a line, the bytes CREDITS_... below control it.
 *
 * Build: bcc -ml -i64 -d.
 * EXACT: -d (merge equal strings) is needed; without it the string
 * "CREDITS" is stored twice. */
#include <string.h>
#include <stdio.h>
#include "dune2.h"

/* Control bytes of the text. */
#define CREDITS_SMALL 1    /* first in a line: small font (text_font1) */
#define CREDITS_LARGE 2    /* first in a line: large font (text_font2) */
#define CREDITS_LEFT 3     /* first: the line ends left of the middle */
#define CREDITS_RIGHT 4    /* first: the line starts right of it */
#define CREDITS_SAME_ROW 5 /* ends a part; the next one stays on the row */

/* credits_stage: what happens to the picture. Each step of the scroll
 * is one step of this cycle as well. */
enum {
    PICTURE_CLEAR,  /* remove the last picture */
    PICTURE_PAUSE,  /* wait without one */
    PICTURE_DRAW,   /* draw the next one */
    PICTURE_FADE_IN,
    PICTURE_HOLD,
    PICTURE_FADE_OUT
};

/* A line of text on the screen. EXACT: x and y are short; with int the
 * sums of the spacing are compiled in another way. */
typedef struct {
    short x, y;
    Text text;
    char end;    /* the byte that was cut off after the text */
    char height; /* of its font */
    char align;  /* 0, CREDITS_LEFT or CREDITS_RIGHT */
} Line;
/* A place for a picture, in the window. */
typedef struct {
    int x, y;
} Spot;

/* The initialized data of this file, DS:129E..12F0, and the text. */
Bytes credits_shadow = 0;         /* [DS:129E] */
Text credits_buffer = 0;          /* [DS:12A2] */
int credits_stage = PICTURE_HOLD, /* [DS:12A6] PICTURE_... */
    credits_timer = 60;           /* [DS:12A8] steps left, or the palette */
int credits_unused = 0;           /* [DS:12AA] no reader */

/* [2A60:0000] The text of the credits, far data. */
/* clang-format off */
char far credits_text[]=
    "\2DUNE II\r"
    "\2The Building of A Dynasty\r"
    "\r\r\r\r\r"
    "\3Produced By:\5\4Brett W. Sperry\r"
    "\r\r"
    "\3Directed By:\5\4Aaron E. Powell\r"
    "\4Lyle J. Hall\r"
    "\r\r"
    "\3Designed By:\5\4Aaron E. Powell\r"
    "\4Joe Bostic\r"
    "\r\r"
    "\3Programmed By:\5\4Joe Bostic\r"
    "\4Scott K. Bowen\r"
    "\r\r"
    "\3Written By:\5\4Donna J. Bundy\r"
    "\4Rick Gush\r"
    "\r\r"
    "\3Art & Animation By:\5\4Aaron E. Powell\r"
    "\4Ren Olsen\r"
    "\4Judith Peterson\r"
    "\4Eric Shults\r"
    "\4Elie Arabian\r"
    "\r\r"
    "\3Audio Directed By:\5\4Paul Mudra\r"
    "\r\r"
    "\3Music & Sound By:\5\4Frank Klepacki\r"
    "\4Dwight Okahara\r"
    "\r\r"
    "\3Digitized Voices By:\5\4Donna J. Bundy\r"
    "\4Frank Klepacki\r"
    "\4Eric Shults\r"
    "\4Glenn Sperry\r"
    "\4Julie Stainer\r"
    "\r\r"
    "\3Quality Assurance By:\5\4Glenn Sperry\r"
    "\4Jesse Clemit\r"
    "\4Matt Collins\r"
    "\4Patrick Collins\r"
    "\4Bill Foster\r"
    "\4Mike Lightner\r"
    "\4Michael S. Glosecki\r"
    "\4Justin Norr\r"
    "\4Eugene Martin\r"
    "\4Noah Tool\r"
    "\4Scott Duckett\r"
    "\4Danny Lewis\r"
    "\r\r"
    "\3Document Coordinator:\5\4Lisa Ballan\r"
    "\r\r"
    "\3Box Design By:\5\4Lauren Rifkin\r"
    "\r\r"
    "\3Manual Design By:\5\4Lisa A. Ballan\r"
    "\4Lisa Marcinko\r"
    "\r\r"
    "\3Special Thanks To:\5\4David Bishop\r"
    "\4David Luehmann\r"
    "\4Marc Cram\r"
    "\r\r"
    "\3 \5\4 \r"
    "\4 \r"
    "\4 \r"
    "\4 \r"
    "\r\r\r"
    "\1DUNE is a trademark of\r"
    "\1Dino De Laurentiis Cooporation\r"
    "\1and licensed by\r"
    "\1MCA/Universal Merchandising, Inc. \r"
    "\1(c) 1984 Dino De Laurentiis Corporation.\r"
    "\1All rights reserved.\r"
    "\1(c) 1992 Westwood Studios, Inc.\r"
    "\1All rights reserved.\r"
    "\1Virgin is a registered trademark of\r"
    "\1Virgin Enterprises, LTD.\r"
    "\r\r\r\r\r\r"
    "\2Thank you for playing\r"
    "\2DUNE II\r"
    "\2The Building of A Dynasty\r"
    "\r\r\r\r\r\r\r\r\r\r\r\r\r\r\r\r\r"
    "\0";
/* clang-format on */

/* EXACT: these prototypes stand before the declaration headers; their order
 * is the order of the entries of the overlay (dune2.h). */
void far credits_play(void);
void far credits_load(void);
void far credits_release(void);
void far credits_drop(int, void far *);
void far credits_mark(int);

#include "g_data.h"
#include "g_flow.h"
#include "g_script.h"
#include "g_tiles.h"
#include "g_scenes.h"
#include "g_sounds.h"
#include "e_data.h"
#include "e_video.h"
#include "e_text.h"
#include "e_files.h"
#include "e_memory.h"
#include "e_input.h"
#include "e_time.h"

/* [3290:0000] Scroll the text once, one pixel every `delay` ticks of
 * clock_ticks, and run the cycle of the pictures (PICTURE_...) along with
 * it. Ends when the last line is near the lower edge of the window and
 * the picture has faded out, or when a key is pressed; the screen is then
 * faded out.
 *
 *   text      the text; it is cut into strings in place
 *   window    number of the screen window the text scrolls in
 *   picture   PAGE_BACK holds the background picture
 *   frame     PAGE_WORK holds the picture with the text over it
 *
 * ORIGINAL: the test for the end compares y, which counts from the top of
 * the window, with the lower edge as a row of the screen. So it holds
 * while the last line is still window_y (24) pixels too low. The text ends
 * with blank lines, and nothing is lost.
 * DEFECT: for the first line, and when no line is left, the record in
 * front of lines[] is read. */
static void far credits_scroll(Text text, int window, int picture, int frame,
                               Word delay)
{
    int i;
    Text start;
    int count = 0;
    Dword time;
    int shape = 0, done = 0;
    int right, middle, bottom;
    short at;
    Spot spots[6];
    Line lines[33];
    int spot = 0;

    window_select(window);
    /* The six places of the pictures: the left and right edge at the
     * top, the middle and the bottom. All are as large as the first. */
    right = (window_width << 3) -
            (int)sprite_width(sprite_select(sprites[shape], 0));
    bottom = window_height - sprite_height(sprite_select(sprites[shape], 0));
    middle = bottom >> 1;
    spot = 0; /* EXACT: set twice */
    spots[spot].x = right;
    spots[spot].y = 0;
    spot++;
    spots[spot].x = 0;
    spots[spot].y = middle;
    spot++;
    spots[spot].x = right;
    spots[spot].y = bottom;
    spot++;
    spots[spot].x = 0;
    spots[spot].y = 0;
    spot++;
    spots[spot].x = right;
    spots[spot].y = middle;
    spot++;
    spots[spot].x = 0;
    spots[spot].y = bottom;
    spot++;
    spot = 0;
    /* The first picture of the cycle is what the screen shows, the map of
     * MAPPLAN.CPS. */
    page_copy_rect(0, 0, 0, 0, 40, 200, PAGE_SCREEN, picture);
    page_copy_rect(0, 0, 0, 0, 40, 200, picture, frame);
    page_show_changes(window_y, window_height, picture, credits_shadow);
    page_select(PAGE_SCREEN);
    time = clock_ticks;
    input_queue_reset();
    do {
        /* Wait until the text may move on by a pixel. */
        while (time > clock_ticks)
            ;
        time = clock_ticks + delay;
        /* Take up new lines while the list is short of them. A line
         * stands an eighth of its height below the one before. */
        while ((unsigned)window_height / 6 + 2 > count && *text) {
            if (count) {
                at = lines[count - 1].y;
                at += lines[count - 1].height + (lines[count - 1].height >> 3);
            } else
                at = window_height;
            /* Cut the line, or the part of one, out of the text. */
            start = text;
            text = strpbrk(text, "\5\r");
            if (!text) text = strchr(start, 0);
            lines[count].end = *text;
            *text = 0;
            if (lines[count].end) text++;
            lines[count].align = 0;
            switch (*start) {
            case CREDITS_LEFT:
            case CREDITS_RIGHT: lines[count].align = *start++; break;
            default: break; /* EXACT */
            }
            /* Its font. */
            if (*start == CREDITS_SMALL) {
                start++;
                font_bind(text_font1);
            } else if (*start == CREDITS_LARGE) {
                start++;
                font_bind(text_font2);
            }
            lines[count].height = font_height;
            /* A left part ends and a right part starts beside the middle
             * of the screen; any other line is centred. */
            switch (lines[count].align) {
            case CREDITS_LEFT:
                lines[count].x = 157 - string_width(start);
                break;
            case CREDITS_RIGHT: lines[count].x = 161; break;
            default:
                lines[count].x = (320 - (unsigned)string_width(start) >> 1) +
                                 1;
                break;
            }
            /* A right part goes up to the row of its left part. */
            if (lines[count - 1].end == CREDITS_SAME_ROW)
                at -= lines[count - 1].height + (lines[count - 1].height >> 3);
            lines[count].y = at;
            lines[count].text = start;
            count++;
        }
        /* One step of the cycle of the pictures. */
        switch (credits_stage) {
        case PICTURE_CLEAR:
            /* Clear the map from both pages the first time. */
            page_clear(picture);
            if (!shape) page_clear(frame);
            credits_stage++;
            credits_timer = 2;
            break;
        case PICTURE_PAUSE:
            if (!credits_timer--) {
                credits_timer = 0;
                credits_stage++;
            }
            break;
        case PICTURE_DRAW:
            if (!sprites[shape]) shape = 0;
            raster_draw(picture, sprite_select(sprites[shape], 0),
                        spots[spot].x, spots[spot].y, window, DRAW_IN_WINDOW);
            credits_timer = 8;
            credits_stage++;
            shape++;
            if (++spot >= 6) spot = 0;
            break;
        case PICTURE_FADE_IN:
            /* From the darkest palette, 8, to the full colours, 0. */
            palette_set(palette_active + PALETTE_BYTES * credits_timer);
            if (!credits_timer--) {
                credits_stage++;
                credits_timer = 20;
            }
            break;
        case PICTURE_HOLD:
            if (!credits_timer--) {
                credits_timer = 0;
                credits_stage++;
            }
            break;
        case PICTURE_FADE_OUT:
            palette_set(palette_active + PALETTE_BYTES * credits_timer);
            if (credits_timer++ >= 8) credits_stage = 0;
            break;
        }
        /* Draw the text over a fresh copy of the picture. Move each
         * line up for the next frame. */
        page_copy_rect(window_x, window_y, window_x, window_y, window_width,
                       window_height, picture, frame);
        for (i = 0; i < count; i++) {
            int top;
            start = lines[i].text;
            at = lines[i].x;
            top = lines[i].y;
            if (top < window_height) {
                page_select(frame);
                font_bind(text_font2);
                if (lines[i].height != font_height) font_bind(text_font1);
                text_draw_backend(lines[i].text, at, top + window_y, 255, 0);
                page_select(PAGE_SCREEN);
            }
            lines[i].y--;
        }
        /* Show what has changed. */
        retrace_wait(1);
        page_show_changes(window_y, window_height, frame, credits_shadow);
        /* The top line has left the window: put the cut byte back and
         * drop the line. */
        if (lines[0].y < -10) {
            lines[0].text += strlen(lines[0].text);
            *lines[0].text = lines[0].end;
            count--;
            memcpy(&lines[0], &lines[1], count * sizeof(Line));
        }
        /* Is the text at its end? */
        if ((unsigned)window_height / 6 + 2 > count &&
            lines[count - 1].y + lines[count - 1].height <
                (unsigned)(window_y + window_height))
            done = 1;
    } while ((!done || credits_stage) && !input_ascii_poll());
    palette_fade(palette_black, 120);
    page_clear(PAGE_SCREEN);
    page_clear(picture);
    page_clear(frame);
    credits_timer = 0;
    credits_stage = PICTURE_CLEAR;
}

/* [3290:0819] The whole of the end credits: write the text to the file
 * CREDITS, show BIGPLAN.CPS, free the game's memory, change to
 * MAPPLAN.CPS, load palettes and pictures and scroll the text again and
 * again until a key is pressed. */
void far credits_play(void)
{
    int i;
    int low, high;
    Bytes remap;
    int first;
    int file;

    file = file_open(language_file_name("CREDITS"), FILE_WRITE);
    file_write(file, credits_text, strlen(credits_text) + 1);
    file_close(file);
    mouse_hide();
    window_select(20);
    picture_load("BIGPLAN.CPS", SLOT_BACK, SLOT_BACK, graphics_palette, 1);
    page_clear(PAGE_SCREEN);
    page_copy_rect(window_x, window_y, window_x, window_y, window_width,
                   window_height, PAGE_BACK, PAGE_SCREEN);
    palette_fade(graphics_palette, 60);
    audio_sequence_select(MUSIC_NONE);
    credits_release();
    audio_sequence_select(MUSIC_CREDITS);
    /* A table that turns the seven colours 144..150 into those of the
     * player's house (16 for each house) and keeps all others. */
    remap = resource_slot(SLOT_WORK);
    for (i = 0; i < 256; i++) {
        remap[i] = i;
        high = i / 16;
        low = i % 16;
        if (high == 9 && low <= 6) remap[i] = (player_house << 4) + low + 0x90;
    }
    picture_load("MAPPLAN.CPS", SLOT_BACK, SLOT_BACK, graphics_palette, 1);
    page_rect_remap(window_x << 3, window_y, window_width << 3, window_height,
                    PAGE_BACK, remap);
    page_rect_dissolve(window_x << 3, window_y, window_width << 3,
                       window_height, PAGE_BACK, PAGE_SCREEN, 1, 0);
    credits_load();
    mouse_hide();
    /* The colour map of the glyphs: entry 2 is colour 12.
     * DEFECT: the string has 12 bytes, glyph_colors_set reads 16. */
    glyph_colors_set((Bytes) "\0\0\14\0\0\0\0\0\0\0\0");
    width_base = -1;
    first = 1;
    palette_set(palette_active);
    do {
        resource_read_file(language_file_name("CREDITS"), credits_buffer,
                           page_sizes[SLOT_SPRITES]);
        if (first)
            first = 0;
        else
            audio_sequence_select(MUSIC_CREDITS);
        credits_scroll(credits_buffer, 20, PAGE_BACK, PAGE_WORK, 6);
    } while (!input_ascii_poll());
    palette_fade(palette_black, 60);
    driver_fade_b();
    page_clear_selected();
}

/* [3290:0A8B] Divide the buffers, make the palettes of the fade and load
 * the pictures.
 *
 * Slot 7 holds the shadow page (320 bytes for each row of the window)
 * and behind it the text. Slot 9 holds the sprite scratch block of 20000
 * bytes and behind it eleven palettes: IBM.PAL, the same scaled by 8/9
 * down to 0/9, and palette_black. Colour 255 stays white in the ten
 * scaled ones, so the text does not fade with the picture. CREDIT1.SHP to
 * CREDIT11.SHP are copied to memory of their own as long as it lasts, and
 * the list in sprites[] ends with a null pointer. */
void far credits_load(void)
{
    Bytes from, out, file;
    void far *far *next;
    long size;
    int value;
    int i, j;

    credits_shadow = resource_slot(SLOT_SPRITES);
    size = 320L * (unsigned)window_height;
    credits_buffer = credits_shadow + size;
    size = page_sizes[SLOT_SPRITES] - size;
    sprite_scratch_block = resource_slot(SLOT_GAME);
    sprite_scratch_set(sprite_scratch_block, 20000);
    palette_active = (Bytes)sprite_scratch_block + 20000;
    resource_read_file("IBM.PAL", palette_active, PALETTE_BYTES);
    out = palette_active;
    for (i = 9; i >= 0; i--) {
        from = palette_active;
        for (j = 0; j < 765; j++) {
            value = *from++;
            value = value * i / 9;
            *out++ = value;
        }
        *out++ = 63;
        *out++ = 63;
        *out++ = 63;
    }
    palette_black = out;
    memset(palette_black, 0, PALETTE_BYTES);
    file = resource_slot(SLOT_BACK);
    next = sprites;
    for (i = 1; i <= 11; i++) {
        sprintf(text_buffer, "CREDIT%d.SHP", i);
        size = resource_read_file(text_buffer, file, 64000L);
        if (memory_largest_free() > size) {
            *next = memory_allocate(size, 0);
            memory_copy(file, *next, size);
            next++;
        }
    }
    *next = 0;
    credits_mark(3);
}

/* [3290:0C92] Free what the game holds (widgets, palette tables, texts,
 * buffers, scripts) to make room for the pictures. */
void far credits_release(void)
{
    Widget far *node;

    credits_mark(1);
    while (player_ui_list) {
        node = player_ui_list;
        player_ui_list = player_ui_list->next;
        memory_release(node);
    }
    credits_drop(97, palette_black);
    credits_drop(98, remap_light);
    credits_drop(99, remap_dark);
    credits_drop(100, palette_active);
    credits_drop(101, message_text);
    credits_drop(102, sprite_scratch_block);
    credits_drop(103, remap_house);
    credits_drop(104, audio_voice_buffer);
    credits_drop(105, text_resource);
    script_storage_release(&build_script);
    script_storage_release(&team_script);
    credits_mark(2);
}

/* [3290:0DB3] Release a block unless the pointer is null. The tag is not
 * used.
 * GUESS: it labelled the block for a memory diagnostic that was compiled
 * out, as did credits_mark. */
void far credits_drop(int tag, void far *pointer)
{
    if (!pointer) return;
    memory_release(pointer);
    return; /* EXACT */
}

/* [3290:0DD1] Does nothing. It is called with 1 and 2 around the freeing
 * and with 3 after the loading. */
void far credits_mark(int step)
{
}
