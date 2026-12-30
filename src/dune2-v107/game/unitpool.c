/* The unit pool and the list of the units in play: setting up, making and
 * freeing a record, going through the units, and the order they are drawn
 * in.
 *
 * Resident segment 0DBC (directory row 17), 0000..05FA. One original
 * source file; the names are assigned, not historical.
 *
 * Main data
 *   unit_pool   UNIT_POOL records of Unit; each unit type has a range of
 *               slots in it (UnitType.first_slot, last_slot)
 *   unit_list   pointers to the records in use, unit_list_count of them
 *
 * How the routines relate
 *   unit_pool_initialize gets the memory at the start of the program and
 *   clears the pool for each game. unit_allocate and unit_free keep pool,
 *   list and House.unit_count in step; unit_create and unit_remove
 *   (unit.c) are built on them. When a scenario or a saved game has been
 *   loaded, unit_recount makes list and counts again from the pool.
 *   unit_first and unit_next go through the list.
 *
 * Build: bcc -ml -y -i64. */
#include <string.h>
#include "dune2.h"

/* The initialized data of this file. */
Unit far *unit_pool = 0; /* [DS:318C] */
int unit_list_count = 0; /* [DS:3190] */

/* The uninitialized data of this file.
 * EXACT: defined in front of the declaration headers, highest address first
 * (dune2.h has the reason). */
Unit far *unit_list[UNIT_POOL]; /* [DS:7B18] the units in use */
PoolSearch unit_cursor;         /* [DS:7B12] for callers without one */

#include "g_data.h"
#include "g_flow.h"
#include "g_units.h"
#include "g_houses.h"
#include "g_script.h"
#include "g_tiles.h"
#include "e_memory.h"

/* [0DBC:0000] One pass of a bubble sort of the list, by the place on the
 * map from top to bottom, so that a unit further down is drawn over one
 * further up. A unit on foot counts as one tile further up. Called once
 * for each update of the map view; one pass need not sort the list.
 *
 * v1.07: it also counts the units the player sees, his own and allied
 * ones apart from the others, into the record of his house. v1.0 changed
 * the two counts whenever a unit came into sight or went out of it
 * (level.c).
 * DEFECT: the loop ends one short of the end of the list, so the unit
 * that stands last is not counted. When two units change places, the
 * first one is looked at again and the other one not at all. */
void far unit_list_sort_pass(void)
{
    Unit far *first;
    Unit far *second;
    int second_y;
    register int first_y;
    register int i;

    player_house_record->enemies = 0; /* v1.07: new */
    player_house_record->allies = 0;
    for (i = 0; i < unit_list_count - 1; i++) {
        first = unit_list[i];
        second = unit_list[i + 1];
        /* v1.07: new, the count of the units in sight. */
        if ((first->seen & (1 << player_house)) &&
            !(first->flags & OBJECT_OFF_MAP)) {
            if (allied(first->owner, player_house))
                player_house_record->allies++;
            else
                player_house_record->enemies++;
        }
        first_y = position_y(first->position);
        second_y = position_y(second->position);
        if (unit_types[first->type].movement == MOVEMENT_FOOT)
            first_y -= 0x100;
        if (unit_types[second->type].movement == MOVEMENT_FOOT)
            second_y -= 0x100;
        if (first_y > second_y) {
            unit_list[i] = second;
            unit_list[i + 1] = first;
        }
    }
}

/* [0DBC:00DE] Empty the list and clear the pool.
 *
 *   block    the memory for a new pool; null keeps the one there is
 *   returns  the size of a pool in bytes */
unsigned long far unit_pool_initialize(void far *block)
{
    unit_list_count = 0;
    if (block) unit_pool = memory_normalize(block);
    if (unit_pool) memset(unit_pool, 0, UNIT_POOL * sizeof(Unit));
    return UNIT_POOL * sizeof(Unit);
}

/* [0DBC:012C] Make the list, in the order of the pool, and the unit
 * counts of the houses again from the records in use.
 *
 * v1.07: structure_recount (strupool.c) no longer counts the structures
 * into the same member, House.unit_count, but still sets it to 0 for
 * every house, so this routine has to run after it. */
void far unit_recount(void)
{
    Unit far *unit;
    House far *house;
    register int index;

    for (house = house_first(0); house; house = house_next(0))
        house->unit_count = 0;
    unit_list_count = 0;
    for (index = 0; index < UNIT_POOL; index++) {
        unit = unit_pool + index;
        if (unit->flags & OBJECT_USED) {
            house_get(unit->owner)->unit_count++;
            unit_list[unit_list_count] = unit;
            unit_list_count++;
        }
    }
}

/* [0DBC:01CB] Forget the pool and empty the list. Nothing in the program
 * calls it. */
void far unit_list_reset(void)
{
    unit_pool = 0;
    unit_list_count = 0;
}

/* [0DBC:01E2] The first unit of a search; unit_next gives the others.
 *
 *   cursor   keeps the state of the search; null takes unit_cursor
 *   house    the house the unit fights for (unit_house); -1 any
 *   type     UNIT_..., -1 any
 *   returns  the unit, null when there is none */
Unit far *far unit_first(PoolSearch far *cursor, int house, int type)
{
    if (!cursor) cursor = &unit_cursor;
    cursor->owner = house;
    cursor->type = type;
    cursor->index = -1;
    return unit_next(cursor);
}

/* [0DBC:0222] The next unit of the search that unit_first began; null at
 * the end. A unit off the map is passed over, unless checks_suspended is
 * set. */
Unit far *far unit_next(PoolSearch far *cursor)
{
    Unit far *unit;
    int house;
    register int type;
    register int index;

    if (!cursor) cursor = &unit_cursor;
    house = cursor->owner;
    type = cursor->type;
    index = cursor->index;
    if (index < unit_list_count) index++;
    for (; index < unit_list_count; index++) {
        unit = unit_list[index];
        if (!(unit->flags & OBJECT_OFF_MAP) || checks_suspended) {
            if ((house == -1 || unit_house(unit) == house) &&
                (type == -1 || unit->type == type)) {
                cursor->index = index;
                return unit;
            }
        }
    }
    cursor->index = index;
    return 0;
}

/* [0DBC:02D2] Is there a unit that fights for this house and has this
 * type? -1 stands for any. v1.07: units off the map count only while
 * checks_suspended is set, as in unit_next; in v1.0 they always did. */
int far unit_exists(int house, int type)
{
    Unit far *unit;
    register int index;

    for (index = 0; index < unit_list_count; index++) {
        unit = unit_list[index];
        if ((house == -1 || unit_house(unit) == house) &&
            (type == -1 || unit->type == type)) {
            if (checks_suspended || !(unit->flags & OBJECT_OFF_MAP)) return 1;
        }
    }
    return 0;
}

/* [0DBC:0334] Take a record from the pool and put it on the list.
 *
 *   requested  the slot wanted; 0 or less takes the first free one in the
 *              range of the type
 *   type       UNIT_..., -1 gives null
 *   owner      the house, -1 gives null
 *   returns    the unit, cleared but for the members set below; null when
 *              the slot is taken or no slot is free
 *
 * A house that has its unit_maximum gets no more, except aircraft and
 * sandworms (MOVEMENT_AIR and _SLITHER), or while checks_suspended is
 * set.
 *
 * ORIGINAL: slot 0 cannot be asked for, and a slot past the pool or
 * outside the range of the type is not refused. */
Unit far *far unit_allocate(int requested, int type, int owner)
{
    register int i = requested;
    Unit far *unit = 0;
    int first, last;
    House far *house;

    if (type == -1 || owner == -1) return 0;
    if (unit_pool) {
        house = house_get(owner);
        if (house->unit_count >= house->unit_maximum &&
            unit_types[type].movement != MOVEMENT_AIR &&
            unit_types[type].movement != MOVEMENT_SLITHER && !checks_suspended)
            return unit; /* EXACT: the variable, null still */
        if (i <= 0) {
            first = unit_types[type].first_slot;
            last = unit_types[type].last_slot;
            for (i = first; i <= last; i++) {
                if (!(unit_pool[i].flags & OBJECT_USED)) {
                    unit = &unit_pool[i];
                    break;
                }
            }
        } else if (!(unit_pool[i].flags & OBJECT_USED)) {
            unit = &unit_pool[i];
        }
        if (unit) {
            house->unit_count++;
            memset(unit, 0, sizeof(*unit));
            unit->index = i;
            unit->owner = owner;
            unit->type = type;
            unit->flags = OBJECT_USED | OBJECT_ALLOCATED;
            unit->events = OBJECT_EVENT_IS_UNIT;
            unit->delay = 0;
            unit->route[0] = -1; /* no route */
            unit->link = -1;     /* no unit linked */
            /* v1.07: a sandworm goes after 3 attacks, not after 5. */
            if (type == UNIT_SANDWORM) unit->load = 3;
            unit_list[unit_list_count] = unit;
            unit_list_count++;
        }
    }
    return unit;
}

/* [0DBC:04F5] Give the record of a unit back to the pool and take it off
 * the list and out of the count of its owner. Its script stops.
 *
 * ORIGINAL: the gap in the list is closed with memcpy although source and
 * target overlap; it needs a copy that runs from the low address up. */
void far unit_free(Unit far *unit)
{
    register int i;

    script_state_initialize(&unit->script, &unit_script);
    unit->flags = 0;
    for (i = 0; i < unit_list_count; i++) {
        if (unit_list[i] == unit) {
            unit_list_count--;
            house_get(unit->owner)->unit_count--;
            if (i < unit_list_count)
                memcpy(&unit_list[i], &unit_list[i + 1],
                       (unit_list_count - i) * sizeof(Unit far *));
            break;
        }
    }
}

/* [0DBC:058A] The unit in a slot, in use or not; null when there is no
 * such slot. v1.07: null too while there is no pool. */
Unit far *far unit_get(int index)
{
    if (unit_pool && index >= 0 && index < UNIT_POOL) return unit_pool + index;
    return 0;
}

/* [0DBC:05B6] The team of a unit; null when it has none. */
Team far *far unit_team(Unit far *unit)
{
    Team far *team = 0;

    if (unit && unit->team) team = team_get(unit->team - 1);
    return team;
}
