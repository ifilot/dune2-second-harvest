/* Teams of computer units: the tick that runs their scripts and the
 * callbacks of the script program TEAM.EMC.
 *
 * Resident segment 1461 (directory row 31), 000D..0A72. One original
 * source file; the names are assigned, not historical. The bytes
 * 1461:0000..000C belong to the segment before it.
 *
 * Main data
 *   Team         a record of the team pool (teampool.c), team.h
 *   script_team  the team whose script runs: TEAM. Every callback works
 *                on it.
 *   Unit.team    the index of the team of a unit plus 1, 0 for none
 *                (teammemb.c). The members of a team are found by going
 *                through all units of its house.
 * Team.staging_tile: where the team gathers near its target, or 0
 * (Find_Approach_Cell in map.c).
 *
 * How the routines relate
 *   team_update_all runs one instruction for each team in a pass. The
 *   program has one entry for each action of a team; team_action and
 *   team_restore change the entry. For the rest the program has these:
 *   team_recruit finds a member, team_centroid and team_formation keep
 *   the members together, team_attack picks a target and team_strike
 *   sends the members against it.
 *
 * Build: bcc -ml -y -i64. */
#include <stdio.h>
#include "dune2.h"
#include "g_data.h"
#include "g_units.h"
#include "g_houses.h"
#include "g_script.h"
#include "g_tiles.h"
#include "g_widget.h"
#include "e_memory.h"
#include "e_time.h"

/* The team whose script runs, and the values its callback is given: the
 * one on top of the stack and those below it. */
#define TEAM script_team
#define ARGUMENT(n) state->stack[state->stack_index + (n)]

/* Whether a unit is a member of the team. */
#define MEMBER(unit) ((unit)->team - 1 == TEAM->index)

/* The initialized data of this file, DS:580E..5851. */

/* [DS:580E] The team whose script runs; null after a whole pass. */
Team far *script_team = 0;

/* [DS:5812] The callbacks of TEAM.EMC, by number. */
/* clang-format off */
ScriptCallback team_callbacks[15] = {
    script_delay,                   /*  0 */
    team_message,                   /*  1 */
    team_members,                   /*  2 */
    team_recruit,                   /*  3 */
    team_centroid,                  /*  4 */
    team_formation,                 /*  5 */
    team_attack,                    /*  6 */
    team_strike,                    /*  7 */
    team_action,                    /*  8 */
    team_restore,                   /*  9 */
    vm_random_delay,                /* 10 */
    vm_dialog,                      /* 11 */
    team_minimum,                   /* 12 */
    team_target,                    /* 13 */
    team_unused                     /* 14 */
};
/* clang-format on */

/* [DS:584E] The value of clock_game_ticks at which the next pass is
 * due. */
static long next_tick = 0;

/* [1461:000D] Run one script instruction for every team, every 5 to 12
 * game ticks. Teams of a house that has not met an enemy yet
 * (HOUSE_FLAG_CONTACT) wait. Team.delay counts these passes, not ticks.
 *
 * ORIGINAL: when the script of a team stops, the pass ends and the
 * teams after it get no turn. */
void far team_update_all(void)
{
    register int due = 0;
    if (next_tick <= clock_game_ticks) {
        due = 1;
        next_tick = clock_game_ticks + (random_next() & 7) + 5;
    }
    if (!due) return;
    for (TEAM = team_first(0, -1); TEAM; TEAM = team_next(0)) {
        house_current = house_get(TEAM->owner);
        if (house_current->flags & HOUSE_FLAG_CONTACT) {
            if (TEAM->delay == 0) {
                if (script_ready(&TEAM->script)) {
                    if (debug_mode) {
                        unused_3348 = 0;
                        script_run_count++;
                        /* The stack grows down from 15. */
                        if (SCRIPT_STACK - TEAM->script.stack_index >
                            script_stack_peak)
                            script_stack_peak = SCRIPT_STACK -
                                                TEAM->script.stack_index;
                    }
                    if (!script_step(&TEAM->script)) return;
                }
            } else
                TEAM->delay--;
        }
    }
}

/* [1461:0128] Callback 14: does nothing.
 *
 *   returns  0 */
unsigned far team_unused(Script far *state)
{
    return 0;
}

/* [1461:0131] Callback 1: show a text of the script program in the
 * message bar, for a team of the player only. The stack holds the number
 * of the text and three values for its format; the text part of the
 * program begins with a table of offsets, high byte first.
 *
 *   returns  0
 *
 * ORIGINAL: the length of the formatted text is not checked against the
 * 100 bytes. */
unsigned far team_message(Script far *state)
{
    const char far *format;
    char text[100];
    if (TEAM->owner == player_house) {
        format =
            (const char far *)state->image->text +
            word_swap_bytes(((unsigned far *)state->image->text)[ARGUMENT(0)]);
        sprintf(text, format, ARGUMENT(1), ARGUMENT(2), ARGUMENT(3));
        message_bar_update(text, 0);
    }
    return 0;
}

/* [1461:01F3] Callback 2: the number of members. */
unsigned far team_members(Script far *state)
{
    return TEAM->members;
}

/* [1461:0202] Callback 12: the minimum number of members. */
unsigned far team_minimum(Script far *state)
{
    return TEAM->minimum;
}

/* [1461:0211] Callback 13: a reference to the target, or 0. */
unsigned far team_target(Script far *state)
{
    return TEAM->target;
}

/* [1461:0220] Callback 3: take one more unit into the team: the unit
 * without a team that is nearest to the centre, or else the nearest one
 * of a team that has no more members than its minimum. It must have the
 * kind of movement of the team.
 * v1.07: a saboteur is not taken.
 *
 *   returns  how many more units the team can take; 0 also when it is
 *            full or no unit is found
 *
 * ORIGINAL: a distance of 0 counts as "none yet", so a unit found at
 * the centre itself gives way to the next one.
 * DEFECT: the team itself is not left out: when it has no more
 * members than its minimum, one of them can be the unit that is taken,
 * and nothing is gained. */
unsigned far team_recruit(Script far *state)
{
    Unit far *unit, far *free_unit = 0, far *assigned = 0;
    register int distance;
    register int nearest = 0;
    int alternate = 0;
    if (TEAM->members >= TEAM->maximum) return 0;
    for (unit = unit_first(0, TEAM->owner, -1); unit; unit = unit_next(0)) {
        if (unit->flags & UNIT_FLAG_NOT_BUILT) continue;
        if (unit->type == UNIT_SABOTEUR) continue; /* v1.07: new */
        if (unit_types[unit->type].movement != TEAM->kind) continue;
        if (!unit->team) {
            distance = position_distance(TEAM->center, unit->position);
            if (distance < nearest || !nearest) {
                nearest = distance;
                free_unit = unit;
            }
        } else {
            Team far *donor = team_get(unit->team - 1);
            if (donor->members <= donor->minimum) {
                distance = position_distance(TEAM->center, unit->position);
                if (distance < alternate || !alternate) {
                    alternate = distance;
                    assigned = unit;
                }
            }
        }
    }
    if (!free_unit) free_unit = assigned;
    if (free_unit) {
        team_leave(free_unit);
        return team_join(TEAM, free_unit);
    }
    return 0;
}

/* [1461:03BA] Callback 4: work out the centre of the team, the mean of
 * the tiles of its members. A team without members keeps its centre.
 *
 *   returns  the mean distance of the members from the centre in tiles,
 *            0 without members
 *
 * DEFECT: within 10 tiles of the target the place to gather becomes
 * tile 2, in the top row of the map. Everywhere else the member is a
 * tile that was worked out, or 0 for none. v1.07: still so, but
 * team_strike does not use the place any more. */
unsigned far team_centroid(Script far *state)
{
    Unit far *unit;
    unsigned y, distance;
    register unsigned count;
    register unsigned x;
    count = 0;
    distance = 0;
    x = 0;
    y = 0;
    for (unit = unit_first(0, TEAM->owner, -1); unit; unit = unit_next(0)) {
        if (MEMBER(unit)) {
            count++;
            x += position_tile_x(unit->position);
            y += position_tile_y(unit->position);
        }
    }
    if (count) {
        x /= count;
        y /= count;
        TEAM->center = position_swap_bytes(x, y);
        for (unit = unit_first(0, TEAM->owner, -1); unit;
             unit = unit_next(0)) {
            if (MEMBER(unit))
                distance += position_tile_distance(unit->position,
                                                   TEAM->center);
        }
        distance /= count;
        if (TEAM->target && TEAM->staging_tile &&
            (int)tile_distance(tile_pack(x, y),
                               reference_tile(TEAM->target)) <= 10)
            TEAM->staging_tile = 2;
    }
    return distance;
}

/* [1461:053A] Callback 5: bring the members together. The value on top
 * of the stack is a radius in tiles. A member farther than that from
 * the centre moves to a random place within the radius; the others
 * guard. A member that is on its way and nearer to its goal than the
 * centre is may be 2 tiles farther off.
 *
 *   returns  the number of members sent to move */
unsigned far team_formation(Script far *state)
{
    Unit far *unit;
    unsigned to_goal, to_center, center_to_goal;
    unsigned long goal;
    register unsigned moved = 0;
    register unsigned radius = ARGUMENT(0);
    for (unit = unit_first(0, TEAM->owner, -1); unit; unit = unit_next(0)) {
        if (!MEMBER(unit)) continue;
        goal = reference_position(unit->target_move);
        to_center = position_tile_distance(unit->position, TEAM->center);
        if (unit->target_move) {
            to_goal = position_tile_distance(unit->position, goal);
            center_to_goal = position_tile_distance(TEAM->center, goal);
        } else
            to_goal = center_to_goal = 64;
        if ((to_goal < center_to_goal && radius + 2 < to_center) ||
            (to_goal >= center_to_goal && to_center > radius)) {
            unit_set_action(unit, ACTION_MOVE);
            /* random_move takes the radius in 1/16 tile. */
            unit_set_goal(unit,
                          reference_make(position_tile(random_move(
                                             TEAM->center, radius << 4, 1)),
                                         REFERENCE_TILE));
            moved++;
        } else
            unit_set_action(unit, ACTION_GUARD);
    }
    return moved;
}

/* [1461:06BD] Callback 6: pick a target: that of the first member for
 * which choose_target finds one. A new target also gets a tile near it
 * where the team gathers.
 *
 *   returns  a reference to the target, or 0; the old target then stays
 *
 * The modes of choose_target: 4 prefers a building to a unit, 0 goes by
 * priority. */
unsigned far team_attack(Script far *state)
{
    PoolSearch cursor;
    Unit far *unit;
    register unsigned target;
    for (unit = unit_first(&cursor, TEAM->owner, -1); unit;
         unit = unit_next(&cursor)) {
        if (MEMBER(unit)) {
            target = choose_target(
                unit, TEAM->action == TEAM_ACTION_KAMIKAZE ? 4 : 0);
            if (target) {
                if (TEAM->target != target) {
                    TEAM->target = target;
                    TEAM->staging_tile = Find_Approach_Cell(
                        position_tile(unit->position), reference_tile(target));
                }
                return target;
            }
        }
    }
    return 0;
}

/* [1461:077F] Callback 7: send the members against the target. In a
 * kamikaze team with a place to gather they move there (v1.07: not any
 * more, see below). Otherwise a
 * member that does not attack the target yet, or that stands within its
 * weapon range without a goal, gets the target and a tile near it to
 * go to: on the side of the target where the member is, give or take a
 * quarter turn, or the tile of the target if that one is occupied.
 *
 *   returns  0
 *
 * DEFECT: the tile is next to that of the target or the same one,
 * whatever the weapon range is, because move_heading goes 255 units at
 * most, less than a tile. */
unsigned far team_strike(Script far *state)
{
    Unit far *unit;
    unsigned long goal;
    unsigned tile;
    int range;
    register int angle;
    register unsigned staging;
    if (!TEAM->target) return 0;
    goal = reference_position(TEAM->target);
    staging = 0;
    if (TEAM->staging_tile)
        staging = reference_make(TEAM->staging_tile, REFERENCE_TILE);
    for (unit = unit_first(0, TEAM->owner, -1); unit; unit = unit_next(0)) {
        if (!MEMBER(unit)) continue;
        /* v1.07: the 0 is new. The place to gather is not used any more; a
         * kamikaze team attacks like the others. */
        if (0 && TEAM->action == TEAM_ACTION_KAMIKAZE &&
            TEAM->staging_tile) {
            if (unit->target_move != staging) {
                unit_set_action(unit, ACTION_MOVE);
                unit_set_goal(unit, staging);
            }
        } else if (TEAM->target) {
            range = unit_types[unit->type].range << 8;
            if (unit->action != ACTION_ATTACK ||
                unit->target_attack != TEAM->target ||
                (!unit->target_move &&
                 (int)position_distance(unit->position, goal) < range)) {
                if (unit->action != ACTION_ATTACK)
                    unit_set_action(unit, ACTION_ATTACK);
                /* angle = heading from the target to the unit, less 64,
                 * plus a random number from 0 to 127.
                 * EXACT: the first part waits on the stack while the
                 * random number is made. */
                /* clang-format off */
                _AX = (int)position_heading(goal, unit->position) - 64;
                asm push ax
                random_range(0, 127);
                asm pop dx
                _DX += _AX;
                /* clang-format on */
                angle = _DX;
                if (angle < 0) angle += 256;
                tile = position_tile(move_heading(goal, angle, range));
                if (!Cell_Object(tile))
                    unit_set_goal(unit, reference_make(tile, REFERENCE_TILE));
                else
                    unit_set_goal(unit, reference_make(position_tile(goal),
                                                       REFERENCE_TILE));
                unit_set_target(unit, TEAM->target);
            }
        } else /* not reached: the target was tested above */
            unit_set_action(unit, ACTION_GUARD);
    }
    return 0;
}

/* [1461:09B9] Callback 8: give the team the action on top of the stack,
 * TEAM_ACTION_..., and start the script at the entry of that action. If
 * the team has the action already, the script goes on.
 *
 *   returns  0 */
unsigned far team_action(Script far *state)
{
    register int action = ARGUMENT(0);
    if (TEAM->action != action) {
        TEAM->action = action;
        script_state_initialize(&TEAM->script, &team_script);
        script_state_select_entry(&TEAM->script, action);
    }
    return 0;
}

/* [1461:0A15] Callback 9: go back to the action the team was created
 * with, in the same way.
 *
 *   returns  0 */
unsigned far team_restore(Script far *state)
{
    if (TEAM->initial_action != TEAM->action) {
        TEAM->action = TEAM->initial_action;
        script_state_initialize(&TEAM->script, &team_script);
        script_state_select_entry(&TEAM->script, TEAM->initial_action);
    }
    return 0;
}
