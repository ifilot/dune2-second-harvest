/* Writers of the chunks of a saved game. Each fills a buffer of the caller
 * with the payload of one chunk and returns its length; save_game
 * (mission.c) writes the file. The readers are in loadgame.c.
 *
 * Segment 330B (overlay, directory row 209), 0000..0626, one original
 * source file; the names are assigned, not historical. No data of its own.
 *
 * How the routines relate: the six chunk writers append with save_word,
 * save_long, save_byte and save_block; save_pc prepares the script of a
 * copied record. The size of the buffer is not checked.
 *
 * Build: -ml. */
#include <string.h>
#include "dune2.h"

/* The write position in a chunk; each write moves it on. */
typedef Bytes far *Cursor;

/* EXACT: the order of first declaration is the order of the overlay
 * entries. */
Word far save_info(Bytes output);
Word far save_map(Bytes output);
Word far save_houses(Bytes output);
Word far save_units(Bytes output);
Word far save_structures(Bytes output);
Word far save_teams(Bytes output);
void far save_pc(Script far *script);
void far save_word(Cursor dest, Word far *used, int value);
void far save_long(Cursor dest, Word far *used, Dword value);
void far save_byte(Cursor dest, Word far *used, int value);
void far save_block(Cursor dest, Word far *used, const void far *source,
                    Word count);

#define PUT16(value) save_word(&output, &used, value)
#define PUT32(value) save_long(&output, &used, value)
#define PUT8(value) save_byte(&output, &used, value)
#define BLOCK(data, n) save_block(&output, &used, data, n)

#include "g_data.h"
#include "g_units.h"
#include "g_struct.h"
#include "g_houses.h"
#include "g_saves.h"
#include "g_mentat.h"
#include "e_time.h"

/* [330B:0000] INFO: the scenario record and the state of the game, in the
 * order load_info reads them. Pointers are written as record numbers, -1
 * for none.
 *
 * ORIGINAL: credit_start_limit is written twice. */
Word far save_info(Bytes output)
{
    Word used = 0;
    scenario.version = SCENARIO_VERSION;
    BLOCK(&scenario, sizeof scenario);
    PUT16(credit_start_limit);
    PUT16(view_origin);
    PUT16(selection_shown_tile);
    PUT8((signed char)ui_mode); /* EXACT: the cast */
    PUT8(placement_type);
    PUT16(selection_saved_tile);
    if (placement_type != -1)
        PUT16(placement_structure->index);
    else
        PUT16(-1);
    if (selected_unit)
        PUT16(selected_unit->index);
    else
        PUT16(-1);
    if (order_unit)
        PUT16(order_unit->index);
    else
        PUT16(-1);
    PUT16(order_action);
    PUT32(region_chosen);
    PUT16(scenario_number);
    PUT16(campaign_level);
    PUT32(hints_shown[0]);
    PUT32(hints_shown[1]);
    PUT32(clock_game_ticks - scenario_start_ticks);
    PUT16(credit_start_limit);
    BLOCK(starport_stock, sizeof starport_stock);
    PUT16(missile_countdown);
    if (missile_unit)
        PUT16(missile_unit->index);
    else
        PUT16(-1);
    /* v1.07: one word more, the starport that asked for a delivery. */
    PUT16(starport_index);
    return used;
}

/* [330B:0252] MAP: a number and a record for each tile that is unveiled,
 * has a unit, a structure or an animation on it, or whose ground is not
 * that of the generated map. */
Word far save_map(Bytes output)
{
    Word used = 0;
    int changed;
    register int i;
    for (i = 0; i < MAP_TILES; i++) {
        /* EXACT: changed is set in two statements. */
        changed = (map_records[i].flags &
                   (TILE_UNVEILED | TILE_UNIT | TILE_STRUCTURE |
                    TILE_ANIMATION)) != 0;
        if ((ground_images[i] & GROUND_CHANGED) ||
            ground_images[i] != map_records[i].ground)
            changed = 1;
        if (changed) {
            PUT16(i);
            BLOCK(&map_records[i], sizeof(Tile));
        }
    }
    return used;
}

/* [330B:0310] PLYR: the records of the houses in play. */
Word far save_houses(Bytes output)
{
    Word used = 0;
    House far *current;
    House copy;
    for (current = house_first(0); current; current = house_next(0)) {
        memcpy(&copy, current, sizeof copy);
        BLOCK(&copy, sizeof copy);
    }
    return used;
}

/* [330B:037E] UNIT: the unit records, the script position made a number. */
Word far save_units(Bytes output)
{
    Word used = 0;
    Unit far *current;
    Unit copy;
    for (current = unit_first(0, -1, -1); current; current = unit_next(0)) {
        memcpy(&copy, current, sizeof copy);
        save_pc(&copy.script);
        BLOCK(&copy, sizeof copy);
    }
    return used;
}

/* [330B:0406] BLDG: the structure records, likewise. */
Word far save_structures(Bytes output)
{
    Word used = 0;
    Structure far *current;
    Structure copy;
    for (current = structure_first(0, -1, -1); current;
         current = structure_next(0)) {
        memcpy(&copy, current, sizeof copy);
        save_pc(&copy.script);
        BLOCK(&copy, sizeof copy);
    }
    return used;
}

/* [330B:048B] TEAM: the team records, likewise. */
Word far save_teams(Bytes output)
{
    Word used = 0;
    Team far *current;
    Team copy;
    for (current = team_first(0, -1); current; current = team_next(0)) {
        memcpy(&copy, current, sizeof copy);
        save_pc(&copy.script);
        BLOCK(&copy, sizeof copy);
    }
    return used;
}

/* [330B:050C] Replace the pointers of a script by what the file keeps: the
 * position as a word number in the data of the program script, and no
 * program script. */
void far save_pc(Script far *script)
{
    /* v1.07: a null instruction, a script that stands still, stays null. */
    if (script->instruction)
        script->instruction =
            (Word far *)(((long)script->instruction -
                          (long)script->image->data) /
                         2);
    script->image = 0;
}

/* [330B:0551] Append a double word and count it. */
void far save_long(Cursor dest, Word far *used, Dword value)
{
    Dword far *far *cursor = (Dword far *far *)dest;
    **cursor = value;
    (*cursor)++;
    *used += 4;
}

/* [330B:0588] Append a word. */
void far save_word(Cursor dest, Word far *used, int value)
{
    Word far *far *cursor = (Word far *far *)dest;
    **cursor = value;
    (*cursor)++;
    *used += 2;
}

/* [330B:05B8] Append a byte.
 * EXACT: the local copy of dest, here and in save_block. */
void far save_byte(Cursor dest, Word far *used, int value)
{
    Cursor cursor = dest;
    **cursor = value;
    (*cursor)++;
    (*used)++;
}

/* [330B:05E6] Append count bytes. */
void far save_block(Cursor dest, Word far *used, const void far *source,
                    register Word count)
{
    Cursor cursor = dest;
    memcpy(*cursor, source, count);
    *cursor += count;
    *used += count;
}
