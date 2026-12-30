/* The strategic map between two missions: it shows which house owns which
 * region, plays the conquests since the last mission, and lets the player
 * choose the region to attack, which decides the next scenario.
 *
 * Overlay, stub segment 3303 (directory row 208), 0000..1396. One
 * original source file; the names are assigned, not historical.
 *
 * Main data
 *   REGIONx.INI     x is the first letter of the house of the player. A
 *                   section GROUPn for each stage n of the campaign has
 *                     ATR, ORD, HAR ...  the regions a house takes, by
 *                                        the first three letters of its
 *                                        name
 *                     TXTr               the caption for region r; v1.07:
 *                                        ENGTXTr, FRETXTr, GERTXTr
 *                     REG1, REG2 ...     what the player may attack:
 *                                        region, arrow, x, y
 *                   PIECES gives x and y of each region on the map, INFO
 *                   the number of regions.
 *   region_owners   the number of regions, then the house of each
 *                   region, -1 for none
 *   region_chosen   the regions the player has attacked, one bit each;
 *                   kept in a saved game
 *
 * How the routines relate
 *   region_map_show does it all. region_load reads the files;
 *   region_history draws the conquests of the earlier stages at once,
 *   region_changes those of the last one with captions; region_choose
 *   offers the arrows, waits for region_hit and lets region_blink flash
 *   the region. The waiting loops call region_cycle, which moves the
 *   colours of the arrows, or region_skip, which looks for Esc.
 *
 * Pages: 2 and 3 are the same memory, and so are 4 and 5, which is slot 5
 * as well. The map is put together on PAGE_BACK. The x and the width of
 * page_copy_rect count 8 pixels.
 *
 * Build: bcc -ml -i64 -d.
 * EXACT: -d is needed. It stores equal strings once, and a string that is
 * the end of another inside it: "%d" in "REG%d", "" in "MAPMACH.CPS". */
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include "dune2.h"

/* The four colours that region_cycle moves. */
#define CYCLE_FIRST     251
#define CYCLE_COLORS    4

/* The part of the screen that shows the map, in pixels. */
#define SCREEN_WIDTH    320
#define MAP_LEFT        8
#define MAP_TOP         24
#define MAP_WIDTH       304
#define MAP_HEIGHT      120

#define CHOICES         20          /* arrows of a stage, at most */

/* The uninitialized data of this file, DS:78F6..7927.
 * EXACT: defined in front of the declaration headers, highest address first;
 * the compiler lays these out in the reverse order of their first
 * declaration (dune2.h). region_colors2 has to follow region_colors in
 * memory: region_cycle reads from one into the other. */
Bytes region_pieces;                /* [DS:7924] PIECES.SHP, the regions */
Bytes region_arrows;                /* [DS:7920] ARROWS.SHP */
Text region_ini;                    /* [DS:791C] the text of REGIONx.INI */
Bytes region_clicks;                /* [DS:7918] the region under each pixel
                                     * of the map */
int far *region_owners;             /* [DS:7914] see above */
unsigned char region_colors2[3 * CYCLE_COLORS]; /* [DS:7908] a copy of */
unsigned char region_colors[3 * CYCLE_COLORS];  /* [DS:78FC] four colours of
                                                 * the player's house */
long region_next;                   /* [DS:78F8] tick of the next cycle */
int region_escape;                  /* [DS:78F6] the player skips the show */

/* The initialized data of this file, DS:26A4..2744; the string literals
 * follow these three. */
Dword region_chosen = 0;            /* [DS:26A4] bit r: region r */
/* v1.07: new, [DS:255C] there. By language, the first letters of the key
 * of a caption in REGIONx.INI; the same table as language_codes. */
char region_languages[5][4] = {"ENG", "FRE", "GER", "ITA", "SPA"};
Dword region_deadline = 0;          /* [DS:26A8] set by region_caption */
int region_phase = 0;               /* [DS:26AC] 0..3, of region_cycle */

/* What the player may attack: a line REGn of REGIONx.INI. */
typedef struct {
    int piece;                      /* the region, 0 when not offered */
    int arrow;                      /* sprite in ARROWS.SHP */
    int x, y;                       /* where the arrow stands on screen */
} Choice;

/* The routines of this file.
 * EXACT: the order of these first declarations is the order of the
 * entries in the stub segment of the overlay. */
int far region_map_show(int group, int animate);
int far region_choose(int group);
int far region_hit(void);
void far region_blink(int piece, Choice far *choices);
void far region_history(int last);
void far region_assign(int house, int group);
void far region_changes(int group);
void far region_piece(int owner, register int piece, int present);
void far region_caption(Text text);
void far region_load(void);
Dword far region_crop(Bytes page);
Dword far region_read(Text name, Bytes dest);
int far region_reset(void);
void far region_mark(int region, int selected);
int far region_marked(int region);
void far region_cycle(void);
int far region_skip(void);

#include "g_data.h"
#include "g_flow.h"
#include "g_saves.h"
#include "g_widget.h"
#include "g_menus.h"
#include "g_mentat.h"
#include "g_scenes.h"
#include "g_sounds.h"
#include "e_data.h"
#include "e_video.h"
#include "e_files.h"
#include "e_memory.h"
#include "e_input.h"
#include "e_time.h"

/* [3303:0000] Show the strategic map for a stage of the campaign and let
 * the player choose the next region.
 *
 *   group    the stage: the section GROUPn of REGIONx.INI
 *   animate  nonzero shows the conquests of this stage one by one, and
 *            before stage 1 two pictures of the planet. Zero draws all
 *            at once; so it is when a mission is tried again
 *   returns  the number of the next scenario; 1 for stage 0, where no
 *            map is shown, and 0 when the stage is greater than the
 *            number of regions
 *
 * Esc skips the animations. */
int far region_map_show(int group, int animate)
{
    int column, result, last, shown, row, old;
    unsigned char black[PALETTE_BYTES], saved[3 * CYCLE_COLORS];
    if (!group) return 1;
    /* Music, black screen, the pointer kept on the map. */
    clock_wait(10);
    audio_sequence_select(MUSIC_MAP);
    memset(black, 0, PALETTE_BYTES);
    /* EXACT: an if, and `shown` as a second name of `group`. */
    if (animate)
        last = group - 1;
    else
        last = group;
    shown = group;
    old = page_select(PAGE_WORK);
    palette_fade(black, 15);
    mouse_limits(MAP_LEFT, MAP_TOP, MAP_LEFT + MAP_WIDTH - 1,
                 MAP_TOP + MAP_HEIGHT - 1);
    mouse_absolute(160, 84);
    /* Build the frame around the map in the colours of the house. */
    picture_load("MAPMACH.CPS", SLOT_WORK, SLOT_WORK, graphics_palette, 1);
    page_rect_remap(0, 0, 320, 200, SLOT_WORK, remap_house);
    /* ORIGINAL: this and the copies from SLOT_BACK to PAGE_BACK
     * do nothing because the two segments are equal. */
    page_copy(SLOT_WORK, PAGE_WORK, 0);
    /* where the picture has the emblem of the house */
    column = row = 0; /* EXACT: all these assignments */
    switch (player_house) {
    case HOUSE_HARKONNEN:
        column = 0;
        row = 152;
        break;
    case HOUSE_ATREIDES:
    default:
        column = 33;
        row = 152;
        break;
    case HOUSE_ORDOS:
        column = 1;
        row = 24;
        break;
    }
    memcpy(saved, palette_active + 3 * CYCLE_FIRST, 3 * CYCLE_COLORS);
    /* the colours of a house begin at 144, 16 for each */
    memcpy(region_colors, palette_active + 3 * (144 + player_house * 16),
           3 * CYCLE_COLORS);
    memcpy(region_colors2, region_colors, 3 * CYCLE_COLORS);
    /* the emblem goes into both lower corners */
    page_copy_rect(column, row, 0, 152, 7, 40, PAGE_WORK, PAGE_WORK);
    page_copy_rect(column, row, 33, 152, 7, 40, PAGE_WORK, PAGE_WORK);
    /* v1.07: the title at the top in the language of the player: 1 is
     * French, 2 German. The picture has both titles in the place of the
     * map, which is cleared below. */
    switch (language) {
    case 2: page_copy_rect(1, 120, 1, 0, 38, 24, PAGE_WORK, PAGE_WORK); break;
    case 1: page_copy_rect(1, 96, 1, 0, 38, 24, PAGE_WORK, PAGE_WORK); break;
    default: break; /* EXACT */
    }
    rectangle_fill(MAP_LEFT, MAP_TOP, MAP_LEFT + MAP_WIDTH - 1,
                   MAP_TOP + MAP_HEIGHT - 1, 12);
    /* Show the frame, the map in it still blank. */
    mouse_hide();
    page_copy_rect(0, 0, 0, 0, 40, 200, PAGE_WORK, PAGE_SCREEN);
    palette_fade(palette_active, 15);
    input_queue_reset();
    region_escape = 0;
    /* Before stage 1: the planet, then its map without borders, each with
     * a caption. */
    if (animate && group == 1) {
        picture_load("PLANET.CPS", SLOT_BACK, SLOT_BACK, graphics_palette, 1);
        page_copy(SLOT_BACK, PAGE_BACK, 0);
        region_caption(text_string(STR_THREE_HOUSES_HAVE_COME_TO));
        page_rect_dissolve(MAP_LEFT, MAP_TOP, MAP_WIDTH, MAP_HEIGHT,
                           PAGE_BACK, PAGE_SCREEN, 0, 0);
        input_queue_reset();
        clock_countdown = 120;
        region_load();
        while (clock_countdown && !region_skip()) {
        }
        picture_load("DUNEMAP.CPS", SLOT_BACK, SLOT_BACK, graphics_palette, 1);
        page_copy(SLOT_BACK, PAGE_BACK, 0);
        region_caption(text_string(STR_TO_TAKE_CONTROL_OF_THE_LAND));
        page_rect_dissolve(MAP_LEFT, MAP_TOP, MAP_WIDTH, MAP_HEIGHT,
                           PAGE_BACK, PAGE_SCREEN, region_skip() ? 0 : 1,
                           0); /* EXACT: not !region_skip() */
        clock_countdown = 60;
        while (clock_countdown && !region_skip()) {
        }
        region_caption(text_string(STR_THAT_HAS_BECOME_DIVIDED));
    } else
        region_load();
    /* The map with its borders, and the regions as they were owned. */
    picture_load("DUNERGN.CPS", SLOT_BACK, SLOT_BACK, graphics_palette, 1);
    page_copy(SLOT_BACK, PAGE_BACK, 0);
    page_select(PAGE_BACK);
    region_history(last);
    if (region_skip())
        page_copy_rect(1, 24, 1, 24, 38, 120, PAGE_BACK, PAGE_SCREEN);
    else
        page_rect_dissolve(MAP_LEFT, MAP_TOP, MAP_WIDTH, MAP_HEIGHT,
                           PAGE_BACK, PAGE_SCREEN, 0, 0);
    page_copy_rect(0, 0, 0, 0, 40, 200, PAGE_SCREEN, PAGE_BACK);
    /* The conquests since then, one by one. */
    if (shown != last) region_changes(shown);
    /* Let the player choose. */
    mouse_show();
    audio_voice_play(VOC_NEXT);
    if (*region_owners >= group) {
        region_caption(text_string(STR_SELECT_YOUR_NEXT_REGION));
        result = region_choose(group);
    } else
        result = 0;
    /* Put everything back and leave with a black screen. */
    driver_fade_b();
    page_select(old);
    mouse_limits(0, 0, 319, 199);
    input_queue_reset();
    memcpy(palette_active + 3 * CYCLE_FIRST, saved, 3 * CYCLE_COLORS);
    palette_fade(black, 15);
    mouse_hide();
    page_clear(PAGE_SCREEN);
    mouse_show();
    palette_set(palette_active);
    return result;
}

/* [3303:053A] Offer the regions of a stage, each with an arrow, and wait
 * until the player clicks on one. Regions attacked before are left out;
 * when all of them have been, the notes of that are taken back and all
 * are offered again. The choice is noted in region_chosen.
 *
 *   returns  the number of the scenario
 *
 * PAGE_BACK keeps, 16 pixels wide for each arrow, the ground without the
 * arrow at y 0 and with it at y 152. */
int far region_choose(int group)
{
    int count, left;
    char key[6];
    Choice far *at;
    int found;
    int exhausted; /* all regions of the stage have been attacked */
    int index = 0;
    char section[16];
    Choice choices[CHOICES];
    register int i, piece;
    /* Read the choices, and put a piece of the map with and without its
     * arrow on PAGE_BACK for each. */
    remap_house_fill(player_house);
    sprintf(section, "GROUP%d", group);
    at = choices;
    left = 0;
    exhausted = 1;
    memset(choices, 0, sizeof choices);
    for (i = 0; i < CHOICES; i++) {
        sprintf(key, "REG%d", i + 1);
        if (!ini_get(section, key, 0, text_buffer, 80, region_ini)) break;
        sscanf(text_buffer, "%d,%d,%d,%d", &at->piece, &at->arrow, &at->x,
               &at->y);
        if (!region_marked(at->piece)) exhausted = 0;
        rectangle_copy(at->x, at->y, left, 152, 16, 16, PAGE_BACK,
                       PAGE_BACK);
        rectangle_copy(at->x, at->y, left, 0, 16, 16, PAGE_BACK, PAGE_BACK);
        raster_draw(PAGE_BACK, sprite_select(region_arrows, at->arrow), left,
                    152, 0, DRAW_REMAP, remap_house, 1);
        at++;
        left += 16;
    }
    count = i;
    /* Attacked before? All of them: offer all again. Some: leave these
     * out. */
    if (exhausted) {
        at = choices;
        for (i = 0; i < count; i++) {
            region_mark(at->piece, 0);
            at++;
        }
    } else {
        at = choices;
        for (i = 0; i < count; i++) {
            if (region_marked(at->piece)) at->piece = 0;
            at++;
        }
    }
    /* Show the arrows. */
    at = choices;
    left = 0;
    mouse_hide();
    for (i = 0; i < count; i++) {
        if (at->piece)
            rectangle_copy(left, 152, at->x, at->y, 16, 16, PAGE_BACK,
                           PAGE_SCREEN);
        left += 16;
        at++;
    }
    mouse_show();
    input_queue_reset();
    /* Wait for a click on a region that has an arrow. If it has several,
     * the first counts. */
    found = piece = 0; /* EXACT */
    while (!found) {
        piece = region_hit();
        if (piece) {
            at = choices;
            for (i = 0; i < count; i++) {
                region_cycle();
                if (at->piece == piece) {
                    found = 1;
                    index = i;
                    break;
                }
                at++;
            }
        }
    }
    region_mark(piece, 1);
    region_caption("");
    region_blink(piece, choices);
    /* Scenario 1 has no map before it. From 2 on there are three for each
     * stage, two for stage 7 and one for stage 8, whose arrows all point to
     * the same region: 22 in all. EXACT: two tests; the finale takes the
     * place of a stage 9, so the second is never true. */
    piece = (group - 1) * 3 + index + 2;
    if (group > 7) piece--;
    if (group > 8) piece--;
    return piece;
}

/* [3303:083F] The region the player has clicked on, or 0. Either mouse
 * button counts. */
int far region_hit(void)
{
    int key = 0; /* EXACT */
    region_cycle();
    if (!input_ascii_poll()) return 0;
    key = input_key_read();
    if (key != 198 && key != 199) return 0; /* left, right button */
    return (signed char)region_clicks[mouse_click_x +
                                      (mouse_click_y - MAP_TOP) * MAP_WIDTH -
                                      MAP_LEFT];
}

/* [3303:088F] Take the arrows of the other regions away and flash the
 * chosen region, four changes in all. PAGE_BACK holds the two pictures it
 * changes between: in the colours of the player with the arrow at x 16,
 * and as it was at x 176. */
void far region_blink(int piece, Choice far *choices)
{
    char key[4];
    int x, y, width, height;
    Bytes image;
    Choice far *at;
    int left;
    register int i;
    remap_house_fill(player_house);
    at = choices;
    left = 0;
    for (i = 0; i < CHOICES; i++) {
        region_cycle();
        if (at->piece && at->piece != piece) {
            mouse_hide();
            rectangle_copy(left, 0, at->x, at->y, 16, 16, PAGE_BACK,
                           PAGE_SCREEN);
            mouse_show();
        }
        left += 16;
        at++;
    }
    sprintf(key, "%d", piece);
    ini_get("PIECES", key, 0, text_buffer, 80, region_ini);
    sscanf(text_buffer, "%d,%d", &x, &y);
    image = sprite_select(region_pieces, piece);
    width = sprite_width(image);
    height = sprite_height(image);
    x += MAP_LEFT;
    y += MAP_TOP;
    mouse_hide();
    rectangle_copy(x, y, 16, 16, width, height, PAGE_SCREEN, PAGE_BACK);
    mouse_show();
    rectangle_copy(16, 16, 176, 16, width, height, PAGE_BACK, PAGE_BACK);
    raster_draw(PAGE_BACK, image, 16, 16, 0, DRAW_REMAP, remap_house, 1);
    at = choices;
    for (i = 0; i < CHOICES; i++) {
        region_cycle();
        if (at->piece == piece)
            raster_draw(PAGE_BACK, sprite_select(region_arrows, at->arrow),
                        at->x + 16 - x, at->y + 16 - y, 0, DRAW_REMAP,
                        remap_house, 1);
        at++;
    }
    for (i = 0; i < 4; i++) {
        mouse_hide();
        rectangle_copy(i & 1 ? 176 : 16, 16, x, y, width, height, PAGE_BACK,
                       PAGE_SCREEN);
        mouse_show();
        clock_countdown = 20;
        while (clock_countdown)
            region_cycle();
    }
}

/* [3303:0B1C] Go through the conquests of the stages 1 to `last`, those
 * of four houses (the Fremen and the Mercenaries are left out), and draw
 * each region that has an owner by then on PAGE_BACK in his colours. */
void far region_history(int last)
{
    register int group, piece;
    int far *owner;
    for (group = 1; group <= last; group++) {
        region_assign(HOUSE_HARKONNEN, group);
        region_assign(HOUSE_ATREIDES, group);
        region_assign(HOUSE_ORDOS, group);
        region_assign(HOUSE_SARDAUKAR, group);
    }
    owner = region_owners + 1;
    for (piece = 1; piece <= *region_owners; piece++) {
        if (*owner != -1) region_piece(*owner, piece, 0);
        owner++;
    }
}

/* [3303:0BA2] Give a house the regions it takes in a stage. Nothing is
 * drawn. */
void far region_assign(int house, int group)
{
    int piece;
    Text cursor;
    char key[4], list[100];
    strncpy(key, house_info[house].name, 3);
    key[3] = 0;
    sprintf(text_buffer, "GROUP%d", group);
    if (ini_get(text_buffer, key, 0, list, 99, region_ini)) {
        cursor = list - 1;
        do {
            cursor++; /* EXACT: a statement of its own */
            piece = atol(cursor);
            if (piece) region_owners[piece] = house;
            while (*cursor && *cursor != ',')
                cursor++;
        } while (*cursor == ',');
    }
}

/* [3303:0C67] Show the conquests of a stage one by one, those of the
 * player's house first, each with its caption if it has one.
 *
 * region_owners is not changed; nothing reads it for these regions
 * afterwards. */
void far region_changes(int group)
{
    char key[10], section[10];
    Text cursor;
    int house;
    char list[100];
    register int i, piece;
    sprintf(section, "GROUP%d", group);
    for (i = 0; i < HOUSE_TYPES; i++) {
        house = (player_house + i) % HOUSE_TYPES;
        strncpy(key, house_info[house].name, 3);
        key[3] = 0;
        if (!ini_get(section, key, 0, list, 99, region_ini)) continue;
        cursor = list - 1;
        do {
            cursor++; /* EXACT */
            piece = atol(cursor);
            if (piece) {
                /* v1.07: ENGTXTn, FRETXTn or GERTXTn; v1.0 has TXTn. */
                sprintf(key, "%sTXT%d", region_languages[language], piece);
                if (ini_get(section, key, 0, text_buffer, 80, region_ini))
                    region_caption(text_buffer);
                region_piece(house, piece, 1);
            }
            while (*cursor && *cursor != ',')
                cursor++;
        } while (*cursor == ',');
    }
    region_caption("");
}

/* [3303:0DA7] Draw a region on PAGE_BACK in the colours of its owner.
 *
 *   present  nonzero lets it appear on the screen as well, dot by dot */
void far region_piece(int owner, register int piece, int present)
{
    char key[4];
    int x, y;
    Bytes image;
    remap_house_fill(owner);
    sprintf(key, "%d", piece);
    ini_get("PIECES", key, 0, text_buffer, 80, region_ini);
    sscanf(text_buffer, "%d,%d", &x, &y);
    image = sprite_select(region_pieces, piece);
    /* page 3 is the same memory as PAGE_BACK */
    raster_draw(SLOT_BACK, image, x + MAP_LEFT, y + MAP_TOP, 0, DRAW_REMAP,
                remap_house, 1);
    if (present)
        page_rect_dissolve(x + MAP_LEFT, y + MAP_TOP,
                           sprite_width(image), sprite_height(image),
                           PAGE_BACK, PAGE_SCREEN, region_skip() ? 0 : 1,
                           0); /* EXACT: not !region_skip() */
}

/* [3303:0EB4] Write a line of text below the map. It comes in from above
 * and pushes the old one down and out, 13 steps of 3 ticks, at once when
 * the player skips.
 *
 * DEFECT: the deadline is the tick of the last caption plus 90, and the
 * wait compares it with the present tick plus 90. So the loop ends at
 * once and the old text is not held for 90 ticks. */
void far region_caption(Text text)
{
    int old = page_select(PAGE_BACK);
    register int y;
    /* PAGE_BACK gets the old line at y 186 and the new one above it; the
     * screen then shows 14 rows of this from y 185 up to y 173. */
    page_copy_rect(8, 165, 8, 186, 24, 14, PAGE_SCREEN, PAGE_BACK);
    rectangle_fill(64, 172, 255, 185, pixel_read(64, 186));
    text_format_draw(text, 64, 175, 12, 0, TEXT_FONT_DEFAULT | TEXT_PLAIN);
    while (clock_ui_ticks + 90 < region_deadline) {
    }
    for (y = 185; y > 172; y--) {
        page_copy_rect(8, y, 8, 165, 24, 14, PAGE_BACK, PAGE_SCREEN);
        clock_countdown = 3;
        while (clock_countdown && !region_skip()) {
        }
    }
    region_deadline = clock_ui_ticks + 90;
    page_select(old);
}

/* [3303:0FD1] Read the files of the map into slot 5, one behind the
 * other: the click map, the regions, the arrows, the text of REGIONx.INI
 * and last the table of owners. */
void far region_load(void)
{
    Bytes at;
    Dword size;
    region_clicks = at = resource_slot(SLOT_WORK);
    resource_load_packed("RGNCLK.CPS", SLOT_WORK, SLOT_WORK, 0);
    size = region_crop(at);
    region_pieces = at = memory_normalize(at + size);
    size = region_read("PIECES.SHP", at);
    region_arrows = at = memory_normalize(at + size);
    size = region_read("ARROWS.SHP", at);
    region_ini = (Text)(at = memory_normalize(at + size));
    sprintf(text_buffer, "REGION%c.INI", *house_info[player_house].name);
    size = region_read(text_buffer, at);
    region_owners = (int far *)(at = memory_normalize(at + size));
    size = region_reset() * 2u; /* ORIGINAL: not used. EXACT: 2u */
}

/* [3303:1117] Cut the part under the map out of a full page, in place, so
 * that its lines follow each other without a gap.
 *
 *   returns  the bytes that are left */
Dword far region_crop(Bytes page)
{
    Bytes source = page + MAP_TOP * SCREEN_WIDTH + MAP_LEFT;
    register int i;
    for (i = 0; i < MAP_HEIGHT; i++) {
        memcpy(page, source, MAP_WIDTH);
        page += MAP_WIDTH;
        source += SCREEN_WIDTH;
    }
    return (Dword)MAP_WIDTH * MAP_HEIGHT;
}

/* [3303:1166] Read a whole file.
 *
 *   returns  its length */
Dword far region_read(Text name, Bytes dest)
{
    Dword length;
    register int f = file_open(name, FILE_READ);
    length = file_seek(f, 0L, FILE_SEEK_END);
    file_seek(f, 0L, FILE_SEEK_START);
    file_read(f, dest, length);
    file_close(f);
    return length;
}

/* [3303:11D5] Set up region_owners: the number of regions, and no owner
 * for any of them.
 *
 *   returns  the words the table takes */
int far region_reset(void)
{
    int count;
    int far *entry;
    register int i;
    ini_get("INFO", "TOTAL REGIONS", 0, text_buffer, 80, region_ini);
    sscanf(text_buffer, "%d", &count);
    *region_owners = count;
    entry = region_owners;
    for (i = 0; i < count; i++)
        *++entry = -1; /* EXACT: the pointer moves */
    return count + 1;
}

/* [3303:1254] Note in region_chosen that a region has been attacked, or
 * take the note back.
 *
 * EXACT: the assignments are written out, without |= and &=. */
void far region_mark(int region, int selected)
{
    Dword bit = 1UL << region;
    if (selected)
        region_chosen = region_chosen | bit;
    else {
        bit = ~bit;
        region_chosen = region_chosen & bit;
    }
}

/* [3303:12AA] Has the player attacked this region before? */
int far region_marked(int region)
{
    Dword bit = 1UL << region;
    bit = region_chosen & bit; /* EXACT */
    return bit != 0;
}

/* [3303:12EB] Move the colours 251 to 254 on by one when more than 7
 * ticks have passed. They take the four colours of the player's house in
 * turn. */
void far region_cycle(void)
{
    if (region_next < clock_ui_ticks) {
        region_next = clock_ui_ticks + 7;
        /* EXACT: this if and else. */
        if (region_phase + 1 < CYCLE_COLORS)
            region_phase++;
        else
            region_phase = 0;
        /* With a phase above 0 this reads on into region_colors2. */
        memcpy(palette_active + 3 * CYCLE_FIRST,
               region_colors + 3 * region_phase, 3 * CYCLE_COLORS);
        palette_transfer(palette_active, CYCLE_FIRST,
                         CYCLE_FIRST + CYCLE_COLORS - 1);
    }
}

/* [3303:136A] Does the player want to skip the animations? Each Esc
 * changes the answer. */
int far region_skip(void)
{
    if (input_ascii_poll() && input_key_read() == 27) { /* Esc */
        region_escape = !region_escape;
        input_queue_reset();
    }
    return region_escape;
}
