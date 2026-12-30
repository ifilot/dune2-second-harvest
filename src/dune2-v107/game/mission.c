/* The course of a mission: start one, read and write saved games, clear
 * the state of the game, show the messages of the mentat before and after
 * a mission, and let the player choose a house.
 *
 * FBOV row 210, stub segment 3311, 0000..12ED. One original source file;
 * the names are assigned, not historical.
 *
 * Main data
 *   scenario        the scenario record; its three picture members name
 *                   the animations of the mission messages
 *   campaign_level  missions won so far; with the kind of message it
 *                   gives the number of a mentat text
 *   the back page   PAGE_BACK, where a screen is composed before
 *                   SHOW_BACK_PAGE copies it to the monitor
 * The initialized data are DS:2746..27F0: the places of the crests, the
 * names of three animations and the string literals.
 *
 * How the routines relate
 *   start     mission_start_brief calls mission_start, which calls
 *             reset_game, reads the scenario and ends with finish_load;
 *             then brief_mission shows the briefing
 *   files     load_game takes the same way with a saved game in place
 *             of the scenario; save_game writes one
 *   messages  brief_mission, brief_win and brief_lose choose text,
 *             animation and music for brief_show, which has the Proceed
 *             and Repeat buttons; the screen itself is brief_dialog.
 *             house_choose uses brief_dialog as well
 *
 * Build: bcc -ml -i64 -d.
 * EXACT: -d (merge equal strings) is needed; "TEXT%c" is used twice and
 * stored once. */

#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include "dune2.h"

/* The public routines of this file.
 * EXACT: declared here, in front of the declaration headers and in this
 * order; it is the order of the entries of the overlay. */
void far mission_start_brief(Word owner, Word mission);
void far mission_start(Word owner, Word mission);
void far load_game(Bytes filename);
void far campaign_save_scenario(int house, int mission);
void far save_game(Bytes filename, Bytes label);
void far brief_win(void);
void far brief_lose(void);
int far house_choose(void);
void far brief_show(int owner, int index, Text movie, int music);
void far finish_load(void);
void far reset_game(void);
void far brief_mission(void);
int far brief_dialog(Text text, Text movie, Widget far *list, int close);

#include "g_data.h"
#include "g_flow.h"
#include "g_units.h"
#include "g_struct.h"
#include "g_houses.h"
#include "g_script.h"
#include "g_tiles.h"
#include "g_view.h"
#include "g_saves.h"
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

/* The kinds of mission text. The file TEXT<letter of the house> has four
 * texts for each level, starting with number 4. The fourth, the advice,
 * is not used here. */
enum { MESSAGE_BRIEF = 4, MESSAGE_WIN, MESSAGE_LOSE };

/* The ids of the two buttons under the mentat. */
enum { BUTTON_LEFT = 1, BUTTON_RIGHT };

/* Load a set of sprite files: 0 is the game, 1 the mentat screens. */
#define SPRITES(set) sprite_files_load(set, SLOT_SPRITES, sprites)

/* The key number of the first letter of a text of DUNE.ENG. */
#define KEY(index) ui_shortcut_translate(*text_string(index))

/* Read a text of the file named in text_buffer to audio_voice_buffer.
 * v1.07: text_unescape turns the coded accented letters of the German and
 * French texts into characters. */
#define MENTAT_TEXT(index)                                                    \
    help_text(language_file_name(text_buffer), index, audio_voice_buffer,     \
              audio_voice_capacity);                                          \
    text_unescape(audio_voice_buffer, audio_voice_buffer)

/* Copy the whole back page to the screen. */
#define SHOW_BACK_PAGE()                                                      \
    page_copy_rect(0, 0, 0, 0, 40, 200, PAGE_BACK, PAGE_SCREEN)

/* [3311:0000] Start a mission of a house and show its briefing; in the
 * scenario editor there is no briefing. */
void far mission_start_brief(Word owner, Word mission)
{
    mission_start(owner, mission);
    if (!editor_mode) brief_mission();
}

/* [3311:001E] Clear the game and load the scenario of a mission. If it
 * cannot be loaded, the program ends with a message. With a mission number
 * below 5 the hints count as not shown yet.
 *
 *   mission  scenario_number, the number in the name of the scenario file;
 *            not the stage of the campaign (campaign_level) */
void far mission_start(Word owner, register Word mission)
{
    audio_voice_request(VOICE_SILENCE);
    reset_game();
    checks_suspended++; /* v1.07: counted; v1.0 sets 1, and 0 below */
    if (scenario_load(mission, owner)) {
        finish_load();
        if (mission < 5) {
            hints_shown[0] = 0;
            hints_shown[1] = 0;
        }
    } else {
        dialog_show("No more scenarios!", -1);
        game_cleanup();
        exit(0);
    }
    checks_suspended--;
}

/* [3311:0095] Work out what follows from the state that a scenario or a
 * saved game has just set: the lists of the pools, the units and
 * structures on the tiles, what the player sees, the location, storage
 * and power of each house, the sprites in the colour of the player's
 * house, the selection and the voice files.
 *
 * ui_mode is UI_MODE_OFF while this runs and gets its value back. The
 * location of a house becomes that of its palace; a house without a palace
 * and without a location gets that of its first structure found. */
void far finish_load(void)
{
    Unit far *unit;
    Structure far *building;
    House far *house;
    int old;
    register int i;
    /* v1.07: counted here as well. Both callers do so already, so nothing
     * changes: the searches below also give what is off the map. */
    checks_suspended++;
    old = ui_mode;
    ui_mode = UI_MODE_OFF;
    /* The lists of the pools, and the tiles: no mark of a unit or structure
     * without a record in use, and fresh fog at the edge of what the player
     * has uncovered. */
    structure_recount();
    unit_recount();
    team_recount();
    for (i = 0; i < MAP_TILES; i++) {
        unit = Cell_Unit(i);
        if (!unit || !(unit->flags & OBJECT_USED))
            map_records[i].flags &= ~TILE_UNIT;
        building = Cell_Building(i);
        if (!building || !(building->flags & OBJECT_USED))
            map_records[i].flags &= ~TILE_STRUCTURE;
        if (map_records[i].flags & TILE_UNVEILED) Map_Cell(i, player_house);
    }
    /* Put the units on the map, uncover it around the units and structures
     * of the player's side, and find the location of each house. */
    for (unit = unit_first(0, -1, -1); unit; unit = unit_next(0)) {
        /* v1.07: a unit that is off the map is passed over. v1.0 uncovered
         * the map around one of the player or an ally too: a reinforcement
         * still to come has POSITION_NONE, the lower right corner. */
        if (!(unit->flags & OBJECT_OFF_MAP)) {
            unit_reveal(unit);
            Unit_Mark(MARK_ENTER, unit);
        }
    }
    for (building = structure_first(0, -1, -1); building;
         building = structure_next(0)) {
        /* v1.07: a structure off the map, in work in a construction yard,
         * is passed over. It has position 0; v1.0 uncovered the upper left
         * corner for it, and took 0 as the place of a palace. */
        if (building->flags & OBJECT_OFF_MAP) continue;
        structure_reveal(building);
        /* v1.07: a starport that holds a unit is made ready again. If the
         * number is not that of a unit in use and off the map, the starport
         * forgets it. A countdown that runs is made 1 at least. */
        if (building->type == STRUCTURE_STARPORT && building->link != -1) {
            if ((unit_get(building->link)->flags &
                 (OBJECT_USED | OBJECT_OFF_MAP)) !=
                (OBJECT_USED | OBJECT_OFF_MAP)) {
                building->link = -1;
                building->countdown = 0;
            } else {
                structure_set_state(building, STRUCTURE_STATE_READY);
                if (building->countdown)
                    building->countdown = max((int)building->countdown, 1);
            }
        }
        /* v1.07: the script of every structure starts again at the entry
         * of its type. */
        script_state_select_entry(&building->script, building->type);
        if (building->type == STRUCTURE_PALACE)
            house_get(building->owner)->location = building->position;
        if (!house_get(building->owner)->location)
            house_get(building->owner)->location = building->position;
    }
    /* What each house has: its structures, storage and power. */
    for (house = house_first(0); house; house = house_next(0)) {
        house->structures = structure_mask(house->index);
        house_storage_update(house->index);
        structure_power(house->index);
    }
    /* The colours of the player's house, the selection and its frame, and
     * the voices. */
    remap_house_fill(player_house);
    sprite_files_load(SPRITES_GAME, SLOT_SPRITES, sprites);
    scenario.version = SCENARIO_VERSION;
    tile_select(selected_tile);
    /* v1.07: load_info leaves the number of the structure to be placed; the
     * pointer is made here, where the structures are loaded. */
    if (placement_index != -1)
        placement_structure = structure_by_index(placement_index);
    else
        placement_structure = 0;
    if (placement_type != -1)
        selection_resize(structure_types[placement_type].layout);
    else {
        building = Cell_Building(selected_tile);
        if (building) selection_resize(structure_types[building->type].layout);
    }
    audio_effect_control(player_house);
    /* The power tick of the houses waits until then; -1 makes the credits
     * display show the stored amount at once. */
    tick_power_hold = clock_game_ticks + 70;
    view_redraw_all = 1;
    credit_visible = -1;
    ui_mode = old;
    checks_suspended--;
}

/* v1.07: where scenario_number stands in INFO, counted from the end of the
 * scenario record; campaign_level follows it. The place is the same in the
 * saved games of v1.0. */
#define INFO_MISSION 22

/* Read a chunk of the open file to the memory of slot 3. */
#define FETCH(tag)                                                            \
    buffer = resource_slot(SLOT_BACK);                                        \
    size = chunk_read(file, tag, buffer, page_sizes[SLOT_BACK])

/* [3311:0369] Load a saved game; a null name does nothing. If the file is
 * not there, the program ends with a message.
 *
 * INFO comes first, wherever it stands in the file: load_info makes the
 * map of the scenario again, on which MAP then puts the changed tiles.
 * The houses are read before the units and structures they own. */
void far load_game(Bytes filename)
{
    Bytes buffer;
    Bytes position;
    House far *house;
    register int file;
    register Word size;
    if (!filename) return;
    audio_voice_request(VOICE_SILENCE);
    reset_game();
    checks_suspended++;
    if (!file_find(filename)) {
        /* v1.07: without the message "No more scenarios to load". */
        game_cleanup();
        exit(0);
    } else {
        initialize_icons();
        file = chunk_open(filename);
        FETCH(CHUNK_INFO);
        if (size) {
            /* v1.07: v1.0 ended the program when the version differed. Now
             * the mission, the level and the house are taken from such a
             * file, and the main loop starts that mission anew. */
            if (((Scenario far *)buffer)->version != SCENARIO_VERSION) {
                position = buffer;
                position += sizeof(Scenario);
                position += INFO_MISSION;
                scenario_number = *(int far *)position;
                position += sizeof(int);
                campaign_level = *(int far *)position;
                position += sizeof(int);
                scenario_request = SCENARIO_REQUEST_START;
                position = buffer;
                size = chunk_read(file, CHUNK_PLYR, position,
                                  page_sizes[SLOT_BACK]);
                while ((int)size > 0) {
                    house = (House far *)position;
                    if (house->flags & HOUSE_FLAG_HUMAN) {
                        player_house = house->index;
                        break;
                    }
                    position += sizeof(House);
                    size -= sizeof(House);
                }
                dialog_show(text_string(STR_WARNING_ORIGINAL_SAVED), -1);
            } else if (load_info(buffer, size)) {
                FETCH(CHUNK_MAP);
                load_map(buffer, size);
                FETCH(CHUNK_PLYR);
                load_houses(buffer, size);
                FETCH(CHUNK_UNIT);
                load_units(buffer, size);
                FETCH(CHUNK_BLDG);
                load_structures(buffer, size);
                FETCH(CHUNK_TEAM);
                load_teams(buffer, size);
            } else {
                game_cleanup();
                exit(0);
            }
        } else {
            /* v1.07: a file without INFO ends the program. */
            game_cleanup();
            exit(0);
        }
        chunk_close(file);
    }
    /* v1.07: not when the mission is to be started anew. */
    if (scenario_request != SCENARIO_REQUEST_START) finish_load();
    checks_suspended--;
}

/* [3311:0578] Wrote the state of the game as the scenario file of a mission
 * of a house. Nothing in the program calls it.
 *
 * v1.07: empty; the routine it called and its file, scensave.c, are gone. */
void far campaign_save_scenario(int house, int mission)
{
}

/* Write four bytes of a header. */
#define HEADER(value)                                                         \
    do {                                                                      \
        header = (value);                                                     \
        file_write(file, &header, 4);                                         \
    } while (0)

/* Let a routine of savegame.c fill the memory of slot 3 and write that as
 * a chunk. */
#define CHUNK(tag, writer)                                                    \
    do {                                                                      \
        buffer = resource_slot(SLOT_BACK);                                    \
        size = writer(buffer);                                                \
        chunk_write(file, tag, buffer, size);                                 \
    } while (0)

/* [3311:058A] Write a saved game: the header of a file of chunks, the
 * name (left out when `label` is null), then one chunk for each part of
 * the state. The lengths in the file have the high byte first; a chunk of
 * odd length is followed by a zero byte.
 *
 * In the scenario editor the whole map is covered first and then
 * uncovered around the units and structures only. */
void far save_game(Bytes filename, Bytes label)
{
    Dword header;
    Bytes buffer;
    register int file;
    register Word size;
    checks_suspended++;
    if (editor_mode) {
        int i;
        Unit far *unit;
        Structure far *building;
        for (i = 0; i < MAP_TILES; i++) {
            map_records[i].flags &= ~TILE_UNVEILED;
            map_records[i].overlay = fog_image;
        }
        for (unit = unit_first(0, -1, -1); unit; unit = unit_next(0))
            unit_reveal(unit);
        for (building = structure_first(0, -1, -1); building;
             building = structure_next(0))
            structure_reveal(building);
    }
    /* The head of the file, and the name the player gave. */
    file = file_open(filename, FILE_WRITE);
    HEADER(CHUNK_FORM);
    HEADER(0); /* the length; chunk_write fills it in */
    HEADER(CHUNK_SCEN);
    if (label) {
        Dword length;
        HEADER(CHUNK_NAME);
        length = strlen(label) + 1UL;
        HEADER(long_swap_bytes(length));
        file_write(file, label, length);
        if (length & 1) {
            length = 0;
            file_write(file, &length, 1);
        }
    }
    /* The state of the game. */
    CHUNK(CHUNK_INFO, save_info);
    CHUNK(CHUNK_PLYR, save_houses);
    CHUNK(CHUNK_UNIT, save_units);
    CHUNK(CHUNK_BLDG, save_structures);
    CHUNK(CHUNK_MAP, save_map);
    CHUNK(CHUNK_TEAM, save_teams);
    file_close(file);
    checks_suspended--;
}

/* [3311:08F0] Empty the pools of units, structures, teams and houses, the
 * map with its bitmaps, the running map effects, the starport stock and
 * the pending orders. */
void far reset_game(void)
{
    unit_pool_initialize(0);
    structure_pool_initialize(0);
    team_pool_initialize(0);
    house_pool_initialize(0);
    memset(image_stamp_records, 0, STAMP_POOL * sizeof(Stamp));
    memset(effect_records, 0, EXPLOSION_POOL * sizeof(Explosion));
    memset(map_records, 0, MAP_TILES * sizeof(Tile));
    memset(tile_selected, 0, TILE_SET);
    memset(tile_outlined, 0, TILE_SET);
    memset(minimap_pending, 0, TILE_SET);
    memset(tile_dirty, 0, TILE_SET);
    memset(tile_repaint, 0, TILE_SET);
    credit_start_limit = 0;
    memset(ground_images, 0, sizeof(ground_images));
    memset(starport_stock, 0, sizeof(starport_stock));
    audio_voice_request(VOICE_SILENCE);
    missile_countdown = 0;
    missile_unit = 0;
    order_unit = 0;
    order_action = -1;
    /* v1.07: a structure waiting to be placed is forgotten too. */
    placement_type = -1;
    placement_structure = 0;
    placement_result = 0;
    unused_3486 = -1;
    selection_saved_tile = 0;
    message_bar_update(0, MESSAGE_CLEAR);
}

/* [3311:0A43] The briefing before a mission. */
void far brief_mission(void)
{
    brief_show(player_house, campaign_level * 4 + MESSAGE_BRIEF,
               scenario.brief_picture, house_info[player_house].brief);
}

/* [3311:0A72] The message after a mission that was won. */
void far brief_win(void)
{
    brief_show(player_house, campaign_level * 4 + MESSAGE_WIN,
               scenario.win_picture, house_info[player_house].win);
}

/* [3311:0AA1] The message after a mission that was lost. */
void far brief_lose(void)
{
    brief_show(player_house, campaign_level * 4 + MESSAGE_LOSE,
               scenario.lose_picture, house_info[player_house].loss);
}

/* [3311:0AD0] Show a message of the mentat with music, as often as the
 * player clicks Repeat. Does nothing when menu_skip is set.
 *
 *   index  number of the text in the text file of the house
 *   movie  file name of the animation
 *   music  MUSIC_ number, -1 for none */
void far brief_show(int owner, int index, Text movie, register int music)
{
    Widget far *proceed, far *repeat;
    int result;
    if (menu_skip) return;
    SPRITES(1);
    /* Texts 175 and 176 are "Proceed" and "Repeat". */
    proceed = widget_create(BUTTON_LEFT, KEY(STR_PROCEED), 168, 168, 6, 0, 0);
    repeat = widget_create(BUTTON_RIGHT, KEY(STR_REPEAT), 240, 168, 8, 0, 0);
    proceed = ui_list_append(proceed, repeat);
    audio_voice_request(VOICE_SILENCE);
    driver_sample_play(0); /* stops the sample that is playing */
    audio_sequence_select(music);
    for (;;) {
        sprintf(text_buffer, "TEXT%c", *house_info[owner].name);
        MENTAT_TEXT(index);
        result = brief_dialog(audio_voice_buffer, movie, proceed, 1);
        if (result != (WIDGET_EVENT | BUTTON_RIGHT)) break;
    }
    memory_release(repeat);
    memory_release(proceed);
    if (music != -1) driver_fade_b();
    SPRITES(0);
}

/* [3311:0C68] The mentat screen: fade in the mentat of the player's house
 * and the first picture of the animation, then let the mentat speak while
 * the animation runs.
 *
 *   movie    file name of the animation, or null
 *   list     buttons to draw when the mentat has finished; the routine
 *            then waits for a click on one. Null for none
 *   close    nonzero: leave the mentat screen and load the map icons again
 *   returns  WIDGET_EVENT and the id of the button; without buttons,
 *            what mentat_speak returned
 *
 * The animation uses slot 5, where the map icons are kept: hence the
 * discard at the start. */
int far brief_dialog(Text text, Text movie, Widget far *list, int close)
{
    Text animation;
    register int event;
    /* Compose the screen on the back page, copy it and fade it in. */
    initialize_icons_discard();
    mentat_open(movie, player_house);
    page_select(PAGE_BACK);
    window_select_clear(8);
    if (movie) {
        /* v1.07: 0L, the palette of the animation file is not taken. */
        animation = wsa_open(movie, resource_slot(SLOT_WORK),
                             page_sizes[SLOT_WORK], 0, 0L);
        wsa_display(animation, 0, window_x << 3, window_y, PAGE_BACK, 0);
        wsa_close(animation);
    }
    mentat_detail(PAGE_BACK);
    page_select(PAGE_SCREEN);
    mouse_hide();
    SHOW_BACK_PAGE();
    mouse_show();
    palette_fade(palette_active, 15);
    /* The mentat speaks; then wait for a button, if there are any. */
    event = mentat_speak(movie, 0, text, 1, 0);
    if (list) {
        ui_list_draw(list);
        do {
            event = ui_list_poll(list);
            palette_animate();
            mentat_animate(MENTAT_LISTEN);
        } while (!(event & WIDGET_EVENT));
    }
    input_queue_reset();
    if (close) {
        mentat_close();
        initialize_icons();
    }
    return event;
}

/* [DS:2746] The three crests of the picture HERALD.CPS: the left upper
 * corner and the number of the key that chooses the house. The order is
 * Atreides (A), Ordos (O), Harkonnen (H). */
static struct {
    int x, y, key;
} crest_positions[3] = {{16, 56, 31}, {112, 56, 25}, {208, 56, 36}};

/* [3311:0DCE] Let the player choose a house.
 *
 * The three crests are shown until one is clicked or its key is pressed,
 * and the name of the house is spoken if there is a driver for samples.
 * Then a mentat describes the house and the player answers with Yes or No;
 * after No the crests come again. menu_skip and the scenario editor leave
 * out the description and the question.
 *
 *   returns  the house, HOUSE_HARKONNEN to HOUSE_ORDOS
 *
 * player_house is HOUSE_MERCENARY during the description: that gives the
 * mentat of the picture MENTATM.CPS, who belongs to none of the three.
 * It is left so; the callers store the result there.
 *
 * ORIGINAL: the loop that waits for the choice ends only with a house in
 * `owner`, so the test for -1 behind it is never true. */
int far house_choose(void)
{
    int page;
    Widget far *crests, far *button;
    int result;
    /* EXACT: the pointer and the event share their place. */
    union {
        Widget far *list;
        struct {
            Word offset, event;
        } key;
    } choice;
    Widget far *next;
    char black[PALETTE_BYTES];
    register int owner;
    register int i;
    owner = HOUSE_MERCENARY; /* EXACT: set, though never read */
    crests = 0;
    memset(black, 0, PALETTE_BYTES);
    driver_sample_play(0);
    audio_effect_control(HOUSE_MERCENARY);
    SPRITES(1);
    for (;;) {
        /* A widget over each crest, 96 by 104 pixels, not drawn itself. */
        for (i = 0; i <= 2; i++) {
            /* DEFECT: this block is lost at once, widget_create makes
             * its own. */
            button = memory_allocate(sizeof(Widget), MEMORY_CLEAR);
            button = widget_create(i + 1, crest_positions[i].key,
                                   crest_positions[i].x, crest_positions[i].y,
                                   WIDGET_IMAGE_NONE, 0, 0);
            button->flags = WIDGET_LEFT_PRESS | WIDGET_RIGHT_PRESS |
                            WIDGET_KEEPS_CAPTURE | WIDGET_0080;
            button->width = 96;
            button->height = 104;
            crests = ui_list_append(crests, button);
        }
        /* v1.07: the picture of the chosen language, here and below. */
        picture_load(language_file_name("HERALD"), SLOT_BACK, SLOT_BACK, 0, 1);
        page_copy(SLOT_BACK, PAGE_BACK, 0);
        mouse_hide();
        SHOW_BACK_PAGE();
        palette_fade(palette_active, 15);
        mouse_show();
        /* Wait for the choice. */
        owner = -2;
        while (owner == -2) {
            choice.key.event = ui_list_poll(crests);
            palette_animate();
            if (choice.key.event & KEY_RELEASED) choice.key.event = 0;
            switch (choice.key.event) {
            case WIDGET_EVENT | 1: owner = HOUSE_ATREIDES; break;
            case WIDGET_EVENT | 2: owner = HOUSE_ORDOS; break;
            case WIDGET_EVENT | 3: owner = HOUSE_HARKONNEN; break;
            default: break; /* EXACT */
            }
        }
        mouse_hide();
        if (owner == -1) {
            palette_fade(black, 15);
            break;
        }
        /* Speak the name of the house: messages 62 to 64. */
        if (driver_selected_sample) {
            audio_voice_request(owner + VOICE_HARK);
            while (audio_voice_pump()) {
            }
        }
        /* Take the crests away. */
        while (crests) {
            choice.list = crests->next;
            memory_release(crests);
            crests = choice.list;
        }
        palette_fade(black, 15);
        if (menu_skip || editor_mode) {
            break;
        } else { /* EXACT: an else after the break */
            /* [DS:2758] The animation of each house. */
            static Text crest_movies[3] = {"FHARK.WSA", "FARTR.WSA",
                                           "FORDOS.WSA"};
            /* The buttons for the answer. They are drawn further down. */
            choice.list = 0;
            /* Texts 107 and 108 are "Yes" and "No". */
            button = widget_create(BUTTON_LEFT, KEY(STR_YES), 168, 168, 0, 0,
                                   0);
            choice.list = ui_list_append(choice.list, button);
            button = widget_create(BUTTON_RIGHT, KEY(STR_NO), 240, 168, 2, 0,
                                   0);
            choice.list = ui_list_append(choice.list, button);
            /* The mentat describes the house, with its animation. */
            sprintf(text_buffer, "TEXT%c", *house_info[owner].name);
            MENTAT_TEXT(0);
            player_house = HOUSE_MERCENARY;
            page = page_select(PAGE_SCREEN);
            mouse_show();
            brief_dialog(audio_voice_buffer, crest_movies[owner], 0, 0);
            picture_load(language_file_name("MISC"), SLOT_BACK, SLOT_BACK,
                         palette_active, 1);
            mouse_hide();
            /* The question, in the place of the text above the mentat: a
             * strip that is the same for all, and beside it the strip of
             * the house. */
            page_copy_rect(0, 0, 0, 0, 26, 24, PAGE_BACK, PAGE_SCREEN);
            page_copy_rect(0, owner * 24 + 24, 26, 0, 13, 24, PAGE_BACK,
                           PAGE_SCREEN);
            ui_list_draw(choice.list);
            mouse_show();
            /* Wait for Yes or No, and leave the mentat screen. */
            do {
                result = mentat_speak(crest_movies[owner], 0, 0, 1,
                                      choice.list);
            } while (!(result & WIDGET_EVENT));
            if (result == (WIDGET_EVENT | BUTTON_LEFT))
                driver_fade_b();
            else
                palette_fade(black, 15);
            while (choice.list) {
                next = choice.list->next;
                memory_release(choice.list);
                choice.list = next;
            }
            mentat_close();
            initialize_icons();
            page_select(page);
            while (driver_sample_active()) {
            }
        }
        if (result == (WIDGET_EVENT | BUTTON_LEFT)) break;
    }
    /* Back to the colours and sprites of the game, with a black screen. */
    audio_sequence_select(MUSIC_NONE);
    remap_house_fill(owner);
    SPRITES(0);
    input_queue_reset();
    mouse_show();
    palette_fade(black, 15);
    return owner;
}
