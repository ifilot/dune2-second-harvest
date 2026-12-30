/* The behaviour of units: the pass that keeps every unit going, the
 * change of a unit's action, and the routines that the unit script
 * calls. The script (UNIT.EMC) decides what a unit does next; it is run
 * by script.c and reaches the game only through the callbacks here and
 * in scriptfn.c.
 *
 * Resident segment 1508 (directory row 32), 0003..2B64. One original
 * source file; the names are assigned, not historical. The bytes
 * 1508:0000..0002 are the end of the last routine of row 31.
 *
 * Main data
 *   unit_callbacks     the callbacks of the unit script by number
 *   script_unit        U: the unit in hand, set for each unit by
 *                      unit_update_all; every callback works on it
 *   script_definition  TYPE: its row of unit_types
 *   script_object      OBJECT: the same unit as an Object, for the
 *                      routines shared with structures (scriptfn.c,
 *                      link.c)
 *   tick_unit_...      when each kind of work is due again
 *   path_scratch       the route that find_path works out
 *
 * How the routines relate
 *   unit_update_all is called by the game loop. For each unit it
 *   calls the movement and turning routines of unit.c, and
 *   script_step (script.c), which calls the vm_ routines below.
 *   unit_set_action starts the script of a unit again at the entry of
 *   its type, with the action in script variable VAR_ORDER.
 *   path_price is handed to find_path (path.c) by vm_path.
 *
 * A callback takes its arguments from the stack of the script, which
 * grows downward: ARGUMENT is the first one. What it returns becomes
 * the result word of the script. The word in front of a Script is the
 * member delay of the unit that holds it: a callback that writes it
 * makes the script wait, one count for each script round.
 *
 * Build: bcc -ml. */
#include <string.h>
#include <stdio.h>
#include "dune2.h"

/* The size of the buffer that find_path writes a route to. */
#define PATH_SIZE 40

/* [DS:8EF8] The route found by find_path for vm_path. The only
 * uninitialized variable of this file.
 * EXACT: defined in front of the declaration headers (dune2.h has the
 * reason). */
char path_scratch[PATH_SIZE];

#include "g_data.h"
#include "g_flow.h"
#include "g_units.h"
#include "g_struct.h"
#include "g_houses.h"
#include "g_script.h"
#include "g_tiles.h"
#include "g_view.h"
#include "g_widget.h"
#include "g_menus.h"
#include "g_sounds.h"
#include "e_data.h"
#include "e_time.h"

/* The initialized data of this file is DS:5852..597D: the variables
 * down to tick_unit_deviation, and deploy_offsets further below. */

/* [DS:5852] The callbacks of the unit script by number. The program
 * loader takes the table (gameinit.c). */
/* clang-format off */
ScriptCallback unit_callbacks[64] = {
    vm_query,                           /*  0 */
    vm_reorder,
    vm_message,
    vm_distance,
    vm_stamp,
    vm_destination,                     /*  5 */
    vm_direction,
    vm_face,
    vm_fire,
    vm_deploy,
    vm_default_order,                   /* 10 */
    vm_blink,
    vm_path,
    vm_other_owner,
    vm_explode,
    vm_retire,                          /* 15 */
    script_delay,
    vm_usable,
    vm_barrage,
    vm_wreck_image,
    vm_unload,                          /* 20 */
    unit_unused,
    vm_glide,
    vm_random_range,
    vm_building,
    vm_approach,                        /* 25 */
    vm_stop,
    vm_speed,
    vm_choose,
    vm_priority,
    vm_reserve,                         /* 30 */
    vm_loaded,
    vm_linked_load,
    vm_spawn,
    vm_pickup,
    vm_request_carrier,                 /* 35 */
    vm_release_carrier,
    vm_available,
    vm_sound,
    vm_destroyed,
    vm_reveal,                          /* 40 */
    vm_find_spice,
    vm_harvest,
    unit_unused,
    vm_link_type,
    vm_target_kind,                     /* 45 */
    vm_target_index,
    vm_drop_check,
    vm_nearby,
    vm_idle,
    vm_count_type,                      /* 50 */
    vm_route_building,
    unit_unused,
    unit_unused,
    vm_prey,
    vm_reciprocal,                      /* 55 */
    vm_target_heading,
    unit_unused,
    vm_aim,
    vm_target_not_unit,
    vm_random_delay,                    /* 60 */
    vm_track,
    vm_edge_distance,
    unit_unused
};
/* clang-format on */

Unit far *script_unit = 0;           /* [DS:5952] the unit in hand */
UnitType far *script_definition = 0; /* [DS:5956] its type */

/* The values of clock_game_ticks at which the next round of each kind
 * of work is due. */
long tick_unit_move = 0;      /* [DS:595A] movement and fire delay */
long tick_unit_rotate = 0;    /* [DS:595E] turning */
long tick_unit_blink = 0;     /* [DS:5962] blinking */
long tick_unit_target = 0;    /* [DS:5966] turrets follow the target */
long tick_unit_script = 0;    /* [DS:596A] scripts */
long tick_unit_frame = 0;     /* [DS:596E] animation */
long tick_unit_deviation = 0; /* [DS:5972] foreign control wears off */

/* The unit in hand, its type, and the first argument of a callback. */
#define U script_unit
#define TYPE script_definition
#define OBJECT script_object
#define PLAYER player_house
#define ARGUMENT script->stack[script->stack_index]

/* [1508:0003] Give a unit an action.
 *
 *   order  ACTION_..., -1 does nothing
 *
 * ACTION_DIE and ACTION_DESTRUCT are final. The member start of the
 * action says when it begins: 0 when the step under way is done (until
 * then it waits in Unit.queued), 1 at once. A new action drops the step
 * and starts the script again at the entry of the unit's type.
 *
 * With start 2 the script would make a detour through the entry and then
 * go on; no row of action_types has a 2. */
void far unit_set_action(Unit far *unit, int order)
{
    if (!unit) return;
    if (unit->action == ACTION_DESTRUCT || unit->action == ACTION_DIE ||
        order == -1)
        return;
    switch (action_types[order].start) {
    case 0: /* after the step under way */
        if (unit->destination) {
            unit->queued = order;
            return;
        }
        /* fall through */
    case 1: /* at once */
        unit->action = order;
        unit->queued = -1;
        unit->destination = 0;
        unit->delay = 0;
        script_state_initialize(&unit->script, &unit_script);
        unit->script.variables[VAR_ORDER] = order;
        script_state_select_entry(&unit->script, unit->type);
        return;
    case 2: /* as a detour of the script */
        unit->script.variables[VAR_ORDER] = order;
        script_interrupt(&unit->script, unit->type);
        return;
    default: break; /* EXACT */
    }
}

/* [1508:0100] One pass over all units on the map. Seven timers say
 * which kinds of work are due in this pass; most passes do only a few.
 * Does nothing in the editor.
 *
 * The rounds, in ticks of the game clock: movement 3, turning 4 (2 to 8
 * by the game speed), blinking 3, aiming of turrets 20, scripts 5,
 * animation 5, end of foreign control 60.
 *
 * DEFECT: when a unit is freed in the pass (a shot that hits, a unit that
 * is lost), the list of units closes up, and unit_next passes over the
 * unit behind it. That one loses what was due in this pass. */
void far unit_update_all(void)
{
    PoolSearch find;
    int move = 0;
    int rotate = 0;
    int blink = 0;
    int target = 0;
    int script = 0;
    int frame = 0;
    int deviation = 0;

    if (editor_mode) return;

    /* Which kinds of work are due now? */
    if (tick_unit_move <= clock_game_ticks) {
        tick_unit_move = clock_game_ticks + 3;
        move = 1;
    }
    if (tick_unit_rotate <= clock_game_ticks) {
        tick_unit_rotate = clock_game_ticks + speed_scale(4, 2, 8, 0);
        rotate = 1;
    }
    if (tick_unit_blink <= clock_game_ticks) {
        blink = 1;
        tick_unit_blink = clock_game_ticks + 3;
    }
    if (tick_unit_target <= clock_game_ticks) {
        target = 1;
        tick_unit_target = clock_game_ticks + 20;
    }
    if (tick_unit_script <= clock_game_ticks) {
        script = 1;
        tick_unit_script = clock_game_ticks + 5;
    }
    if (tick_unit_frame <= clock_game_ticks) {
        frame = 1;
        tick_unit_frame = clock_game_ticks + 5;
    }
    if (tick_unit_deviation <= clock_game_ticks) {
        deviation = 1;
        tick_unit_deviation = clock_game_ticks + 60;
    }

    for (U = unit_first(&find, -1, -1); U; U = unit_next(&find)) {
        if (U->flags & OBJECT_OFF_MAP) continue;
        if (editor_mode) continue;

        OBJECT = (Object far *)U;
        TYPE = &unit_types[U->type];
        house_current = house_get(U->owner);

        /* The turret turns after the target. */
        if (target && U->target_attack && (TYPE->flags & TYPE_TURRET))
            request_heading(U,
                            position_heading(U->position,
                                             reference_position(
                                                 U->target_attack)),
                            0, 1);

        /* Movement, and the wait until the next shot. */
        if (move) {
            unit_move_tick(U);
            if (U->fire_delay) {
                /* A rocket in flight (in the air and not a normal unit)
                 * steers: after a target that flies, else to its
                 * destination. Its fire delay counts the time of flight.
                 * A sonic blast comes here too, but its turn rate is 0:
                 * it flies straight on. */
                if (TYPE->movement == MOVEMENT_AIR &&
                    !(TYPE->traits & TRAIT_NORMAL_UNIT)) {
                    if (reference_kind(U->target_attack) == REFERENCE_UNIT &&
                        unit_types[reference_unit(U->target_attack)->type]
                                .movement == MOVEMENT_AIR)
                        request_heading(
                            U,
                            position_heading(U->position,
                                             reference_position(
                                                 U->target_attack)),
                            0, 0);
                    else
                        request_heading(
                            U, position_heading(U->position, U->destination),
                            0, 0);
                }
                U->fire_delay--;
            }
        }

        /* Body and turret turn to the facing asked for. */
        if (rotate) {
            unit_turn(U, 0);
            if (TYPE->flags & TYPE_TURRET) unit_turn(U, 1);
        }

        /* A unit that blinks changes its colours in every round. */
        if (blink && U->blink) {
            U->blink--;
            if (U->blink & 1)
                U->flags |= UNIT_FLAG_BLINK;
            else
                U->flags &= ~UNIT_FLAG_BLINK;
            Unit_Mark(MARK_REDRAW, U);
        }

        /* Foreign control wears off. */
        if (deviation) unit_recover(U, 1);

        /* A ground unit whose tile shows nothing takes it again. */
        if (TYPE->movement != MOVEMENT_AIR &&
            !Cell_Object(position_tile(U->position)))
            Unit_Mark(MARK_ENTER, U);

        /* The next image of what moves on its own. */
        if (frame) {
            if (U->frame_delay == 0) {
                /* Men who walk, and smoke, which ends after a while.
                 * A frame below 0 is a wreck image and stays. */
                if (TYPE->movement == MOVEMENT_FOOT && U->speed ||
                    U->flags & UNIT_FLAG_SMOKING) {
                    if (U->frame >= 0) {
                        U->frame &= 0x3f;
                        U->frame++;
                        Unit_Mark(MARK_REDRAW, U);
                        U->frame_delay = TYPE->frame_time / 5;
                        if (U->flags & UNIT_FLAG_SMOKING) {
                            U->frame_delay = 3;
                            if (U->frame > 32) {
                                U->flags &= ~UNIT_FLAG_SMOKING;
                                U->frame = 0;
                            }
                        }
                    }
                }
                /* The wings of the 'thopter. */
                if (U->type == UNIT_THOPTER && (U->flags & OBJECT_ALLOCATED) &&
                    U->frame >= 0) {
                    unsigned period;
                    U->frame &= 0x3f;
                    U->frame++;
                    Unit_Mark(MARK_REDRAW, U);
                    /* EXACT: the division is done at run time. The
                     * delay is 1. */
                    period = 8;
                    U->frame_delay = period / 5;
                }
                /* The harvester at work.
                 * ORIGINAL: one that smokes was moved on by the first
                 * step above as well, and skips every other frame.
                 * v1.07: that is reached now; in v1.0 a harvester never
                 * smokes (unit_damage, unit.c). */
                if (U->type == UNIT_HARVESTER) {
                    if (U->action == ACTION_HARVEST ||
                        U->flags & UNIT_FLAG_SMOKING) {
                        U->frame &= 0x3f;
                        U->frame++;
                        Unit_Mark(MARK_REDRAW, U);
                        U->frame_delay = 4;
                    } else if (U->frame) {
                        Unit_Mark(MARK_REDRAW, U);
                        U->frame = 0;
                    }
                }
            } else {
                U->frame_delay--;
            }
        }

        /* The script decides what the unit does next. */
        if (script) {
            if (U->delay == 0) {
                if (script_ready(&U->script)) {
                    /* Scripts run at full rate for some types and for
                     * all units in or near the map window; the others
                     * do little.
                     * DEFECT: the loop runs one instruction more than
                     * the number set here. */
                    if ((TYPE->flags & TYPE_FULL_SCRIPT_RATE) ||
                        position_view_pixel(U->position, 0, 0))
                        script_steps_left = script_speed * 5;
                    else
                        script_steps_left = 1;
                    U->script.variables[VAR_PLAYER] = PLAYER;
                    while (script_steps_left-- >= 0 && U->delay == 0) {
                        unused_3348 = 0;
                        script_run_count++;
                        /* 15: the length of the stack. */
                        if (SCRIPT_STACK - U->script.stack_index >
                            script_stack_peak)
                            script_stack_peak = SCRIPT_STACK -
                                                U->script.stack_index;
                        if (!script_step(&U->script)) break;
                    }
                }
            } else {
                U->delay--;
            }
        }

        /* The step is done: start the action that waits. */
        if (U->queued != -1 && U->destination == 0) {
            unit_set_action(U, U->queued);
            U->queued = -1;
        }
    }
}

/* [1508:07DD] Callbacks 21, 43, 52, 53, 57 and 63: nothing; returns 0. */
unsigned far unit_unused(Script far *script)
{
    return 0;
}

/* [1508:07E6] Callback 29: how much the unit wants to attack the unit
 * or structure given as a reference; 0 for anything else. */
unsigned far vm_priority(Script far *script)
{
    register unsigned target = ARGUMENT;
    if (reference_unit(target))
        return unit_priority(U, reference_unit(target));
    if (reference_structure(target))
        return structure_priority(U, reference_structure(target));
    return 0;
}

/* [1508:084D] Callback 28: a reference to the best target under the
 * policy given (choose_target in unit.c), or 0. */
unsigned far vm_choose(Script far *script)
{
    return choose_target(U, ARGUMENT);
}

/* [1508:0877] Callback 20: a carrier sets down what it carries.
 *
 *   returns  1 when something was set down, else 0
 *
 * With a structure as movement target:
 *   a starport that is STRUCTURE_STATE_BUSY gets the whole chain of
 *   units and becomes ready;
 *   another structure takes the first unit in, if it is idle (one with
 *   TYPE_SHOWS_PARTNER may be busy as well) and holds no unit;
 *   if it cannot, the carrier forgets it. v1.07: a starport too.
 * With a unit as target nothing happens. In all other cases the first
 * unit of the chain is put on the tile below, if that is free and
 * inside the part of the map in use, and points the way the carrier
 * does; the others stay aboard. */
unsigned far vm_unload(Script far *script)
{
    Structure far *building;
    StructureType far *info;
    int tile;
    Unit far *unit;
    if (U->link != -1) {
        switch (reference_kind(U->target_move)) {
        case REFERENCE_STRUCTURE:
            building = reference_structure(U->target_move);
            info = &structure_types[building->type];
            /* A frigate leaves its whole load at the starport. */
            if (building->type == STRUCTURE_STARPORT) {
                if (building->state == STRUCTURE_STATE_BUSY) {
                    building->link = U->link;
                    U->link = -1;
                    U->flags &= ~UNIT_FLAG_LOADED;
                    U->load = 0;
                    Unit_Mark(MARK_REDRAW, U);
                    audio_effect_play(EFFECT_DROP, U->position);
                    structure_set_state(building, STRUCTURE_STATE_READY);
                    object_unpair(OBJECT);
                    U->target_move = 0;
                    return 1;
                } else { /* EXACT: the else after a return */
                    /* v1.07: new; v1.0 kept the starport as target. */
                    object_unpair(OBJECT);
                    U->target_move = 0;
                }
            } else if ((building->state == STRUCTURE_STATE_IDLE ||
                        ((info->flags & TYPE_SHOWS_PARTNER) &&
                         building->state == STRUCTURE_STATE_BUSY)) &&
                       building->link == -1) {
                /* Another building takes the unit in. */
                audio_effect_play(EFFECT_DROP, U->position);
                unit_enter(unit_get(U->link), building);
                object_unpair(OBJECT);
                U->target_move = 0;
                U->link = -1;
                U->flags &= ~UNIT_FLAG_LOADED;
                U->load = 0;
                Unit_Mark(MARK_REDRAW, U);
                return 1;
            } else {
                /* It cannot; go elsewhere. */
                object_unpair(OBJECT);
                U->target_move = 0;
            }
            break;
        case REFERENCE_UNIT: break;
        case REFERENCE_TILE:
        default:
            /* Set the unit down on the ground here. */
            unit = unit_get(U->link);
            tile = position_tile(position_center(U->position));
            if (In_Radar(tile) &&
                place_unit(unit, position_center(U->position))) {
                if (unit->owner == PLAYER)
                    audio_effect_play(EFFECT_DROP, U->position);
                /* At once, body and turret. */
                request_heading(unit, U->facing[0].current, 1, 0);
                request_heading(unit, U->facing[0].current, 1, 1);
                unit_speed(unit, 0);
                U->link = unit->link;
                unit->link = -1;
                if (U->link == -1) {
                    U->flags &= ~UNIT_FLAG_LOADED;
                    U->target_move = 0;
                    object_unpair(OBJECT);
                    U->target_move = 0; /* EXACT: twice */
                }
                return 1;
            }
            break;
        }
    }
    return 0;
}

/* [1508:0B9D] Callback 34: an empty carrier takes its movement target
 * aboard.
 *
 *   returns  1 when it took a unit out of a structure, else 0, also
 *            when it lifted a unit off the map
 *
 * A structure in STRUCTURE_STATE_READY gives the first unit of its
 * chain. The carrier is then sent to the last place in the trail of
 * that unit, near where it last came to rest on the map; if there is
 * none, a harvester of a computer house is taken to spice within 20
 * tiles.
 *
 * A unit on the map is lifted only while it has OBJECT_ALLOCATED (a
 * dying unit of the player has lost it, a dying computer unit has not)
 * and when the house has an idle structure with no
 * partner to take it to: a refinery for a harvester, a repair bay for
 * any other type. That structure becomes the target.
 *
 * v1.07: of the repair bays the nearest; v1.0 took the first in the list,
 * and for a refinery that is still so.
 *
 * DEFECT: when no spice is found the search gives 0, and the carrier
 * is sent to tile 0. */
unsigned far vm_pickup(Script far *script)
{
    Structure far *building = 0;
    Structure far *nearest = 0;
    int distance;
    register int closest;
    Unit far *unit;
    int tile;
    if (U->link == -1) {
        switch (reference_kind(U->target_move)) {
        case REFERENCE_STRUCTURE:
            building = reference_structure(U->target_move);
            if (building->state == STRUCTURE_STATE_READY) {
                /* Take the unit that waits in the building. */
                U->flags |= UNIT_FLAG_LOADED;
                object_unpair(OBJECT);
                U->target_move = 0;
                unit = unit_get(building->link);
                U->link = unit->index;
                building->link = unit->link;
                unit->link = -1;
                if (building->link == -1)
                    structure_set_state(building, STRUCTURE_STATE_IDLE);
                /* Back to where it was, or a harvester to spice. */
                if (unit->trail[0]) {
                    U->target_move = reference_make(
                        position_tile(unit->trail[0]), REFERENCE_TILE);
                } else if (unit->type == UNIT_HARVESTER &&
                           unit_house(unit) != PLAYER) {
                    tile = Search_For_Spice(position_tile(U->position), 20,
                                            unit_house(U));
                    U->target_move = reference_make(tile, REFERENCE_TILE);
                }
                Unit_Mark(MARK_REDRAW, U);
                return 1;
            } else {
                object_unpair(OBJECT);
                U->target_move = 0;
            }
            break;
        case REFERENCE_UNIT:
            unit = reference_unit(U->target_move);
            if (!(unit->flags & OBJECT_ALLOCATED)) break;
            /* A unit on the map: which building can it be taken to?
             * v1.07: the search for the nearest one is new. closest is 0
             * until one is found. */
            nearest = 0;
            closest = 0;
            for (building = structure_first(0, unit_house(U), -1); building;
                 building = structure_next(0)) {
                distance = position_tile_distance(building->position,
                                                  U->position);
                if (unit->type == UNIT_HARVESTER) {
                    if (building->type == STRUCTURE_REFINERY &&
                        building->state == STRUCTURE_STATE_IDLE &&
                        !building->script.variables[VAR_LINK]) {
                        if (!closest || distance < closest) {
                            closest = distance;
                            nearest = building;
                        }
                        /* DEFECT: the break of v1.0 is still here, so a
                         * harvester goes to the first idle refinery. */
                        break;
                    }
                } else if (building->type == STRUCTURE_REPAIR &&
                           building->state == STRUCTURE_STATE_IDLE &&
                           !building->script.variables[VAR_LINK]) {
                    if (!closest || distance < closest) {
                        closest = distance;
                        nearest = building;
                    }
                }
            }
            if (nearest) {
                /* Lift the unit off the map and fly there. */
                if (unit == selected_unit) unit_select(0);
                U->link = unit->index;
                U->flags |= UNIT_FLAG_LOADED;
                Unit_Mark(MARK_CLEAR, unit);
                /* v1.07: v1.0 only set OBJECT_OFF_MAP, so that others went
                 * on aiming at the unit. */
                unit_store(unit);
                object_pair(reference_make(U->index, REFERENCE_UNIT),
                            reference_make(nearest->index,
                                           REFERENCE_STRUCTURE));
                U->target_move = object_partner(OBJECT);
                Unit_Mark(MARK_REDRAW, U);
                /* No spice left within 2 tiles: do not bring the
                 * harvester back here later. */
                if (unit->type == UNIT_HARVESTER &&
                    !Search_For_Spice(position_tile(unit->position), 2,
                                      unit_house(unit)))
                    unit->trail[0] = unit->trail[1] = 0;
            }
            break;
        default: break; /* EXACT */
        }
    }
    return 0;
}

/* [1508:0F0B] Callback 26: stop. */
unsigned far vm_stop(Script far *script)
{
    unit_speed(U, 0);
    Unit_Mark(MARK_REDRAW, U);
    return 0;
}

/* [1508:0F3B] Callback 27: ask for a speed, limited to 0..255. A unit
 * with UNIT_FLAG_NOT_BUILT gets three quarters of it. For an aircraft it
 * is scaled against the game speed, lower at a fast setting, before
 * unit_speed scales it the other way. The two cancel out, except at a slow
 * setting for a high speed, which cannot be raised above 255.
 *
 *   returns  the member speed that unit_speed worked out */
unsigned far vm_speed(Script far *script)
{
    register int speed = ARGUMENT;
    speed = MAXIMUM(speed, 0);
    speed = MINIMUM(speed, 255);
    if (U->flags & UNIT_FLAG_NOT_BUILT) speed = Fixed_To_Cardinal(speed, 192);
    if (TYPE->movement == MOVEMENT_AIR) speed = speed_scale(speed, 0, 255, 0);
    unit_speed(U, speed);
    return U->speed;
}

/* [1508:0FC7] Callback 19: show a picture of a vehicle that blows up.
 * The argument n is stored as frame -n, and the map painter draws a unit
 * with a negative frame with image wreck_image + n - 1 of its type.
 * UNIT.EMC calls it with 1, 2 and 3 after the explosion, nowhere else.
 *
 * v1.07: a type with wreck_image 0 keeps its usual image (mapview.c). */
unsigned far vm_wreck_image(Script far *script)
{
    U->frame = -ARGUMENT;
    Unit_Mark(MARK_REDRAW, U);
    return 0;
}

/* [1508:1001] Callback 22: fly to the movement target and come to rest
 * above it. While under way the script waits and then makes this call
 * again, so for the script it is one long call.
 *
 *   returns  1 above the target, 0 when there is none
 *
 * From 128 position units on, the unit turns to the target and flies at
 * a speed that falls with the distance and with the angle still to
 * turn, scaled against the game speed as in vm_speed. Nearer than that it
 * stops and is moved by up to 16 units on each axis for each call.
 *
 * ORIGINAL: both distances are tested with the value from before the
 * move of this call.
 * DEFECT: the angle is a plain difference of the two facings, not the
 * shorter way round: 255 and 0 count as 255 apart. */
unsigned far vm_glide(Script far *script)
{
    int x, y;
    unsigned long start, goal;
    unsigned target = U->target_move;
    int delay = 0, heading, error, distance, speed;
    register int dx, dy;
    if (target) {
        start = U->position;
        goal = reference_position(target);
        distance = position_distance(start, goal);
        if (distance < 128) {
            unit_speed(U, 0);
            x = position_x(start);
            y = position_y(start);
            dx = position_x(goal) - x;
            dy = position_y(goal) - y;
            dx = MINIMUM(16, dx); /* EXACT: this order of operands */
            dx = MAXIMUM(-16, dx);
            dy = MINIMUM(16, dy);
            dy = MAXIMUM(-16, dy);
            U->position = position_make(x + dx, y + dy);
            Unit_Mark(MARK_REDRAW, U);
            if (distance < 32) return 1;
            delay = 2;
        } else {
            heading = position_heading(start, goal);
            request_heading(U, heading, 0, 0);
            error = heading - U->facing[0].current;
            error = MAGNITUDE(error);
            speed = distance >> 3; /* EXACT: two statements */
            speed = MINIMUM(speed, 255);
            speed = speed_scale(speed, 25, 255, 0);
            unit_speed(U, Fixed_To_Cardinal(speed, 255 - error));
            delay = distance >> 10;
            delay = MAXIMUM(delay, 1);
            Unit_Mark(MARK_REDRAW, U);
        }
    }
    if (delay) {
        /* Set the member delay of the unit, and go back to the call. */
        ((unsigned far *)script)[-1] = delay;
        script->instruction--;
    }
    return 0;
}

/* [1508:1237] Callback 15: the unit is lost. It is removed, and unless
 * it is an aircraft it counts in the losses and in the score, with a
 * hundredth of its cost and at least 1 point: against the player for a
 * unit on his side, else for him. A saboteur leaves an explosion.
 *
 * v1.07: "on his side" is a unit he owns. v1.0 asked allied(unit_house()),
 * so his own unit under foreign control counted for him, and one of an ally
 * against him.
 *
 * The record of the unit is free from the first line on; what is read
 * from it afterwards is still there. */
unsigned far vm_retire(Script far *script)
{
    register int points;
    unit_remove(U);
    if (TYPE->movement != MOVEMENT_AIR) {
        /* EXACT: the row is looked up again, TYPE is the same. */
        points = unit_types[U->type].cost / 100;
        points = MAXIMUM(points, 1);
        if (U->owner == PLAYER) {
            scenario.allied_units_lost++;
            scenario.score -= points;
        } else {
            scenario.enemy_units_lost++;
            scenario.score += points;
        }
    }
    visibility_clear(U, PLAYER);
    if (U->type == UNIT_SABOTEUR)
        explosion_start(EXPLOSION_LARGE, U->position, 300, 0);
    return 0;
}

/* [1508:12FB] Callback 14: an explosion of the kind given at the unit,
 * with the full hit points of its type as damage and the unit itself as
 * its source. */
unsigned far vm_explode(Script far *script)
{
    explosion_start(ARGUMENT, U->position, TYPE->hitpoints,
                    reference_make(U->index, REFERENCE_UNIT));
    return 0;
}

/* [1508:1346] Callback 18: one explosion at the unit and seven stronger
 * ones around it. The argument is the radius in 1/16 tile. */
unsigned far vm_barrage(Script far *script)
{
    register int i;
    explosion_start(EXPLOSION_BARRAGE, U->position, random_range(25, 50), 0);
    for (i = 0; i < 7; i++)
        explosion_start(EXPLOSION_BARRAGE,
                        random_move(U->position, ARGUMENT, 0),
                        random_range(75, 150), 0);
    return 0;
}

/* [1508:13D1] Callback 8: fire at the attack target, if the weapon is
 * ready, points at it (within 8 of 256, for an aircraft within 64) and
 * reaches it. A sandworm needs no aim and swallows the unit instead; its
 * range is 0 (unitdata.c), so it has to be exactly where the target is.
 *
 *   returns  1 when it fired, else 0
 *
 * The kind of the shot is the projectile of the type. Infantry with
 * rockets (UNIT_TROOPERS, UNIT_TROOPER) fires a UNIT_MINIROCKET at more
 * than two tiles. Any UNIT_MINIROCKET does a quarter less damage than the
 * type of the unit says. A TRAIT_FIRES_TWICE type above half strength
 * fires in pairs. Each shot takes 20 from the counter of foreign control
 * (unit_recover).
 *
 * A target that is the unit's own tile is only handed to
 * unit_set_target again; nothing is fired at it.
 *
 * v1.07:
 * - The distance is that of reference_edge_distance, the one by which the
 *   script decides to stop. v1.0 took the one to the centre of a structure
 *   less a tile and a half.
 * - A target that flies is fired at without aim.
 * - v1.0 gave a unit of a computer house an eighth more damage and an
 *   eighth less time to the next shot.
 * - A sandworm waits 12 script rounds after an attack, not 120.
 *
 * DEFECT: the error of aim is a plain difference of two facings, not
 * the shorter way round: 255 and 0 count as 255 apart. */
unsigned far vm_fire(Script far *script)
{
    register unsigned target;
    Unit far *shot = 0;
    unsigned delay;
    int kind;
    UnitType far *victim;
    int facing, heading, error, distance;
    unsigned long goal;
    int twice, worm;
    unsigned here;
    int damage, sound;
    unsigned far *timer;

    /* Is there a target, other than the tile the unit is on? */
    target = U->target_attack;
    if (!target) return 0;
    if (!reference_valid(target)) return 0;
    worm = U->type == UNIT_SANDWORM;
    if (!worm) {
        here = reference_make(position_tile(U->position), REFERENCE_TILE);
        if (target == here) U->target_attack = 0;
    }
    if (U->target_attack != target) {
        unit_set_target(U, target);
        return 0;
    }
    /* Where the weapon points; one that still turns cannot fire, unless
     * it is that of an aircraft. */
    if (!worm) {
        if (TYPE->flags & TYPE_TURRET) {
            facing = U->facing[1].current;
            if (U->facing[1].speed) return 0;
        } else {
            facing = U->facing[0].current;
            if (TYPE->movement != MOVEMENT_AIR && U->facing[0].speed) return 0;
        }
    } else
        facing = U->facing[0].current;
    /* Something stands on the target tile now: from the next call on
     * it is the target. This shot still goes to the tile. */
    if (reference_kind(target) == REFERENCE_TILE &&
        Cell_Object(reference_tile(target)))
        unit_set_target(U, target);
    /* Is it ready, near enough, and aimed? */
    if (!U->fire_delay) {
        goal = reference_position(target);
        distance = reference_edge_distance(OBJECT, target);
        if ((TYPE->range << 8) >= distance) {
            heading = position_heading(U->position, goal);
            error = facing - heading; /* EXACT: two statements */
            error = MAGNITUDE(error);
            if (TYPE->movement == MOVEMENT_AIR) error >>= 3;
            if (worm) error = 0;
            /* v1.07: new; a target in the air needs no aim. */
            if (reference_kind(target) == REFERENCE_UNIT) {
                victim = &unit_types[reference_unit(target)->type];
                if (victim->movement == MOVEMENT_AIR) error = 0;
            }
            if (error < 8) {
                /* What is fired. */
                damage = TYPE->damage;
                sound = TYPE->fire_sound;
                kind = TYPE->projectile;
                twice = 0;
                if ((TYPE->traits & TRAIT_FIRES_TWICE) &&
                    U->hitpoints > (TYPE->hitpoints >> 1))
                    twice = 1;
                if ((U->type == UNIT_TROOPERS || U->type == UNIT_TROOPER) &&
                    distance > 512)
                    kind = UNIT_MINIROCKET;
                switch (kind) {
                case UNIT_SANDWORM:
                    /* The worm comes up and the unit is gone. */
                    Unit_Mark(MARK_CLEAR, U);
                    shot = reference_unit(target);
                    if (shot) {
                        shot->script.variables[VAR_STATE] = -1;
                        unit_deactivate(shot);
                        visibility_clear(shot, PLAYER);
                        unit_remove(shot);
                    }
                    explosion_start(TYPE->explosion, U->position, 0, 0);
                    audio_effect_play(EFFECT_WORM_SWALLOW, U->position);
                    Unit_Mark(MARK_ENTER, U);
                    /* Each attack takes one from the load; the worm
                     * dies when none is left.
                     * EXACT: the member delay of the unit is reached
                     * through a pointer of its own. */
                    U->load--;
                    timer = (unsigned far *)script;
                    timer--;
                    *timer = 12; /* v1.07: v1.0 waits 120 */
                    if (U->load < 1) unit_set_action(U, ACTION_DIE);
                    shot = U;
                    break;
                /* A shot leaves for the target. */
                case UNIT_MINIROCKET:
                    damage -= damage >> 2;
                    /* fall through */
                case UNIT_ROCKET:
                case UNIT_AROCKET:
                case UNIT_GROCKET:
                case UNIT_BULLET:
                case UNIT_SONIC_BLAST:
                    shot = projectile_create(U->position, kind, unit_house(U),
                                             damage, target);
                    if (shot) {
                        shot->origin = reference_make(U->index,
                                                      REFERENCE_UNIT);
                        audio_effect_play(sound, U->position);
                        unit_recover(U, 20);
                    }
                    break;
                default: break; /* EXACT */
                }
                /* The wait until the next one. */
                if (shot) {
                    /* DEFECT: Unit.fire_delay is a byte, and twice the
                     * 180 of the deviator does not fit. */
                    delay = TYPE->fire_delay << 1;
                    /* EXACT: delay is set again, and not used. */
                    U->fire_delay = delay = speed_scale(delay, 1, 255, 0);
                    /* The first shot of a pair is followed soon by the
                     * second. */
                    if (twice) {
                        U->flags ^= UNIT_FLAG_SECOND_SHOT;
                        if (U->flags & UNIT_FLAG_SECOND_SHOT)
                            U->fire_delay = speed_scale(5, 1, 10, 0);
                    } else
                        U->flags &= ~UNIT_FLAG_SECOND_SHOT;
                    U->fire_delay += random_next() & 1;
                    Unit_Mark(MARK_REDRAW, U);
                    return 1;
                }
            }
        }
    }
    return 0;
}

/* [1508:18CC] Callback 7: turn the body to a facing, 0..255.
 *
 *   returns  the facing it has now */
unsigned far vm_face(Script far *script)
{
    request_heading(U, ARGUMENT, 0, 0);
    return U->facing[0].current;
}

/* [1508:1906] Callback 61: bring the weapon (the turret, or the body of
 * a type without one) to bear on the attack target.
 *
 *   returns  1 while it is not there yet or a ground unit is still on
 *            its step, 0 when it points at the target or has none */
unsigned far vm_track(Script far *script)
{
    unsigned target;
    int current;
    register int desired, turret;
    if (TYPE->movement != MOVEMENT_AIR && U->destination) return 1;
    turret = (TYPE->flags & TYPE_TURRET) != 0;
    if (turret) {
        if (U->facing[1].speed) return 1;
        current = U->facing[1].current;
    } else {
        if (U->facing[0].speed) return 1;
        current = U->facing[0].current;
    }
    target = U->target_attack;
    if (!reference_valid(target)) return 0;
    desired = position_heading(U->position, reference_position(target));
    if (desired != current) {
        request_heading(U, desired, 0, turret);
        return 1;
    }
    return 0;
}

/* [1508:19DA] Callback 6: the heading from the unit to a reference; for
 * an invalid one the facing of the body. */
unsigned far vm_direction(Script far *script)
{
    unsigned long position;
    register unsigned target = ARGUMENT;
    if (reference_valid(target)) {
        position = reference_position(target);
        return position_heading(U->position, position);
    }
    return U->facing[0].current;
}

/* [1508:1A39] Callback 5: set the movement target; an invalid reference
 * clears it.
 *
 * A harvester is sent to a structure only while that has no partner,
 * otherwise it keeps the target it has. Any other target it takes as it
 * is, where unit_set_goal would replace a tile by the unit or structure
 * on it. */
unsigned far vm_destination(Script far *script)
{
    Structure far *building;
    register unsigned target = ARGUMENT;
    if (target && reference_valid(target)) {
        if (U->type == UNIT_HARVESTER) {
            building = reference_structure(target);
            if (!building) {
                U->target_move = target;
                U->route[0] = -1;
            } else if (!object_has_partner((Object far *)building))
                unit_set_goal(U, target);
        } else
            unit_set_goal(U, target);
    } else
        U->target_move = 0;
    return 0;
}

/* [1508:1ADF] Callback 58: set the attack target and turn the weapon to
 * it; an invalid reference clears it. A type without a turret also
 * takes it as movement target and turns its body.
 *
 *   returns  the attack target */
unsigned far vm_aim(Script far *script)
{
    register unsigned target = ARGUMENT;
    register int angle;
    if (!target || !reference_valid(target)) {
        U->target_attack = 0;
        return 0;
    }
    angle = position_heading(U->position, reference_position(target));
    if (TYPE->flags & TYPE_TURRET)
        U->target_attack = target;
    else {
        U->target_attack = U->target_move = target;
        request_heading(U, angle, 0, 0);
    }
    request_heading(U, angle, 0, 1);
    return U->target_attack;
}

/* [1508:1B9A] Callback 1: change the action of the unit. A unit of the
 * player for which another action waits does not go back to
 * ACTION_HARVEST by itself. */
unsigned far vm_reorder(Script far *script)
{
    register int order = ARGUMENT;
    if (U->owner == PLAYER && order == ACTION_HARVEST && U->queued != -1)
        return 0;
    unit_set_action(U, order);
    return 0;
}

/* [1508:1BE9] Callback 10: start the action that a unit of this type
 * has by default. The computer_action of the type is not used, for a
 * computer house either. */
unsigned far vm_default_order(Script far *script)
{
    unit_set_action(U, TYPE->actions[ACTION_SLOT_DEFAULT]);
    return 0;
}

/* [1508:1C09] Callback 25: head straight for a reference, without a
 * route: turn to the destination, which is set to the reference when
 * there is none, and for a TRAIT_NORMAL_UNIT type in any case. */
unsigned far vm_approach(Script far *script)
{
    register unsigned target = ARGUMENT;
    if (reference_valid(target)) {
        if (!U->destination || TYPE->traits & TRAIT_NORMAL_UNIT)
            U->destination = reference_position(target);
        request_heading(U, position_heading(U->position, U->destination), 0,
                        0);
    } else { /* EXACT: an empty else */
    }
    return 0;
}

/* [1508:1C98] Callback 0: one of twenty values of the unit. The
 * argument is the number of the value: the cases below, 0..19.
 *
 * DEFECT: the angles of 10 and 17 are plain differences, not the
 * shorter way round: from 255 to 0 is 255. */
unsigned far vm_query(Script far *script)
{
    register int value = 0;
    switch (ARGUMENT) {
    case 19:
        /* 1 when the house of the player has seen the unit */
        value = (U->seen & (1 << PLAYER)) != 0;
        break;
    case 18:
        /* 1 for a type with a turret */
        value = (TYPE->flags & TYPE_TURRET) != 0;
        break;
    case 0:
        /* its strength, 256 at full hit points */
        value = Cardinal_To_Fixed(TYPE->hitpoints, U->hitpoints);
        break;
    case 1:
        /* its movement target, 0 when that is gone */
        if (reference_valid(U->target_move))
            value = U->target_move;
        else
            value = 0; /* EXACT: it is 0 already */
        break;
    case 2:
        /* the weapon range in position units */
        value = TYPE->range << 8;
        break;
    case 14:
        /* the house it fights for */
        value = unit_house(U);
        break;
    case 3:
        /* its number in the pool */
        value = U->index;
        break;
    case 16:
        /* where the turret points, or the body without one */
        if (TYPE->flags & TYPE_TURRET) {
            value = U->facing[1].current;
            break;
        }
        /* fall through */
    case 4:
        /* where the body points */
        value = U->facing[0].current;
        break;
    case 5:
        /* its attack target, not checked */
        value = U->target_attack;
        break;
    case 6:
        /* its origin; a harvester looks for a refinery each time */
        if (!U->origin || U->type == UNIT_HARVESTER) unit_home(U);
        value = U->origin;
        break;
    case 7:
        /* its type */
        value = U->type;
        break;
    case 8:
        /* a reference to itself */
        value = reference_make(U->index, REFERENCE_UNIT);
        break;
    case 9:
        /* the speed asked for */
        value = U->pace;
        break;
    case 17:
        /* what the turret, or the body, has still to turn */
        if (TYPE->flags & TYPE_TURRET) {
            value = U->facing[1].target - U->facing[1].current;
            value = MAGNITUDE(value);
            break;
        }
        /* fall through */
    case 10:
        /* what the body has still to turn */
        value = U->facing[0].target - U->facing[0].current;
        value = MAGNITUDE(value);
        break;
    case 11:
        /* 1 while a step is under way */
        value = U->destination != 0;
        break;
    case 12:
        /* 1 when the weapon is ready */
        value = !U->fire_delay;
        break;
    case 13:
        /* not 0 when the unit ends in an explosion: asked by the
         * scripts of vehicles when they die */
        value = TYPE->traits & TRAIT_BLOWS_UP;
        break;
    case 15:
        /* 1 for a unit that was not built; only the script of the
         * carryall asks, to fly off when there is nothing left to do */
        value = (U->flags & UNIT_FLAG_NOT_BUILT) != 0;
        break;
    default: break; /* EXACT */
    }
    return value;
}

/* [1508:1EBB] The cost of a step of the unit in hand, for find_path.
 *
 *   direction  0..7
 *   returns    more than 255 when the step is not possible
 *
 * step_cost gives -1 for a structure that the unit could enter but that
 * does not expect it: the route may not lead through it. For one that
 * expects the unit it gives -2, which counts as a very cheap step.
 *
 * DEFECT: step_cost wants the direction as 0..7 too, and gets 0, 32,
 * ... 224. Its test for a diagonal step, an odd number, never holds
 * here, so the search takes diagonal steps at their full cost. */
int far path_price(int tile, int direction)
{
    register int value = step_cost(U, tile, direction << 5);
    if (value == -1) value = 256;
    return value;
}

/* [1508:1EEB] Callback 12: go one step along a route to a reference.
 * Does nothing while a step is under way.
 *
 *   returns  0 when the unit is there or the next step is refused, else
 *            1, also when there is no way at all
 *
 * With an empty route a new one is searched, and as much of it kept as
 * the record holds. The unit first turns to the next direction, which
 * stays at the head of the route until a later call can start the step.
 * Movement target and route are dropped on arrival, the target when no
 * way is found, the route when a step is refused.
 *
 * v1.07: a sandworm that finds no way waits 720 script rounds, a minute. */
unsigned far vm_path(Script far *script)
{
    int here;
    unsigned target = ARGUMENT;
    register int direction, goal;
    if (!U->destination && reference_valid(target)) {
        here = position_tile(U->position);
        goal = reference_tile(target);
        if (goal == here) {
            U->route[0] = -1;
            U->target_move = 0;
            return 0;
        }
        direction = U->route[0];
        if (direction == -1) {
            Path far *path = find_path(here, goal, path_scratch, PATH_SIZE,
                                       path_price, 255);
            memcpy(U->route, path->steps, MINIMUM(path->count, ROUTE_STEPS));
            if (U->route[0] == -1) {
                U->target_move = 0;
                if (U->type == UNIT_SANDWORM) {
                    /* v1.07: new. The member delay of the unit. */
                    unsigned far *timer = (unsigned far *)script;
                    timer--;
                    *timer = 720;
                }
            }
        } else {
            int length = tile_distance(goal, here);
            /* Not more steps than the goal is tiles away. */
            if (length < ROUTE_STEPS) U->route[length] = -1;
        }
        direction = U->route[0];
        if (direction != -1) {
            direction <<= 5;
            if (U->facing[0].current != direction)
                request_heading(U, direction, 0, 0);
            else {
                if (unit_begin_step(U)) {
                    memmove(U->route, U->route + 1, ROUTE_STEPS - 1);
                    U->route[ROUTE_STEPS - 1] = -1;
                    return 1;
                }
                U->route[0] = -1;
                return 0;
            }
        }
    }
    return 1;
}

/* [1508:20A2] Callback 30: find an idle structure of a type that has no
 * partner, pair it with the unit and make it the movement target.
 *
 *   returns  a reference to it, or 0
 *
 * The origin of the unit it carries is tried first; neither its type nor
 * its house is tested. */
unsigned far vm_reserve(Script far *script)
{
    Structure far *building;
    int type = ARGUMENT;
    Unit far *linked;
    register unsigned result, self;
    self = reference_make(U->index, REFERENCE_UNIT);
    linked = linked_unit((Object far *)U);
    if (linked) {
        building = reference_structure(linked->origin);
        if (building && building->state == STRUCTURE_STATE_IDLE &&
            !object_has_partner((Object far *)building)) {
            result = reference_make(building->index, REFERENCE_STRUCTURE);
            object_pair(self, result);
            U->target_move = object_partner(OBJECT);
            return result;
        }
    }
    for (building = structure_first(0, unit_house(U), type); building;
         building = structure_next(0)) {
        if (building->state == STRUCTURE_STATE_IDLE &&
            !object_has_partner((Object far *)building)) {
            result = reference_make(building->index, REFERENCE_STRUCTURE);
            object_pair(self, result);
            U->target_move = result;
            return result;
        }
    }
    return 0;
}

/* [1508:21E9] Callback 32: the load of the unit it carries, or its own
 * when it carries none. */
unsigned far vm_linked_load(Script far *script)
{
    if (U->link != -1) return unit_get(U->link)->load;
    return U->load;
}

/* [1508:221E] Callback 31: 1 when UNIT_FLAG_LOADED is set: a carrier has
 * a unit aboard, or a harvester has taken spice. */
unsigned far vm_loaded(Script far *script)
{
    return (U->flags & UNIT_FLAG_LOADED) != 0;
}

/* [1508:2238] Callback 4: leave the image of the dead unit on its tile.
 *
 * The animation depends on the ground (sand or not), on whether the unit
 * was run over (VAR_STATE is 1, set by unit_move) and on the type: one
 * set for DISPLAY_STEPS_3, single men, and one for the others.
 *
 * DEFECT: the tile is given the house of the unit here with a mask
 * that keeps bit 2 of the old house. image_stamp_start then does it
 * again with the right mask, unless all its records are in use. */
unsigned far vm_stamp(Script far *script)
{
    int image_kind;
    unsigned far *stream;
    register int variant, tile;
    tile = position_tile(position_center(U->position));
    image_stamp_cancel(tile);
    variant = landscapes[Terrain_Type(position_tile(U->position))].sand
                  ? 0
                  : 1; /* EXACT */
    if (U->script.variables[VAR_STATE] == 1) variant += 2;
    image_kind = ICON_GROUP_DEAD_UNITS; /* EXACT: through a local */
    if (TYPE->display == DISPLAY_STEPS_3)
        stream = stamp_steps_3[variant];
    else
        stream = stamp_other[variant];
    map_records[tile].flags &= 0xfc;
    map_records[tile].flags |= unit_house(U);
    image_stamp_start(stream, U->position, LAYOUT_1X1, unit_house(U),
                      image_kind);
    return 1;
}

/* [1508:2340] Callback 33: a survivor. By the spawn_chance of the type, of
 * 256, a UNIT_SOLDIER appears near the unit and gets the action given.
 * It stays under foreign control as long as the unit would have.
 *
 *   returns  1 when it was made, else 0 */
unsigned far vm_spawn(Script far *script)
{
    Unit far *child;
    if (random_next() < TYPE->spawn_chance) {
        child = unit_create(-1, UNIT_SOLDIER, U->owner,
                            random_move(U->position, 20, 1), random_next());
        if (child) {
            child->deviation = U->deviation;
            unit_set_action(child, ARGUMENT);
            return 1;
        }
    }
    return 0;
}

/* [1508:23E0] Callback 35: call a carrier of the type given. Only an idle
 * one of the house will come; none is made.
 *
 *   returns  a reference to the carrier, to the partner it has already,
 *            or 0
 *
 * The unit must have TYPE_MAY_CALL_CARRIER and not be under foreign
 * control. */
unsigned far vm_request_carrier(Script far *script)
{
    Unit far *carrier;
    register unsigned self;
    register unsigned other;
    int kind;
    if (object_has_partner(OBJECT)) return object_partner(OBJECT);
    if ((TYPE->flags & TYPE_MAY_CALL_CARRIER) && U->deviation == 0) {
        self = reference_make(U->index, REFERENCE_UNIT);
        kind = ARGUMENT; /* EXACT: through a local */
        /* EXACT: the reference is made again, not `self`. */
        carrier = find_carrier(kind, unit_house(U),
                               reference_make(U->index, REFERENCE_UNIT), 0);
        if (carrier) {
            other = reference_make(carrier->index, REFERENCE_UNIT);
            object_pair(self, other);
            carrier->target_move = self;
            return other;
        }
    }
    return 0;
}

/* [1508:24C6] Callback 36: if the partner of the unit is a carryall, let
 * it go. */
unsigned far vm_release_carrier(Script far *script)
{
    Unit far *carrier;
    register unsigned link = OBJECT->script.variables[VAR_LINK];
    if (link) {
        carrier = reference_unit(link);
        if (carrier && carrier->type == UNIT_CARRYALL) {
            carrier->target_move = 0;
            object_unpair(OBJECT);
        }
    }
    return 0;
}

/* [1508:2519] Callback 37: a reference to an idle structure of a type
 * that holds no unit and has no partner, or 0. */
unsigned far vm_available(Script far *script)
{
    int type = ARGUMENT;
    Structure far *building;
    for (building = structure_first(0, unit_house(U), type); building;
         building = structure_next(0)) {
        if (building->state == STRUCTURE_STATE_IDLE && building->link == -1 &&
            !building->script.variables[VAR_LINK])
            return reference_make(building->index, REFERENCE_STRUCTURE);
    }
    return 0;
}

/* [1508:25AC] Callback 39: tell the player that the unit is destroyed,
 * with its house and type. v1.07: in French (language 1) the type comes
 * first. */
unsigned far vm_destroyed(Script far *script)
{
    /* The text is "%s %s destroyed." */
    if (language == 1)
        sprintf(text_buffer, text_string(STR_DESTROYED),
                text_string(TYPE->label_text), house_info[unit_house(U)].name);
    else
        sprintf(text_buffer, text_string(STR_DESTROYED),
                house_info[unit_house(U)].name, text_string(TYPE->label_text));
    message_bar_update(text_buffer, 0);
    return 0;
}

/* [1508:260B] Callback 40: uncover the map around the unit, if it is on
 * the side of the player. */
unsigned far vm_reveal(Script far *script)
{
    unit_reveal(U);
    return 0;
}

/* [1508:2623] Callback 42: a harvester takes spice from its tile, one
 * unit of load in every second call on average.
 *
 *   returns  0 when it cannot go on here: it is full, there is no spice,
 *            or the tile has just lost a level of it (a chance of 1 in
 *            32 at each call); also for any other type; else 1 */
unsigned far vm_harvest(Script far *script)
{
    register int terrain, tile;
    if (U->type == UNIT_HARVESTER && U->load < 100) {
        tile = position_tile(U->position);
        terrain = Terrain_Type(tile);
        if (terrain == LANDSCAPE_SPICE || terrain == LANDSCAPE_THICK_SPICE) {
            U->load += random_next() & 1;
            U->flags |= UNIT_FLAG_LOADED;
            Unit_Mark(MARK_REDRAW, U);
            /* ORIGINAL: never so; the load was below 100 and grew by at
             * most 1. */
            if (U->load > 100) U->load = 100;
            if (!(random_next() & 31)) {
                Spice_Adjust(tile, -1);
                return 0;
            }
        } else
            return 0;
    } else
        return 0;
    return 1;
}

/* [1508:26E2] Callback 47: can the unit it carries not be set down at a
 * reference?
 *
 *   returns  0 when it can, else 1
 *
 * A tile is good when the unit is not blocked there; the unit then keeps
 * that position, otherwise it gets POSITION_NONE. A structure of the
 * house of the carrier is always good. If nothing is carried the answer
 * is 1 in all other cases.
 *
 * v1.07: a tile outside the part of the map in use is refused.
 *
 * DEFECT: for a structure of another house the answer looks reversed:
 * 0 when the unit has no access to it, 1 when it has. */
unsigned far vm_drop_check(Script far *script)
{
    Unit far *carried;
    register unsigned target = ARGUMENT;
    register unsigned index = reference_index(target);
    switch (reference_kind(target)) {
    case REFERENCE_TILE:
        if (!In_Radar(index)) return 1; /* v1.07: new */
        carried = linked_unit((Object far *)U);
        if (carried) {
            carried->position = reference_position(target);
            if (!unit_blocked(carried)) return 0;
            carried->position = POSITION_NONE;
        }
        break;
    case REFERENCE_STRUCTURE:
        if (structure_by_index(index)->owner == unit_house(U)) return 0;
        carried = linked_unit((Object far *)U);
        if (carried && !unit_access(carried, structure_by_index(index)))
            return 0;
        break;
    default: break; /* EXACT */
    }
    return 1;
}

/* [1508:27DF] Callback 48: for a reference to a tile, a random tile within
 * 5 tiles of the unit; for any other 0.
 *
 * ORIGINAL: the place is taken near the unit, not near the tile given. */
unsigned far vm_nearby(Script far *script)
{
    unsigned target = ARGUMENT;
    switch (reference_kind(target)) {
    case REFERENCE_TILE:
        return reference_make(position_tile(random_move(U->position, 80, 1)),
                              REFERENCE_TILE);
    default: break; /* EXACT */
    }
    return 0;
}

/* [1508:2848] Callback 49: the small movements of a unit at rest. In 2 of
 * 11 calls a foot unit takes another image; in 3 of 11 a foot, tracked
 * or wheeled unit turns its body or its turret to a random facing. */
unsigned far vm_idle(Script far *script)
{
    register int choice = random_range(0, 10);
    switch (TYPE->movement) {
    case MOVEMENT_FOOT:
        if (choice > 8) {
            U->frame = random_next() & 63;
            Unit_Mark(MARK_REDRAW, U);
        }
        /* fall through */
    case MOVEMENT_TRACKED:
    case MOVEMENT_WHEELED:
        if (choice <= 2)
            request_heading(U, random_next(), 0, (random_next() & 1) ? 0 : 1);
        break;
    default: break; /* EXACT */
    }
    return 0;
}

/* [1508:28D7] Callback 51: send the unit to an idle structure of a type
 * that holds no unit and has no partner, with ACTION_MOVE. v1.07: to the
 * nearest one; v1.0 took the first in the list.
 *
 *   returns  1 when there is one, else 0
 *
 * ORIGINAL: the movement target is set even if the action has to wait
 * for the end of a step, or is refused. */
unsigned far vm_route_building(Script far *script)
{
    int type = ARGUMENT;
    Structure far *building;
    Structure far *nearest = 0;
    register int closest = 0, distance;
    for (building = structure_first(0, unit_house(U), type); building;
         building = structure_next(0)) {
        if (building->state == STRUCTURE_STATE_IDLE && building->link == -1 &&
            !building->script.variables[VAR_LINK]) {
            distance = position_tile_distance(building->position, U->position);
            if (distance < closest || !closest) {
                closest = distance;
                nearest = building;
            }
        }
    }
    if (nearest) {
        unit_set_action(U, ACTION_MOVE);
        unit_set_goal(U, reference_make(nearest->index, REFERENCE_STRUCTURE));
        return 1;
    }
    return 0;
}

/* [DS:5976] Where vm_deploy tries to put the top left tile of the yard:
 * the unit's own tile, the one to its left, the one above and the one
 * above left, as distances in tile numbers. */
int deploy_offsets[4] = {0, -1, -MAP_SIDE, -MAP_SIDE - 1};

/* [1508:2991] Callback 9: turn the unit into a construction yard, on the
 * first place of four that takes it. If none does the unit stays, and
 * the player is told if it is his.
 *
 *   returns  1 on success, else 0 */
unsigned far vm_deploy(Script far *script)
{
    Structure far *yard = 0;
    int tile;
    register int i;
    Unit_Mark(MARK_CLEAR, U);
    tile = position_tile(U->position);
    for (i = 0; i < 4; i++) {
        yard = structure_create(-1, STRUCTURE_CONSTRUCTION_YARD, unit_house(U),
                                tile + deploy_offsets[i]);
        if (yard) break;
    }
    if (!yard) {
        if (unit_house(U) == PLAYER)
            message_bar_update(text_string(STR_UNIT_IS_UNABLE_TO_DEPLOY), 0);
        Unit_Mark(MARK_ENTER, U);
        return 0;
    }
    unit_remove(U);
    return 1;
}

/* [1508:2A76] Callback 54: a reference to the unit that a sandworm would
 * rather go for (prey_find in unit.c), or 0. */
unsigned far vm_prey(Script far *script)
{
    Unit far *target = prey_find(U);
    if (target) return reference_make(target->index, REFERENCE_UNIT);
    return 0;
}

/* [1508:2AB4] Callback 55: is the partner of the unit still good, that
 * is, paired with this unit and of the same owner? If not, the pair is
 * broken, and a partner that is a unit loses its movement target.
 *
 *   returns  1 when it is, else 0, also without a partner */
unsigned far vm_reciprocal(Script far *script)
{
    Object far *other;
    register unsigned link = object_partner(OBJECT);
    other = reference_object(link);
    if (other) {
        if (reference_make(U->index, REFERENCE_UNIT) !=
                other->script.variables[VAR_LINK] ||
            other->owner != U->owner) {
            if (reference_kind(link) == REFERENCE_UNIT)
                ((Unit far *)other)->target_move = 0;
            object_unpair(OBJECT);
            return 0;
        }
        return 1;
    } else
        object_unpair(OBJECT);
    return 0;
}

/* [1508:2B52] Callback 11: let the unit blink, for 32 blink rounds of
 * unit_update_all. */
unsigned far vm_blink(Script far *script)
{
    U->blink = 32;
    return 0;
}
