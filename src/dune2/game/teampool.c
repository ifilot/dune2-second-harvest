/* The team pool: the records of the teams of computer units.
 *
 * Resident segment 0E1B (directory row 18), 000A..0383. One original
 * source file; the names are assigned, not historical. The bytes
 * 0E1B:0000..0009 belong to the file before it.
 *
 * Main data
 *   team_pool   TEAM_POOL records (Team, team.h)
 *   team_list   the records in use; team_first and team_next go through
 *               this list
 *
 * Teams are made by the scenario loader (scenload.c, team_create) or
 * read from a saved game (loadgame.c), which writes the records itself
 * and calls team_recount. What a team does is in team.c.
 *
 * Build: bcc -ml -y -i64. */
#include <string.h>
#include "dune2.h"

/* The initialized data of this file, DS:3192..3197. */
Team far *team_pool = 0; /* [DS:3192] TEAM_POOL records */
int team_count = 0;      /* [DS:3196] entries of team_list */

/* The uninitialized data of this file, DS:7CB0..7CF5.
 * EXACT: defined in front of the declaration headers, highest address first
 * (dune2.h). */
Team far *team_list[TEAM_POOL]; /* [DS:7CB6] the records in use */
PoolSearch team_cursor;         /* [DS:7CB0] for calls without a cursor
                                 * of their own */

#include "g_data.h"
#include "g_houses.h"
#include "g_script.h"
#include "e_memory.h"

/* [0E1B:000A] Make the list of the teams in use again from the pool. */
void far team_recount(void)
{
    Team far *team;
    register int i;
    team_count = 0;
    for (i = 0; i < TEAM_POOL; i++) {
        team = &team_pool[i];
        if (team->used) {
            team_list[team_count] = team;
            team_count++;
        }
    }
}

/* [0E1B:0061] Empty the pool.
 *
 *   block    memory for the pool, or 0 to keep the present pool
 *   returns  the number of bytes a pool needs */
unsigned long far team_pool_initialize(void far *block)
{
    team_count = 0;
    if (block) team_pool = memory_normalize(block);
    if (team_pool) memset(team_pool, 0, TEAM_POOL * sizeof(Team));
    return TEAM_POOL * sizeof(Team);
}

/* [0E1B:00AF] Forget the pool and empty the list. Nothing in the program
 * calls it. */
void far team_reset(void)
{
    team_pool = 0;
    team_count = 0;
}

/* [0E1B:00C6] Start going through the teams.
 *
 *   cursor   0 uses the one of this file
 *   owner    the house whose teams are wanted, -1 for all
 *   returns  the first team, or 0 */
Team far *far team_first(PoolSearch far *cursor, int owner)
{
    if (!cursor) cursor = &team_cursor;
    cursor->owner = owner;
    cursor->index = -1;
    return team_next(cursor);
}

/* [0E1B:00FC] The next team of the owner in the cursor, or 0 after the
 * last. */
Team far *far team_next(PoolSearch far *cursor)
{
    Team far *team;
    register int i;
    register int owner;
    if (!cursor) cursor = &team_cursor;
    owner = cursor->owner;
    i = cursor->index;
    if (i < team_count) i++;
    for (; i < team_count; i++) {
        team = team_list[i];
        if (owner == -1 || team->owner == owner) {
            cursor->index = i;
            return team;
        }
    }
    cursor->index = i;
    return 0;
}

/* [0E1B:0175] Claim a record, clear it and add it to the list.
 *
 *   index    the slot, or -1 for the first free one
 *   returns  the record, or 0 if the slot is in use, none is free or
 *            there is no pool
 *
 * ORIGINAL: a slot that is given is not checked against the size of the
 * pool. */
Team far *far team_allocate(register int index)
{
    Team far *team = 0;
    if (team_pool) {
        if (index == -1) {
            for (index = 0; index < TEAM_POOL; index++) {
                if (!team_pool[index].used) {
                    team = &team_pool[index];
                    break;
                }
            }
        } else if (!team_pool[index].used)
            team = &team_pool[index];
        if (team) {
            memset(team, 0, sizeof *team);
            team->index = index;
            team->used = 1;
            team_list[team_count] = team;
            team_count++;
        }
    }
    return team;
}

/* [0E1B:0251] Create a team without members and start its script.
 *
 *   action   what the team does: the entry of the team script, by the
 *            index of the word in team_action_names (globals.c)
 *   kind     the movement of its units, MOVEMENT_...
 *   minimum  other teams may take members while it has no more than this
 *   maximum  it takes no more members than this
 *   returns  the team, or 0 when no record is free */
Team far *far team_create(int owner, register int action, int kind,
                          int minimum, int maximum)
{
    Team far *team = team_allocate(-1);
    if (team) {
        team->used = 1;
        team->owner = owner;
        team->initial_action = team->action = action;
        team->kind = kind;
        team->minimum = minimum;
        team->maximum = maximum;
        script_state_initialize(&team->script, &team_script);
        script_state_select_entry(&team->script, action);
        team->delay = 0;
    }
    return team;
}

/* [0E1B:02F3] Free a team and close up the list. Nothing in the program calls
 * it.
 *
 * ORIGINAL: the loop goes on after the match, past the entry that has
 * moved into the free place. memcpy copies between overlapping places
 * here. */
void far team_remove(Team far *team)
{
    register int i;
    team->used = 0;
    for (i = 0; i < team_count; i++) {
        if (team_list[i] == team) {
            team_count--;
            if (i < team_count)
                memcpy(&team_list[i], &team_list[i + 1],
                       (team_count - i) * sizeof(Team far *));
        }
    }
}

/* [0E1B:0358] The record with an index, whether it is in use or not; 0
 * for an index out of range.
 *
 * DEFECT: the range is 0..101, the pool has 16 records; 102 is the size
 * of the unit pool. See original-defects-notes.txt. */
Team far *far team_get(int index)
{
    if (index >= 0 && index < 102) return &team_pool[index];
    return 0;
}
