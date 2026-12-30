/* The structure pool: 82 records for all structures of the game, and the
 * list of those in use, with the routines that take a record, free it
 * and search the list by owner and type.
 *
 * Resident segment 0E53 (directory row 19), 0003..039C, with the data
 * DS:3198..319D and DS:7CF6..7E93. One original source file; the names
 * are assigned, not historical. The bytes 0E53:0000..0002 are the end of
 * row 18.
 *
 * Main data
 *   structure_pool   the records (Structure, structur.h); a slot is in
 *                    use while its flag OBJECT_USED is set
 *   structure_list   pointers to the records in use, in the order they
 *                    were taken; after structure_recount in slot order
 *   PoolSearch       the state of a search (object.h); a caller that
 *                    gives none shares structure_cursor
 *
 * Build: bcc -ml -i64. */
#include <string.h>
#include "dune2.h"

/* v1.07: 82 records, of which structure_allocate gives 79 to structures
 * that stand on the map; v1.0 had 80 for all. The last three are kept for
 * the types that become plain tiles, one each. */
#define SLOT_WALL   79
#define SLOT_SLAB4  80
#define SLOT_SLAB   81

/* The list has room for 20 pointers beyond the number of records.
 * A reserved slot can occur more than once. The size follows from
 * the start of the next file. GUESS: this is one array. */
#define LIST_SIZE 102

/* [DS:3198] The pool, in a buffer that initialize_game provides. */
Structure far *structure_pool = 0;

/* [DS:319C] The number of entries of the list. */
unsigned structure_count = 0;

/* EXACT: the uninitialized data stands in front of the declaration headers,
 * highest address first (dune2.h). */
Structure far *structure_list[LIST_SIZE]; /* [DS:7CFC] */
PoolSearch structure_cursor;              /* [DS:7CF6] */

#include "g_data.h"
#include "g_struct.h"
#include "g_houses.h"
#include "g_script.h"
#include "e_memory.h"

/* [0E53:0003] Rebuild the list from the records in use, in slot order,
 * and clear House.unit_count.
 *
 * v1.07: v1.0 counted the structures of each house into unit_count, the
 * member that unit_recount (unitpool.c) uses for the units. Now it is
 * only cleared, so it is right when unit_recount runs after this. */
void far structure_recount(void)
{
    Structure far *entry;
    House far *house;
    register int index;

    for (house = house_first(0); house; house = house_next(0))
        house->unit_count = 0;
    structure_count = 0;
    for (index = 0; index < STRUCTURE_POOL; index++) {
        entry = structure_pool + index;
        if (entry->flags & OBJECT_USED) {
            structure_list[structure_count] = entry;
            structure_count++;
        }
    }
}

/* [0E53:00A3] Empty the list, take a buffer for the pool and clear it.
 *
 *   buffer   null: keep the pool there is
 *   returns  the number of bytes the pool needs */
unsigned long far structure_pool_initialize(void far *buffer)
{
    structure_count = 0;
    if (buffer)
        structure_pool = memory_normalize(buffer);
    if (structure_pool)
        memset(structure_pool, 0, STRUCTURE_POOL * sizeof(Structure));
    return STRUCTURE_POOL * sizeof(Structure);
}

/* [0E53:00F1] Forget the pool and empty the list. Nothing in the program
 * calls it. */
void far structure_reset(void)
{
    structure_pool = 0;
    structure_count = 0;
}

/* [0E53:0108] Start a search.
 *
 *   cursor       its state; null for the shared structure_cursor
 *   owner, type  what to look for, -1 for any
 *   returns      the first match, or null */
Structure far *far structure_first(PoolSearch far *cursor, int owner, int type)
{
    if (!cursor) cursor = &structure_cursor;
    cursor->owner = owner;
    cursor->type = type;
    cursor->index = -1;
    return structure_next(cursor);
}

/* [0E53:0148] The next match of a search, or null. A structure that is
 * not on the map is passed over, except while checks_suspended is set.
 *
 * DEFECT: the state is a place in the list. When the structure found
 * last is freed before this call, the list closes up and the search
 * passes over the one behind it. */
Structure far *far structure_next(PoolSearch far *cursor)
{
    Structure far *item;
    int owner;
    register int i, type;

    if (!cursor) cursor = &structure_cursor;
    owner = cursor->owner;
    type = cursor->type;
    i = cursor->index;
    /* EXACT: the casts of the count, here and in structure_free */
    if (i < (int)structure_count) i++;
    for (; i < (int)structure_count; i++) {
        item = structure_list[i];
        if ((!(item->flags & OBJECT_OFF_MAP) || checks_suspended) &&
            (owner == -1 || owner == item->owner) &&
            (type == -1 || type == item->type)) {
            cursor->index = i;
            return item;
        }
    }
    cursor->index = i;
    return 0;
}

/* [0E53:01F3] Take a record, clear it and add it to the list. It is not
 * on the map yet and has no owner; structure_create goes on from here.
 *
 *   requested  the slot, or -1 for the first free one
 *   returns    the record; null if the slot is taken, none is
 *              free or there is no pool
 *
 * v1.07: a slab, a large slab and a wall get the record that is kept for
 * the type, whatever was requested, so they can be built when the pool is
 * full.
 *
 * ORIGINAL: a request other than -1 is not checked against the size of
 * the pool. The three kept records are not checked for being in use: a
 * second slab in work shares the record of the first, and the list then
 * has it twice. */
Structure far *far structure_allocate(int requested, int type)
{
    register int i = requested;
    Structure far *item = 0;

    if (structure_pool) {
        switch (type) {
        case STRUCTURE_SLAB:
            i = SLOT_SLAB;
            item = &structure_pool[i];
            break;
        case STRUCTURE_SLAB4:
            i = SLOT_SLAB4;
            item = &structure_pool[i];
            break;
        case STRUCTURE_WALL:
            i = SLOT_WALL;
            item = &structure_pool[i];
            break;
        default:
            if (i == -1) {
                for (i = 0; i < SLOT_WALL; i++) {
                    if (!(structure_pool[i].flags & OBJECT_USED)) {
                        item = &structure_pool[i];
                        break;
                    }
                }
            } else if (!(structure_pool[i].flags & OBJECT_USED))
                item = &structure_pool[i];
            break;
        }
        if (item) {
            memset(item, 0, sizeof(*item));
            item->index = i;
            item->type = type;
            item->flags = OBJECT_USED | OBJECT_ALLOCATED;
            item->events = 0;
            item->delay = 0;
            item->link = -1;
            structure_list[structure_count] = item;
            structure_count++;
        }
    }
    return item;
}

/* [0E53:02F5] Give a record back: stop its script, clear its flags and
 * take it out of the list. The other members keep their values, and some
 * callers still read them. */
void far structure_free(Structure far *structure)
{
    register int i;

    script_state_initialize(&structure->script, &build_script);
    structure->flags = 0;
    for (i = 0; i < (int)structure_count; i++) {
        if (structure_list[i] == structure) {
            structure_count--;
            if (i < (int)structure_count)
                memcpy(&structure_list[i], &structure_list[i + 1],
                       (structure_count - i) * sizeof(Structure far *));
        }
    }
}

/* [0E53:0371] The record of a slot, in use or not; null for an index
 * outside the pool. */
Structure far *far structure_by_index(int index)
{
    if (index >= 0 && index < STRUCTURE_POOL) return structure_pool + index;
    return 0;
}
