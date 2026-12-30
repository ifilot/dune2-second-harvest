/* Readers of the chunks of a saved game. Each takes the bytes of one
 * chunk and puts them back into the game; load_game (mission.c) calls them
 * with INFO first, then MAP, PLYR, UNIT, BLDG and TEAM. The writers are in
 * savegame.c.
 *
 * Segment 32C3 (overlay, directory row 196), 0000..0638, one original
 * source file; the names are assigned, not historical. No data of its own.
 *
 * Main data: the scenario record, the map and the pools of houses, units,
 * structures and teams.
 *
 * How the routines relate: the six chunk readers use load_word, load_long,
 * load_byte and load_block to take their data, and load_pc for the script
 * of a record. None checks lengths: the file is trusted.
 * v1.07: a record whose number is outside its pool is skipped.
 *
 * Build: -ml. */
#include <string.h>
#include <stdlib.h>
#include "dune2.h"

/* The read position of a chunk; each read moves it on. */
typedef Bytes far *Cursor;

/* EXACT: the order of first declaration is the order of the overlay
 * entries. */
int far load_info(Bytes input, Word left);
void far load_map(Bytes input, Word left);
void far load_houses(Bytes input, Word left);
void far load_units(Bytes input, Word left);
void far load_structures(Bytes input, Word left);
void far load_teams(Bytes input, Word left);
void far load_pc(Script far *state, ScriptImage far *script);
int far load_word(Cursor source, Word far *left);
Dword far load_long(Cursor source, Word far *left);
char far load_byte(Cursor source, Word far *left);
void far load_block(Cursor source, Word far *left, void far *dest, int count);

#define READ16() load_word(&input, &left)
#define READ32() load_long(&input, &left)
#define READ8() load_byte(&input, &left)
#define RECORD(record) load_block(&input, &left, &record, sizeof(record))

#include "g_data.h"
#include "g_flow.h"
#include "g_units.h"
#include "g_struct.h"
#include "g_houses.h"
#include "g_saves.h"
#include "g_mentat.h"
#include "e_time.h"

/* [32C3:0000] INFO: the scenario record and the state of the game. Then
 * generate the map anew from the seed of the scenario.
 *
 *   returns  1
 *
 * v1.07: load_game has tested the version of the record before.
 *
 * ORIGINAL: credit_start_limit is stored twice; the second value stays. */
int far load_info(Bytes input, Word left)
{
    register int index;
    RECORD(scenario);
    credit_start_limit = READ16();
    view_wanted = view_origin = READ16();
    selected_tile = selection_shown_tile = READ16();
    ui_mode_wanted = READ8();
    placement_type = READ8();
    selection_saved_tile = READ16();
    /* Pointers are stored as the number of the record, -1 for none. */
    /* v1.07: the structure to be placed stays a number here; finish_load
     * makes the pointer. */
    placement_index = READ16();
    index = READ16();
    if (index != -1) selected_unit = unit_get(index);
    index = READ16();
    if (index != -1) order_unit = unit_get(index);
    order_action = READ16();
    region_chosen = READ32();
    scenario_number = READ16();
    campaign_level = READ16();
    hints_shown[0] = READ32();
    hints_shown[1] = READ32();
    /* Stored as the time that had passed. */
    scenario_start_ticks = clock_game_ticks - READ32();
    credit_start_limit = READ16();
    RECORD(starport_stock);
    missile_countdown = READ16();
    index = READ16();
    if (index != -1) missile_unit = unit_get(index);
    /* v1.07: one word more in the file. */
    starport_index = READ16();
    initialize_icons();
    map_generate(scenario.seed);
    return 1;
}

/* [32C3:0280] MAP: the tiles that differ from the generated map, each as its
 * number and its record. All tiles are first covered again. */
void far load_map(Bytes input, Word left)
{
    register int i;
    for (i = 0; i < MAP_TILES; i++) {
        map_records[i].flags &= ~TILE_UNVEILED;
        map_records[i].overlay = fog_image;
    }
    while (left) {
        i = READ16();
        i &= 0x1fff; /* v1.07: new; the map has 0x1000 tiles */
        RECORD(map_records[i]);
        if (ground_images[i] != map_records[i].ground)
            ground_images[i] |= GROUND_CHANGED;
    }
}

/* [32C3:0338] PLYR: the house records; the one with HOUSE_FLAG_HUMAN becomes
 * the player. */
void far load_houses(Bytes input, Word left)
{
    House far *item;
    House copy;
    while (left) {
        RECORD(copy);
        item = house_allocate(copy.index);
        if (item) { /* v1.07: tested, here and for the other pools */
            memcpy(item, &copy, sizeof(copy));
            if (copy.flags & HOUSE_FLAG_HUMAN) {
                player_house = copy.index;
                player_house_record = item;
                /* v1.07: a delivery that is ordered but whose time is not
                 * running gets a time of 1, so that it arrives. */
                if (player_house_record->delivery_head != -1 &&
                    player_house_record->delivery_delay < 1)
                    player_house_record->delivery_delay = 1;
            }
        }
    }
}

/* [32C3:03A5] UNIT: the unit records, each into the pool slot it had. The
 * script position is turned into a pointer and both countdowns are
 * cleared. */
void far load_units(Bytes input, Word left)
{
    Unit far *item;
    Unit copy;
    while (left) {
        RECORD(copy);
        load_pc(&copy.script, &unit_script);
        copy.delay = 0;
        copy.frame_delay = 0;
        item = unit_get(copy.index);
        if (item) {
            memcpy(item, &copy, sizeof(copy));
            /* v1.07: a unit always counts as seen by its own house. */
            item->seen |= 1 << item->owner;
        }
    }
    unit_recount();
}

/* [32C3:041D] BLDG: the structure records. An upgrade_left of 0 is set to
 * 100 again if the structure can be upgraded. */
void far load_structures(Bytes input, Word left)
{
    Structure far *item;
    Structure copy;
    while (left) {
        RECORD(copy);
        load_pc(&copy.script, &build_script);
        item = structure_by_index(copy.index);
        if (item) {
            memcpy(item, &copy, sizeof(copy));
            if (item->upgrade_left == 0)
                item->upgrade_left = structure_can_upgrade(item) ? 100 : 0;
        }
    }
    structure_recount();
}

/* [32C3:04B2] TEAM: the team records. */
void far load_teams(Bytes input, Word left)
{
    Team far *item;
    Team copy;
    while (left) {
        RECORD(copy);
        load_pc(&copy.script, &team_script);
        item = team_get(copy.index);
        if (item) memcpy(item, &copy, sizeof(copy));
    }
    team_recount();
}

/* [32C3:051C] Take a word and count it off left. */
int far load_word(Cursor source, Word far *left)
{
    int value;
    int far *far *cursor = (int far *far *)source;
    value = **cursor;
    (*cursor)++;
    *left -= sizeof(int);
    return value;
}

/* [32C3:0551] Take a double word. */
Dword far load_long(Cursor source, Word far *left)
{
    Dword value;
    Dword far *far *cursor = (Dword far *far *)source;
    value = **cursor;
    (*cursor)++;
    *left -= sizeof(Dword);
    return value;
}

/* [32C3:0590] Take a byte, signed. */
char far load_byte(Cursor source, Word far *left)
{
    char value;
    char far *far *cursor = (char far *far *)source;
    value = **cursor;
    (*cursor)++;
    *left -= sizeof(char);
    return value;
}

/* [32C3:05C3] Take count bytes into dest.
 *
 * EXACT: the local copy of source. */
void far load_block(Cursor source, Word far *left, void far *dest,
                    register int count)
{
    Cursor cursor = source;
    memcpy(dest, *cursor, count);
    *cursor += count;
    *left -= count;
}

/* [32C3:0603] Make the script of a loaded record point into the program
 * script again: the saved instruction is a word number in its data. */
void far load_pc(Script far *state, ScriptImage far *script)
{
    state->image = script;
    /* v1.07: a script that stands still, a null instruction, is left so. */
    if (state->instruction)
        state->instruction = script->data + (Word)state->instruction;
}
