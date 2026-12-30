/* Structures at work: the update of all structures (palace, decay,
 * upgrades, repairs, production, the choices of a computer house) and
 * the routines that the structure scripts of BUILD.EMC call.
 *
 * Resident segment 075E (directory row 8), 0007..1633, with the data
 * DS:2DB2..2E35 and DS:7B0A..7B11. One original source file; the names
 * are assigned, not historical. The bytes 075E:0000..0006 are the end of
 * the last routine of row 7.
 *
 * Main data
 *   script_structure   the structure whose turn it is; OBJECT is the
 *                      same record, HOUSE its house, TYPE its type row
 *   Structure.link     the unit or structure held or being built, -1
 *                      none; Structure.countdown the work left on it
 *   Structure.state    idle, busy or ready (structur.h)
 *   script variable    VAR_LINK, the partner outside, a carrier or a
 *                      unit on its way here (link.c)
 *
 * How the routines relate
 *   game_run (gameloop.c) calls structure_update_all in every round of play.
 *   That routine makes each structure current in turn and lets its
 *   script take some steps (script.c); the script calls the callbacks by
 *   their number in structure_callbacks. So a callback works on
 *   script_structure and finds its first argument on the script stack.
 *
 * Build: bcc -ml -y -i64.
 * v1.07: with -d as well, which stores two equal literals once. */

#include <stdio.h>
#include "dune2.h"

/* The structure whose turn it is, and its type row.
 * EXACT: defined in front of the declaration headers, highest address first
 * (dune2.h). */
Structure far *script_structure;          /* [DS:7B0E] */
StructureType far *script_structure_type; /* [DS:7B0A] */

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

/* clang-format off */

/* [DS:2DB2] The routines a structure script can call, by number. The
 * first and the sixth serve other scripts too (scriptfn.c). */
ScriptCallback structure_callbacks[25] = {
    script_delay,                       /*  0 */
    build_unused,
    vm_structure_linked,
    vm_structure_find_carrier,
    build_set,
    vm_message,                         /*  5 */
    vm_structure_unit_clear,
    vm_structure_deploy,
    vm_structure_find_target,
    vm_structure_rotate_turret,
    vm_structure_direction,             /* 10 */
    vm_structure_fire,
    build_unused,
    build_get,
    vm_structure_voice,
    vm_structure_uncover,               /* 15 */
    build_unused,
    build_unused,
    build_unused,
    build_unused,
    build_unused,                       /* 20 */
    vm_structure_refine,
    vm_structure_explode,
    vm_structure_destroy,
    build_unused
};

/* clang-format on */

/* [DS:2E16] When the next round of each kind is due, on
 * clock_game_ticks. The two message formats follow as literals. */
static long next_decay = 0, next_work = 0, next_script = 0, next_palace = 0;

#define BUILDING script_structure
#define TYPE script_structure_type
#define OBJECT script_object
#define HOUSE house_current
#define PLAYER player_house

/* The first argument of a callback. */
#define ARGUMENT script->stack[script->stack_index]


/* v1.07: the script of a turret (BUILD.EMC) keeps the reference to its
 * target in this variable; unit_untarget (unit.c) clears it. */
#define VAR_TURRET_TARGET 2

/* v1.07: the most spice that the scenario counts for a side. */
#define SPICE_LIMIT 65000U

/* From the corner of a tile to its centre, x and y. */
#define HALF_TILE 0x800080L

/* [075E:0007] Update every structure. Four things have a clock of their
 * own. The times of decay and work are for the middle game speed; the other
 * two do not depend on it.
 *
 *   palace   every 60 ticks: count down to the next palace action. A
 *            computer house that has met an enemy acts at 0; the player
 *            acts through the panel.
 *   decay    every 10800 ticks, from the third campaign (campaign_level 2) on:
 *            a structure that decays and is above half strength loses
 *            some.
 *   work     every 30 ticks, one of three things: a step of an upgrade,
 *            a step of a repair, or production and the work of the
 *            repair bay. In the last case a computer house may also
 *            order a repair or a new product.
 *   script   every 5 ticks: count down the delay of the script or let it
 *            take three steps.
 *
 * DEFECT: a script step that returns 0 ends the whole routine, and the
 * structures further down the list lose this round. A step returns 0
 * when its script comes to an end and after the record was freed.
 * v1.07: the scripts of its BUILD.EMC do not come to an end any more; one
 * that has ended is started again. */
void far structure_update_all(void)
{
    int decay = 0, work = 0, script = 0, palace = 0;
    PoolSearch find;

    /* Which kinds of work are due? */
    if (next_work <= clock_game_ticks || structure_work_always) {
        work = 1;
        next_work = clock_game_ticks + speed_scale(30, 15, 60, 0);
    }
    if (next_decay <= clock_game_ticks && campaign_level > 1) {
        decay = 1;
        next_decay = clock_game_ticks + speed_scale(10800, 5400, 21600, 0);
    }
    if (next_script <= clock_game_ticks) {
        script = 1;
        next_script = clock_game_ticks + 5;
    }
    if (next_palace <= clock_game_ticks) {
        palace = 1;
        next_palace = clock_game_ticks + 60;
    }
    for (BUILDING = structure_first(&find, -1, -1); BUILDING;
         BUILDING = structure_next(&find)) {
        TYPE = &structure_types[BUILDING->type];
        OBJECT = (Object far *)BUILDING;
        HOUSE = house_get(BUILDING->owner);
        if (editor_mode) continue;
        /* The weapon of a palace. */
        if (palace && BUILDING->type == STRUCTURE_PALACE) {
            if (BUILDING->countdown) {
                BUILDING->countdown--;
                if (HOUSE == player_house_record) panel_draw(1);
            }
            if (BUILDING->countdown == 0 &&
                (HOUSE->flags & (HOUSE_FLAG_HUMAN | HOUSE_FLAG_CONTACT)) ==
                    HOUSE_FLAG_CONTACT)
                palace_activate(BUILDING);
        }
        /* Decay. */
        if (decay && (BUILDING->flags & STRUCTURE_FLAG_DECAYS) &&
            BUILDING->hitpoints > TYPE->hitpoints >> 1) {
            int amount = house_info[BUILDING->owner].decay;
            /* DEFECT: always true here, so every house loses one point
             * more than its row says. */
            if (BUILDING->flags & STRUCTURE_FLAG_DECAYS) amount++;
            structure_damage(BUILDING, amount, 0);
        }
        if (work) {
            if (BUILDING->events & STRUCTURE_EVENT_UPGRADING) {
                /* upgrade_left counts down from 100 in 20 steps, which
                 * cost half the price of the structure together. Without
                 * credits for a step the upgrade stops.
                 * DEFECT: STRUCTURE_FLAG_ON_HOLD, which structure_upgrade
                 * has set, stays when the upgrade ends or stops here. A
                 * product in work then waits until the player goes on
                 * with it. */
                unsigned cost = TYPE->cost / 40;
                if (HOUSE->credits >= cost) {
                    HOUSE->credits -= cost;
                    BUILDING->upgrade_left -= 5;
                    if (BUILDING->upgrade_left <= 0) {
                        BUILDING->upgrade_level++;
                        BUILDING->events &= ~STRUCTURE_EVENT_UPGRADING;
                        /* The heavy factory of the Ordos has no level 2. */
                        if (BUILDING->owner == HOUSE_ORDOS &&
                            BUILDING->type == STRUCTURE_HEAVY_FACTORY &&
                            BUILDING->upgrade_level == 2)
                            BUILDING->upgrade_level = 3;
                        BUILDING->upgrade_left =
                            structure_can_upgrade(BUILDING) ? 100 : 0;
                    }
                } else
                    BUILDING->events &= ~STRUCTURE_EVENT_UPGRADING;
            } else if (BUILDING->flags & STRUCTURE_FLAG_REPAIRING) {
                /* 5 hit points for the price of 2. v1.07: in v1.0 for
                 * the price of 10.
                 * ORIGINAL: the fraction is 0 for a type of more than
                 * 512 hit points, so the palace is repaired for nothing. */
                unsigned cost = Cardinal_To_Fixed(TYPE->hitpoints, 2);
                cost = Fixed_To_Cardinal(TYPE->cost, cost);
                if (HOUSE->credits >= cost) {
                    HOUSE->credits -= cost;
                    /* v1.07: only 3 for a computer house below
                     * campaign_level 3 */
                    if (BUILDING->owner != PLAYER && campaign_level < 3)
                        BUILDING->hitpoints += 3;
                    else
                        BUILDING->hitpoints += 5;
                    /* ORIGINAL: not >=. A repair that reaches the full
                     * strength exactly takes and pays one step more. */
                    if (BUILDING->hitpoints > TYPE->hitpoints) {
                        BUILDING->hitpoints = TYPE->hitpoints;
                        BUILDING->flags &= ~(STRUCTURE_FLAG_REPAIRING |
                                             STRUCTURE_FLAG_ON_HOLD);
                    }
                } else
                    BUILDING->flags &= ~STRUCTURE_FLAG_REPAIRING;
            } else {
                if (!(BUILDING->flags & STRUCTURE_FLAG_ON_HOLD) &&
                    BUILDING->countdown && BUILDING->link != -1 &&
                    BUILDING->state == STRUCTURE_STATE_BUSY &&
                    (TYPE->flags & TYPE_FACTORY)) {
                    /* One step of production. countdown began as the
                     * build time in 8.8; a step takes 256 from it, less
                     * for a damaged factory, and costs as much of the
                     * price. cost_rest keeps the part of a credit.
                     *
                     * DEFECT: the two tests for the repair bay are
                     * never true: its type has no TYPE_FACTORY. */
                    unsigned cost, total, whole, speed;
                    ObjectType far *kind;
                    if (BUILDING->type == STRUCTURE_CONSTRUCTION_YARD)
                        kind = (ObjectType far *)
                            &structure_types[BUILDING->product];
                    else if (BUILDING->type == STRUCTURE_REPAIR)
                        kind = (ObjectType far *)
                            &unit_types[unit_get(BUILDING->link)->type];
                    else
                        kind = (ObjectType far *)
                            &unit_types[BUILDING->product];
                    if (BUILDING->hitpoints == TYPE->hitpoints)
                        speed = 256;
                    else
                        speed = Cardinal_To_Fixed(TYPE->hitpoints,
                                                  BUILDING->hitpoints);
                    /* v1.07: a computer house works slower in the early
                     * campaigns: 95 of 256 at campaign_level 0, 20 more
                     * for each, 255 at 8, the last one. */
                    if (BUILDING->owner != PLAYER)
                        speed = MINIMUM(speed, campaign_level * 20 + 95);
                    cost = Cardinal_To_Fixed(kind->build_time, kind->cost);
                    if (speed != 256) cost = Fixed_To_Cardinal(cost, speed);
                    if (BUILDING->type == STRUCTURE_REPAIR) {
                        cost >>= 2;
                        cost = MAXIMUM(cost, 1);
                    }
                    total = BUILDING->cost_rest + cost;
                    whole = total >> 8;
                    if (HOUSE->credits >= whole) {
                        BUILDING->cost_rest = total & 255;
                        /* EXACT: not HOUSE */
                        house_get(BUILDING->owner)->credits -= whole;
                        if (BUILDING->countdown >= speed)
                            BUILDING->countdown -= speed;
                        else
                            BUILDING->countdown = 0;
                        /* The product is finished. */
                        if (BUILDING->countdown == 0) {
                            BUILDING->cost_rest = 0;
                            structure_set_state(BUILDING,
                                                STRUCTURE_STATE_READY);
                            if (BUILDING->owner == PLAYER) {
                                if (BUILDING->type != STRUCTURE_BARRACKS &&
                                    BUILDING->type != STRUCTURE_WOR) {
                                    int text;
                                    switch (BUILDING->type) {
                                    case STRUCTURE_CONSTRUCTION_YARD:
                                        text = STR_IS_COMPLETED_AND_READY_TO;
                                        break;
                                    case STRUCTURE_HI_TECH:
                                        text = STR_IS_COMPLETE;
                                        break;
                                    default:
                                        text = STR_IS_COMPLETED_AND_AWAITING;
                                        break;
                                    }
                                    sprintf(text_buffer, "%s %s",
                                            text_string(kind->name_text),
                                            text_string(text));
                                    message_bar_update(text_buffer, 0);
                                    /* "construction complete" */
                                    audio_voice_request(VOICE_CONST);
                                }
                            } else if (BUILDING->type ==
                                       STRUCTURE_CONSTRUCTION_YARD) {
                                /* A computer house puts the structure in
                                 * the place of a lost one of the type, or
                                 * takes its price back. */
                                Structure far *built;
                                int i;
                                /* EXACT: not OBJECT */
                                built = linked_building(
                                    (Object far *)BUILDING);
                                BUILDING->link = -1;
                                structure_set_state(BUILDING,
                                                    STRUCTURE_STATE_IDLE);
                                for (i = 0; i < REBUILD_SLOTS; i++) {
                                    if (built->type ==
                                            HOUSE->rebuild[i].type &&
                                        structure_place(
                                            built, HOUSE->rebuild[i].tile)) {
                                        HOUSE->rebuild[i].type = 0;
                                        HOUSE->rebuild[i].tile = 0;
                                        break;
                                    }
                                }
                                if (i == 5) {
                                    HOUSE->credits +=
                                        structure_types[built->type].cost;
                                    structure_free(built);
                                }
                            }
                        }
                    } else if (BUILDING->owner == PLAYER) {
                        /* No credits. A computer house just tries again. */
                        BUILDING->flags |= STRUCTURE_FLAG_ON_HOLD;
                        message_bar_update(
                            text_string(STR_INSUFFICIENT_FUNDS), 0);
                    }
                }
                if (BUILDING->type == STRUCTURE_REPAIR) {
                    if (!(BUILDING->flags & STRUCTURE_FLAG_ON_HOLD)) {
                        if (BUILDING->countdown && BUILDING->link != -1) {
                            /* One step of the repair bay on the unit
                             * inside, for 2/256 of the price of the unit.
                             * Without credits it waits. */
                            unsigned cost, speed;
                            if (BUILDING->hitpoints == TYPE->hitpoints)
                                speed = 256;
                            else
                                speed = Cardinal_To_Fixed(TYPE->hitpoints,
                                                          BUILDING->hitpoints);
                            cost = unit_types[linked_unit(OBJECT)->type].cost;
                            cost = Fixed_To_Cardinal(cost, 2);
                            if (HOUSE->credits >= cost) {
                                HOUSE->credits -= cost;
                                if (BUILDING->countdown >= speed)
                                    BUILDING->countdown -= speed;
                                else
                                    BUILDING->countdown = 0;
                                if (BUILDING->countdown == 0) {
                                    BUILDING->countdown = 0; /* EXACT */
                                    structure_set_state(BUILDING,
                                                        STRUCTURE_STATE_READY);
                                    /* "vehicle repaired": messages 55 to
                                     * 60, by the house */
                                    if (BUILDING->owner == PLAYER)
                                        audio_voice_request(
                                            PLAYER +
                                            VOICE_HARK_VEHICLE_REPAIR);
                                }
                            } else
                                ; /* EXACT: the empty else */
                        }
                    } else if (HOUSE->credits)
                        /* v1.07: new. The repair bay goes on when the
                         * house has credits again. */
                        BUILDING->flags &= ~STRUCTURE_FLAG_ON_HOLD;
                }
                /* A computer house that has met an enemy repairs what is
                 * below half strength, or gives an idle factory its next
                 * product. */
                if ((HOUSE->flags & HOUSE_FLAG_CONTACT) &&
                    (BUILDING->flags & OBJECT_ALLOCATED) &&
                    BUILDING->owner != PLAYER && HOUSE->credits) {
                    if (BUILDING->hitpoints < TYPE->hitpoints >> 1 &&
                        HOUSE->credits) /* EXACT: tested again */
                        structure_repair(BUILDING, 1, 0);
                    else if ((TYPE->flags & TYPE_FACTORY) &&
                             BUILDING->countdown == 0 &&
                             BUILDING->link == -1) {
                        int product = structure_choose_product(BUILDING);
                        if (product != -1)
                            structure_request(BUILDING, product);
                    }
                }
            }
        }
        /* The script. */
        if (script) {
            if (BUILDING->delay == 0) {
                if (script_ready(&BUILDING->script)) {
                    /* v1.07: does nothing; perhaps a place to stop at in
                     * a debugger (GUESS). */
                    if (BUILDING->type == STRUCTURE_WINDTRAP) {
                        unused_3348++;
                        unused_3348--;
                    }
                    if (debug_mode) {
                        unused_3348 = 0;
                        script_run_count++;
                        /* The stack grows down from 15. */
                        if (SCRIPT_STACK - BUILDING->script.stack_index >
                            script_stack_peak)
                            script_stack_peak =
                                SCRIPT_STACK - BUILDING->script.stack_index;
                    }
                    if (!script_step(&BUILDING->script)) return;
                    if (!script_step(&BUILDING->script)) return;
                    if (!script_step(&BUILDING->script)) return;
                } else {
                    /* v1.07: new. A script that has ended starts again. */
                    script_state_initialize(&BUILDING->script,
                                            BUILDING->script.image);
                    script_state_select_entry(&BUILDING->script,
                                              BUILDING->type);
                }
            } else
                BUILDING->delay--;
        }
    }
}

/* [075E:09AF] Callbacks 1, 12, 16..20 and 24: nothing; returns 0. */
unsigned far build_unused(Script far *script)
{
    return 0;
}

/* [075E:09B8] Callback 13: the state of the structure. */
unsigned far build_get(Script far *script)
{
    return BUILDING->state;
}

/* [075E:09C7] Callback 2: the partner of the structure, if that is a
 * unit whose partner is this structure.
 *
 *   returns  its reference; else 0, and both links are removed */
unsigned far vm_structure_linked(Script far *script)
{
    Unit far *other;
    unsigned self, back, link;

    self = reference_make(BUILDING->index, REFERENCE_STRUCTURE);
    link = object_partner(OBJECT);
    other = reference_unit(link);
    back = object_partner((Object far *)other);
    if (back == self) return link;
    object_unpair((Object far *)other);
    object_unpair(OBJECT);
    return 0;
}

/* [075E:0A42] Callback 3: when the unit inside is ready, call a carrier
 * for it and make that the partner of the structure. If no tile beside
 * the structure is free, a missing carryall is created.
 *
 * A harvester of the player that has an exit and no place to be flown
 * back to (trail[0] is 0) gets no carrier.
 *
 *   argument  the unit type of the carrier
 *   returns   a reference to the carrier, or 0 */
unsigned far vm_structure_find_carrier(Script far *script)
{
    Unit far *unit;
    int type;
    unsigned link;
    int tile;

    if (BUILDING->state == STRUCTURE_STATE_READY && OBJECT->link != -1) {
        type = ARGUMENT;
        tile = exit_tile(BUILDING, 0);
        unit = linked_unit(OBJECT);
        if (BUILDING->owner == PLAYER && unit &&
            unit->type == UNIT_HARVESTER && unit->trail[0] == 0 && tile != 0)
            return 0;
        unit = find_carrier(type, OBJECT->owner,
                            reference_make(OBJECT->index, REFERENCE_STRUCTURE),
                            !tile);
        if (unit) {
            link = reference_make(unit->index, REFERENCE_UNIT);
            object_set_partner(OBJECT, link);
            return link;
        }
    }
    return 0;
}

/* [075E:0B4A] Callback 4: set the state of the structure; returns 0.
 *
 *   argument  STRUCTURE_STATE_..., -1, or -2: idle when it holds
 *             nothing, busy while the countdown runs, else ready */
unsigned far build_set(Script far *script)
{
    register int state = ARGUMENT;

    if (state == -2) {
        if (BUILDING->link != -1) {
            if (BUILDING->countdown) /* EXACT: not a conditional */
                state = STRUCTURE_STATE_BUSY;
            else
                state = STRUCTURE_STATE_READY;
        } else
            state = STRUCTURE_STATE_IDLE;
    }
    structure_set_state(BUILDING, state);
    return 0;
}

/* [075E:0BA0] Callback 7: let the first unit held by the structure out.
 * An aircraft starts above the structure; any other unit is put on a
 * free tile beside it, facing away, a harvester on the side of the
 * nearest spice. The next unit in the chain moves up; when there is none
 * the structure becomes idle.
 *
 *   returns  1, or 0 when nothing came out */
unsigned far vm_structure_deploy(Script far *script)
{
    Unit far *u;
    register int tile;

    if (BUILDING->link != -1) {
        u = linked_unit((Object far *)BUILDING); /* EXACT: not OBJECT */

        if (unit_types[u->type].movement == MOVEMENT_AIR &&
            place_unit(u, BUILDING->position)) {
            BUILDING->link = u->link;
            u->link = -1;
            if (BUILDING->link == -1)
                structure_set_state(BUILDING, STRUCTURE_STATE_IDLE);
            object_unpair(OBJECT);
            /* "unit launched": messages 49 to 54, by the house */
            if (BUILDING->owner == PLAYER)
                audio_voice_request(PLAYER + VOICE_HARK_UNIT_LAUNCH);
            return 1;
        }

        tile = exit_tile(BUILDING, u->type == UNIT_HARVESTER);
        if (tile) {
            u->seen |= BUILDING->seen;
            if (place_unit(u, position_center(tile_center(tile)))) {
                BUILDING->link = u->link;
                u->link = -1;
                /* one of the eight directions, for body and turret */
                request_heading(
                    u,
                    position_heading(BUILDING->position, u->position) & 0xe0,
                    1, 0);
                request_heading(u, u->facing[0].current, 1, 1);
                /* ORIGINAL: shown for a unit of any type. */
                if (u->owner == PLAYER)
                    hint_show(HINT_SEARCH_FOR_SPICE_FIELDS_TO, 0x6a);
                if (BUILDING->link == -1)
                    structure_set_state(BUILDING, STRUCTURE_STATE_IDLE);
                object_unpair(OBJECT);
                /* "harvester deployed", messages 68 to 73, or "unit
                 * deployed", 30 to 35, by the house.
                 * EXACT: PLAYER in both arms */
                if (BUILDING->owner == PLAYER &&
                    BUILDING->type != STRUCTURE_REPAIR)
                    audio_voice_request(
                        u->type == UNIT_HARVESTER
                            ? PLAYER + VOICE_HARK_HARVEST_DEPLOY
                            : PLAYER + VOICE_HARK_UNIT_DEPLOY);
                return 1;
            }
        }
    }
    return 0;
}

/* [075E:0DCD] Callback 8: choose a target for a turret among the units
 * that are no allies and that its house has seen. An ornithopter need
 * not be seen and counts within three times the range.
 *
 *   argument  the range in position units
 *   returns   a reference to the unit, or 0
 *
 * DEFECT: a unit in range writes the best distance over its own, not
 * the reverse. The best distance stays 32000, and the last unit of the
 * list that is in range wins, not the nearest. */
unsigned far vm_structure_find_target(Script far *script)
{
    Unit far *u;
    long distance;
    long best;
    long range;
    Unit far *found;

    found = 0;
    best = 32000;
    range = ARGUMENT;

    for (u = unit_first(0, -1, -1); u; u = unit_next(0)) {
        /* v1.07: the two tests changed places; the result is the same. */
        if (allied(unit_house(u), BUILDING->owner)) continue;
        if (u->type != UNIT_THOPTER && !(u->seen & (1 << BUILDING->owner)))
            continue;
        /* EXACT: the cast; the sign goes into the long */
        distance = (int)position_distance(BUILDING->position, u->position);
        if (distance < best) {
            if (u->type == UNIT_THOPTER) {
                if (distance < range * 3) {
                    distance = best;
                    found = u;
                }
            } else {
                if (distance < range) {
                    distance = best;
                    found = u;
                }
            }
        }
    }

    if (found) return reference_make(found->index, REFERENCE_UNIT);
    return 0;
}

/* [075E:0F4A] Callback 9: turn a turret by one of eight directions, the
 * shorter way round, and show it. The ground image of the tile tells
 * where it points now.
 *
 *   argument  a reference to the target
 *   returns   1 if it turned, or if the tile shows no image of a turret;
 *             0 if it points there already or there is no target
 *
 * v1.07: the routine works out the heading to the target itself; in v1.0
 * the argument was the heading, 0..255. */
unsigned far vm_structure_rotate_turret(Script far *script)
{
    int wanted;
    unsigned place;
    unsigned target_place;
    int base;
    unsigned target;
    int tile;
    register int rotation;
    register int step;

    target = ARGUMENT;
    if (target == 0) return 0;
    target_place = position_tile(reference_position(target));
    place = position_tile(BUILDING->position);
    /* The eight images begin at entry 2 of the group.
     * EXACT: not written as an index of stamp_images */
    base = *(stamp_images +
             (BUILDING->type == STRUCTURE_ROCKET_TURRET
                  ? stamp_images[ICON_GROUP_ROCKET_TURRET]
                  : stamp_images[ICON_GROUP_TURRET]) +
             2);
    tile = map_records[place].ground;
    rotation = tile - base;
    if (rotation < 0 || rotation >= 8) return 1;

    wanted = position_heading(tile_center(place), tile_center(target_place));
    wanted = Facing_To_8(wanted & 0xff);
    if (wanted != rotation) {
        step = wanted - rotation;
        while (step > 4)
            step -= 8;
        while (step < -4)
            step += 8;
        if (step < 0)
            rotation--;
        else
            rotation++;
        rotation &= 7;

        map_records[place].ground = base + rotation;
        BUILDING->image_offset = rotation;
        Refresh_Cell(place, 0, 0);
        return 1;
    }
    return 0;
}

/* [075E:1050] Callback 10: the heading from a turret to a target, one of
 * the eight that are multiples of 32.
 *
 *   argument  a reference; for an invalid one the heading the turret has
 *             now is returned */
unsigned far vm_structure_direction(Script far *script)
{
    register unsigned direction = 0; /* EXACT: the 0 */
    register unsigned target = ARGUMENT;

    direction =
        (reference_valid(target)
             ? Facing_To_8(position_heading(BUILDING->position + HALF_TILE,
                                            reference_position(target)))
             : BUILDING->image_offset)
        << 5;
    return direction;
}

/* [075E:10BA] Callback 6: a unit gives up its partner and its way there;
 * returns 0.
 *
 *   argument  a reference; nothing happens if it is not a unit */
unsigned far vm_structure_unit_clear(Script far *script)
{
    Unit far *u;
    register unsigned target = ARGUMENT;

    if (reference_valid(target) && reference_kind(target) == REFERENCE_UNIT) {
        u = reference_unit(target);
        object_unpair((Object far *)u);
        if (u) u->target_move = 0;
    }
    return 0;
}

/* [075E:111F] Callback 11: fire at a target. The rocket turret fires a
 * rocket, but a bullet at less than 3 tiles; every other type fires a
 * bullet.
 *
 *   returns   the time to reload, that of a launcher or a tank; 0 if
 *             nothing was fired
 *
 * v1.07: the target is VAR_TURRET_TARGET, in v1.0 the argument.
 * A rocket does 30 points of damage and a bullet 20, in v1.0 40 and 25. */
unsigned far vm_structure_fire(Script far *script)
{
    Position position;
    int delay;
    unsigned target;
    Unit far *bullet;
    register int type;
    register int damage;

    position = BUILDING->position;
    target = BUILDING->script.variables[VAR_TURRET_TARGET];
    if (target == 0) return 0;
    type = -1; /* EXACT */
    if (BUILDING->type == STRUCTURE_ROCKET_TURRET) {
        type = UNIT_AROCKET;
        /* EXACT: the cast */
        if ((int)position_distance(position, reference_position(target)) <
            0x300)
            type = UNIT_BULLET;
    } else
        type = UNIT_BULLET;

    position += HALF_TILE;
    damage = 0;
    delay = 0;
    switch (type) {
    case UNIT_AROCKET:
        damage = 30;
        delay = speed_scale(unit_types[UNIT_LAUNCHER].fire_delay, 1, 255, 0);
        break;
    case UNIT_BULLET:
        damage = 20;
        delay = speed_scale(unit_types[UNIT_TANK].fire_delay, 1, 255, 0);
        break;
    default: type = -1; break; /* EXACT */
    }

    if (type != -1 &&
        (bullet = projectile_create(position, type, BUILDING->owner, damage,
                                    target)) != 0) {
        bullet->origin = reference_make(BUILDING->index, REFERENCE_STRUCTURE);
        return delay;
    }
    return 0;
}

/* [075E:1242] Callback 14: play a sound effect at a structure of the
 * player; returns 0.
 *
 *   argument  the number of the effect */
unsigned far vm_structure_voice(Script far *script)
{
    if (BUILDING->owner == PLAYER)
        audio_effect_play(ARGUMENT, BUILDING->position);
    return 0;
}

/* [075E:1281] Callback 15: uncover the map around a structure of the
 * player, as far as its type sees; returns 0. */
unsigned far vm_structure_uncover(Script far *script)
{
    if (BUILDING->owner == PLAYER) Sight_From(BUILDING->position, TYPE->sight);
    return 0;
}

/* [075E:12B5] Callback 21: turn a part of the load of the harvester
 * inside into credits: up to 3 units of spice, less in a damaged
 * refinery, for 7 credits each, or 6 to 9 if the harvester is not the
 * player's. The script then waits 6 rounds. A structure that holds no
 * unit becomes idle.
 *
 *   returns  1 while there was something to unload, else 0
 *
 * v1.07: 6 to 9 at random, in v1.0 always 10; and the two sums of the
 * scenario stop at 65000, where in v1.0 they could pass 65535 and begin
 * at 0 again.
 *
 * ORIGINAL: the sum of the enemy is replaced by the sum of the player's
 * side. */
unsigned far vm_structure_refine(Script far *script)
{
    Unit far *u;
    unsigned amount;
    register int credits;

    if (BUILDING->link != -1) {
        u = unit_get(BUILDING->link);
        amount = Cardinal_To_Fixed(TYPE->hitpoints, BUILDING->hitpoints);
        amount = Fixed_To_Cardinal(3, amount);
        amount = MINIMUM(amount, u->load);
        if (u->load != 0) amount = MAXIMUM(amount, 1);
        if (amount != 0) {
            credits = 7; /* EXACT: not a conditional */
            if (u->owner != PLAYER) {
                credits = 7; /* EXACT: this and the three steps */
                credits = credits + (random_next() & 3);
                credits--;
            }
            credits *= amount;
            if (allied(BUILDING->owner, PLAYER)) {
                scenario.allied_spice += credits;
                scenario.allied_spice =
                    MINIMUM(scenario.allied_spice, SPICE_LIMIT);
            } else {
                scenario.enemy_spice += credits;
                scenario.enemy_spice =
                    MINIMUM(scenario.allied_spice, SPICE_LIMIT);
            }
            house_get(BUILDING->owner)->credits += credits;

            u->load -= amount;
            if (!u->load) u->flags &= ~UNIT_FLAG_LOADED;
            BUILDING->delay = 6;
            return 1;
        }
    } else
        structure_set_state(BUILDING, STRUCTURE_STATE_IDLE);
    return 0;
}

/* [075E:13F5] Callback 22: an explosion of kind 14 on every tile of the
 * structure, without damage; returns 0. */
unsigned far vm_structure_explode(Script far *script)
{
    int far *layout;
    unsigned tile;
    unsigned place;
    register int i;

    place = position_tile(BUILDING->position);
    layout = layout_tile_offsets[TYPE->layout];
    for (i = 0; i < layout_tile_counts[TYPE->layout]; i++) {
        tile = place + *layout++;
        explosion_start(EXPLOSION_COLLAPSE, tile_center(tile), 0, 0);
    }
    return 0;
}

/* [075E:1473] Callback 23: remove a destroyed structure; returns 0. On
 * each of its tiles a soldier may survive, by the spawn chance of the
 * type, with a part of his strength. One of the player moves to a point
 * up to 2 tiles away, any other attacks. If the structure was the
 * player's the message bar reports the loss.
 *
 * ORIGINAL: structure_retire frees the record, and the rest of the
 * routine still reads the owner from it. */
unsigned far vm_structure_destroy(Script far *script)
{
    int far *layout;
    unsigned tile;
    unsigned place;
    Unit far *u;
    register int i;
    register unsigned health;

    place = position_tile(BUILDING->position);
    structure_retire(BUILDING);
    layout = layout_tile_offsets[TYPE->layout];
    for (i = 0; i < layout_tile_counts[TYPE->layout]; i++) {
        tile = place + *layout++;
        if (random_next() >= TYPE->spawn_chance) continue;
        u = unit_create(-1, UNIT_SOLDIER, BUILDING->owner, tile_center(tile),
                        random_next());
        if (!u) continue;
        /* EXACT: health, in two steps */
        health = random_next() | 3;
        health = Fixed_To_Cardinal(unit_types[UNIT_SOLDIER].hitpoints, health);
        u->hitpoints = health;
        if (BUILDING->owner != PLAYER)
            unit_set_action(u, ACTION_ATTACK);
        else {
            unit_set_action(u, ACTION_MOVE);
            u->target_move =
                reference_make(position_tile(random_move(u->position, 32, 1)),
                               REFERENCE_TILE);
        }
    }

    if (editor_mode == 0 && BUILDING->owner == PLAYER) {
        /* "is destroyed.", after the house and the structure.
         * v1.07: in French (1) after the structure and the house */
        if (language == 1)
            sprintf(text_buffer, "%s %s %s", text_string(TYPE->name_text),
                    house_info[BUILDING->owner].name,
                    text_string(STR_IS_DESTROYED));
        else
            sprintf(text_buffer, "%s %s %s", house_info[BUILDING->owner].name,
                    text_string(TYPE->name_text),
                    text_string(STR_IS_DESTROYED));
        message_bar_update(text_buffer, 0);
    }
    return 0;
}
