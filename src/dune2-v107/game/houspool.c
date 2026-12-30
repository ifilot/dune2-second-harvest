/* The house pool: the records of the houses in play.
 *
 * Resident segment 0E8C (directory row 20), 000C..025E. One original
 * source file; the names are assigned, not historical.
 *
 * Main data
 *   house_pool   one record for each house; the slot is the number of
 *                the house (HOUSE_HARKONNEN to HOUSE_MERCENARY)
 *   house_list   the records in use, in the order they were claimed;
 *                house_first and house_next go through this list
 *
 * Build: bcc -ml -y -i64. */
#include <string.h>
#include "dune2.h"

/* The initialized data of this file, DS:319E..31A3. */
House far *house_pool = 0; /* [DS:319E] HOUSE_TYPES records */
unsigned house_count = 0;  /* [DS:31A2] entries of house_list */

/* The uninitialized data of this file, DS:7E94..7EB1.
 * EXACT: defined in front of the declaration headers, highest address first
 * (dune2.h). */
House far *house_list[HOUSE_TYPES]; /* [DS:7E9A] the records in use */
PoolSearch house_cursor_default;    /* [DS:7E94] for calls without a
                                     * cursor of their own */

#include "g_houses.h"
#include "e_memory.h"

/* [0E8C:000C] Empty the pool.
 *
 *   buffer   memory for the pool, or 0 to keep the present pool
 *   returns  the number of bytes a pool needs
 *
 * ORIGINAL: house_get gives 0 for a record that is not in use, and none
 * is in use after the clear, so the maximum of 10 is never stored. */
unsigned long far house_pool_initialize(void far *buffer)
{
    House far *house;
    register int index;
    house_count = 0;
    if (buffer != 0) house_pool = (House far *)memory_normalize(buffer);
    if (house_pool != 0) memset(house_pool, 0, HOUSE_TYPES * sizeof(House));
    for (index = 0; index < HOUSE_TYPES; index++) {
        house = house_get(index);
        if (house != 0) house->unit_maximum = 10;
    }
    return HOUSE_TYPES * sizeof(House);
}

/* [0E8C:0089] Forget the pool and empty the list. Nothing in the program
 * calls it. */
void far house_reset(void)
{
    house_pool = 0;
    house_count = 0;
}

/* [0E8C:00A0] Claim the record of a house, clear it and add it to the
 * list.
 *
 *   slot     the number of the house
 *   returns  the record, or 0 if it is in use, there is no pool or the
 *            slot is outside it
 *
 * v1.07: v1.0 did not check the slot. */
House far *far house_allocate(int slot)
{
    House far *house;
    register int index = slot; /* EXACT */
    house = 0;                 /* EXACT: not in the declaration */
    if (house_pool && index >= 0 && index < HOUSE_TYPES &&
        !(house_pool[index].flags & HOUSE_FLAG_USED)) {
        house = &house_pool[index];
        memset(house, 0, sizeof *house);
        house->index = index;
        house->delivery_head = -1;
        house->flags = HOUSE_FLAG_USED;
        house_list[house_count] = house;
        house_count++;
    }
    return house;
}

/* [0E8C:013D] Free a house and close up the list. Nothing in the program
 * calls it.
 *
 * ORIGINAL: the last pointer is left behind the end of the list, and
 * the loop goes on after the match, past the entry that has moved into
 * the free place. memcpy copies between overlapping places here. */
void far house_remove(House far *house)
{
    register int index;
    for (index = 0; index < (int)house_count; index++) {
        if (house_list[index] == house) {
            house_count--;
            house->flags = 0;
            if (index < (int)house_count)
                memcpy(&house_list[index], &house_list[index + 1],
                       (house_count - index) * sizeof(House far *));
        }
    }
}

/* [0E8C:01A2] The record of a house, or 0 if the house is not in play.
 *
 * ORIGINAL: neither the index nor the presence of a pool is checked. */
House far *far house_get(int index)
{
    if (house_pool[index].flags & HOUSE_FLAG_USED) return &house_pool[index];
    return 0;
}

/* [0E8C:01D9] Start going through the houses in play.
 *
 *   cursor   0 uses the one of this file
 *   returns  the first house, or 0 */
House far *far house_first(PoolSearch far *cursor)
{
    if (!cursor) cursor = &house_cursor_default;
    cursor->index = -1;
    return house_next(cursor);
}

/* [0E8C:0206] The next house in play, or 0 after the last. The owner
 * and the type of the cursor are not looked at. */
House far *far house_next(PoolSearch far *cursor)
{
    House far *house;
    register int index;
    if (!cursor) cursor = &house_cursor_default;
    index = cursor->index;
    if (index < (int)house_count) index++;
    cursor->index = index;
    if (index < (int)house_count) {
        house = house_list[index]; /* EXACT: returned through a local */
        return house;
    }
    return 0;
}
