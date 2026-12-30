/* Units: one movement step, creation and removal, damage, selection,
 * the choice of targets, turning and speed, delivery from the map edge,
 * projectiles, entering buildings, and the questions the path search
 * and the scripts ask about a unit.
 *
 * Resident segment 17BE (directory row 33), 0004..35CD. One original
 * source file; the names are assigned, not historical. The bytes
 * 17BE:0000..0003 are the end of the last routine of row 32.
 *
 * Main data
 *   Unit       a record of the unit pool (unitpool.c), unit.h
 *   UnitType   its row of unit_types (unitdata.c): KIND(unit)
 *   Reference  a unit, a structure or a tile in one word (refer.c)
 *   Position   a place on the map in 1/256 tile, types.h
 * A shot in flight is a unit as well (types UNIT_DEATH_HAND to
 * UNIT_SONIC_BLAST): projectile_create makes it and unit_move
 * lets it hit.
 *
 * How the routines relate
 *   life       unit_create makes a unit, unit_remove takes
 *              it out of the game. unit_store takes it off the
 *              map and keeps it (inside a building or a carrier),
 *              place_unit puts it back. unit_deliver and
 *              find_carrier bring carriers in.
 *   movement   the unit script (unitscr.c) starts each tile with
 *              unit_begin_step. unit_update_all, in the same file,
 *              calls unit_move_tick every 3 ticks, which calls
 *              unit_move, and unit_turn every 4. unit_speed and
 *              request_heading set what those two consume.
 *              step_cost and unit_blocked answer for one
 *              tile, unit_access for one building.
 *   fighting   choose_target picks with unit_target and
 *              unit_priority; unit_set_target and
 *              unit_set_goal record the choice;
 *              unit_damage takes hit points; deviate and
 *              unit_recover start and end foreign control.
 *   player     unit_select, unit_describe,
 *              unit_action_button, pick_tile.
 *
 * Build: bcc -ml -y -d. v1.07: -d is new, it stores the string "%s %s" of
 * unit_describe, which now stands there twice, once.
 * EXACT: the line number option -y is needed. Without it the compiler
 * joins equal instruction runs differently in two places (17BE:2AC9
 * and 17BE:330F) and the bytes differ. */
#include <string.h>
#include <stdio.h>
#include "dune2.h"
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

/* EXACT: a null argument is a long zero, as the large model headers
 * define NULL: the calls at 10A6, 2AF6 and 35B6 load AX and DX. */
#define NULL 0L

/* The type row of a unit. */
#define KIND(u) unit_types[(u)->type]

/* v1.07: new, the strength of a wall (as in explosn.c), and the variable
 * of the script of a turret that holds the reference to its target. */
#define WALL_HEALTH (structure_types[STRUCTURE_WALL].hitpoints)
#define VAR_TURRET_TARGET 2

/* The two tables and the three strings below are the whole
 * initialized data of this file, DS:597E..59DE. */

/* [DS:597E] Where the 17 explosions of a UNIT_DEATH_HAND warhead go,
 * in position units from the point of impact. */
/* clang-format off */
Offset blast_offsets[17] = {
    {0, 0},
    {0, -256}, {200, -200}, {256, 0}, {200, 200},
    {0, 256}, {-200, 200}, {-256, 0}, {-200, -200},
    {0, -512}, {400, -400}, {512, 0}, {400, 400},
    {0, 512}, {-400, 400}, {-512, 0}, {-400, -400}
};
/* clang-format on */

/* [17BE:0004] One movement step of a unit: advance it by `distance`
 * position units along its heading and deal with what it meets.
 *
 * - Off the map: a TRAIT_STAYS_ON_MAP type stays where it is and gets
 *   a new heading (the old one plus 0..15); every other type is
 *   removed. A staying unit with UNIT_FLAG_NOT_BUILT, no link and no
 *   partner is removed as well.
 * - A TRAIT_CRUSHES type closer than 48 to its destination kills a
 *   foot unit on the tile; otherwise it leaves tracks on bare sand or
 *   dunes.
 * - A sonic blast damages what is on each tile it passes and loses a
 *   hit point for each step; it is removed when none is left or its
 *   time of flight (fire_delay) has run out.
 * - A bullet explodes on a wall, a structure or a mountain; one fired
 *   by a structure passes the walls and structures of its own house.
 * - On arrival (the distance left grew, or is below 16) an exploding
 *   type whose time of flight (fire_delay) has run out, or a
 *   UNIT_AROCKET, explodes and is removed; for another one nothing is
 *   done here. A ground unit takes its destination as position, may
 *   wear, enters a building on the tile and opens a spice bloom; a
 *   saboteur blows up near its target or at a wall.
 *
 *   returns  nonzero when the unit arrived or was removed; 0 for a sonic
 *            blast in any case
 *
 * DEFECT: on arrival at a bloom tile the ground is restored at the
 * selected map tile, not at the tile the unit entered. A slab or a wall
 * there is lost. The bloom itself is taken off by the two routines called
 * at the end. */
int far unit_move(Unit far *unit, int distance)
{
    int range;
    Position next;
    int arrived;
    UnitType far *row;
    Position goal;
    int spice = 0;
    int special = 0;
    register int tile;

    if (!unit) return 0;
    if (!(unit->flags & OBJECT_USED)) return 0;
    row = &KIND(unit);

    /* The new place. Off the map: turn an aircraft round, remove others. */
    next = move_heading(unit->position, unit->facing[0].current, distance);
    if (unit->position == next) return 0;
    if (next & 0xc000c000L) { /* off the 64 by 64 map */
        if (row->traits & TRAIT_STAYS_ON_MAP) {
            next = unit->position;
            request_heading(
                unit, (unit->facing[0].current + (random_next() & 15)) & 255,
                0, 0);
        } else {
            unit_remove(unit);
            return 1;
        }
        if ((unit->flags & UNIT_FLAG_NOT_BUILT) && unit->link == -1 &&
            !object_has_partner((Object far *)unit)) {
            unit_remove(unit);
            return 1;
        }
    }

    /* Shake on rough ground. */
    unit->wobble = 0;
    if ((row->traits & TRAIT_WOBBLES) && (unit->flags & UNIT_FLAG_WOBBLING))
        unit->wobble = random_next() & 7;

    /* Close to the middle of the tile: run over men, or leave tracks. */
    range = position_distance(next, unit->destination);
    tile = position_tile(next);
    if ((row->traits & TRAIT_CRUSHES) && range < 48) {
        Unit far *other = Cell_Unit(tile);
        if (other && KIND(other).movement == MOVEMENT_FOOT &&
            (other->flags & OBJECT_ALLOCATED)) {
            /* v1.07: new, the unit is deselected and forgotten as a target
             * as soon as it is run over. */
            if (selected_unit == other) unit_select(NULL);
            unit_untarget(other);
            other->script.variables[VAR_STATE] = 1;
            unit_set_action(other, ACTION_DIE);
        } else {
            register int ground = Terrain_Type(tile);
            if ((ground == LANDSCAPE_SAND || ground == LANDSCAPE_DUNE) &&
                map_records[tile].overlay == 0)
                image_stamp_start(
                    unit_tracks[Facing_To_8(unit->facing[0].current)],
                    unit->position, LAYOUT_1X1, unit->owner,
                    ICON_GROUP_TRACKS);
        }
    }

    /* Leave the old place. */
    Unit_Mark(MARK_CLEAR, unit);
    if (row->movement == MOVEMENT_AIR) unit->flags ^= UNIT_FLAG_FLICKER;
    goal = unit->destination;
    distance = position_distance(next, goal);
    if (unit->type == UNIT_SONIC_BLAST) {
        /* A sonic blast: hurt who or what is here and grow weaker. */
        Unit far *other;
        Structure far *building;
        /* v1.07: a variable, v1.0 has the expression in both calls. */
        int amount = (unit->hitpoints >> 2) + 1;
        arrived = 0;
        other = Cell_Unit(tile);
        if (other) {
            if (!(KIND(other).traits & TRAIT_SONIC_PROOF))
                unit_damage(other, amount, 0);
        } else {
            building = Cell_Building(tile);
            if (building)
                structure_damage(building, amount, 0);
            else if (Terrain_Type(tile) == LANDSCAPE_WALL) {
                /* v1.07: new. Whether the wall falls is worked out as in
                 * explosion_start (explosn.c).
                 * DEFECT: nothing is done with the result, so a sonic
                 * blast still leaves every wall standing. */
                register int destroy = WALL_HEALTH <= amount;
                if (!destroy) {
                    unsigned chance = Cardinal_To_Fixed(WALL_HEALTH, amount);
                    destroy = (random_next() & 255) <= chance;
                }
            }
        }
        /* ORIGINAL: a weak one is to be drawn with the next image, but
         * the blast of a sonic tank (damage 65) has that from the start,
         * see projectile_create. */
        if (unit->hitpoints < (row->damage >> 1))
            unit->flags |= UNIT_FLAG_LARGE;
        unit->hitpoints--;
        if (unit->hitpoints == 0 || !unit->fire_delay) unit_remove(unit);
    } else {
        if (unit->type == UNIT_BULLET) {
            /* A bullet: does something stand in its way?
             * EXACT: the tile is worked out again, here and below. */
            register int ground = Terrain_Type(position_tile(next));
            if (ground == LANDSCAPE_WALL || ground == LANDSCAPE_STRUCTURE) {
                if (reference_kind(unit->origin) == REFERENCE_STRUCTURE) {
                    if ((map_records[position_tile(next)].flags &
                         TILE_HOUSE) == unit->owner)
                        ground = LANDSCAPE_SAND;
                }
            }
            if (ground == LANDSCAPE_WALL || ground == LANDSCAPE_STRUCTURE ||
                ground == LANDSCAPE_MOUNTAIN) {
                unit->position = next;
                explosion_start(
                    (row->explosion + unit->hitpoints / 10) &
                        EXPLOSION_IMPACT_MASK,
                    unit->position, unit->hitpoints, unit->origin);
                unit_remove(unit);
                return 1;
            }
        }

        /* Has the unit reached its destination, or gone past it? */
        arrived = (unit->remaining < distance || distance < 16);
        if (arrived) {
            if (row->traits & TRAIT_EXPLODES) {
                /* A shot hits: explosions by its type and strength. */
                if (!unit->fire_delay || unit->type == UNIT_AROCKET) {
                    if (unit->type == UNIT_DEATH_HAND) {
                        int x = position_x(next);
                        int y = position_y(next);
                        register int i;
                        for (i = 0; i < 17; i++)
                            explosion_start(
                                row->explosion,
                                position_make(x + blast_offsets[i].x,
                                              y + blast_offsets[i].y),
                                200, 0);
                    } else if (row->explosion != EXPLOSION_NONE) {
                        if ((row->traits & TRAIT_SAND_IMPACT) &&
                            map_records[position_tile(unit->position)]
                                    .index == 0 &&
                            Terrain_Type(position_tile(unit->position)) ==
                                LANDSCAPE_SAND)
                            explosion_start(EXPLOSION_SAND, next,
                                            unit->hitpoints, unit->origin);
                        else if (unit->type == UNIT_GROCKET)
                            deviation_area(row->explosion, next, 32);
                        else
                            explosion_start(
                                (row->explosion + unit->hitpoints / 20) &
                                    EXPLOSION_IMPACT_MASK,
                                next, unit->hitpoints, unit->origin);
                    }
                    unit_remove(unit);
                    return arrived;
                }
            } else if (row->traits & TRAIT_ON_GROUND) {
                /* A ground unit has finished its step onto a tile. */
                if (goal) next = goal;
                unit->trail[1] = unit->trail[0];
                unit->trail[0] = unit->position;
                unit->destination = 0;
                if ((unit->flags & UNIT_FLAG_WEARS) && !(random_next() & 3))
                    unit_damage(unit, 1, 0);
                /* A saboteur blows up at his target or at a wall. */
                if (unit->type == UNIT_SABOTEUR) {
                    if (unit->target_move != 0 &&
                        (int)position_distance(
                            unit->position,
                            reference_position(unit->target_move)) < 32) {
                        explosion_start(EXPLOSION_LARGE, next, 500, 0);
                        unit_free(unit);
                        return 1;
                    }
                    if (Terrain_Type(position_tile(next)) == LANDSCAPE_WALL) {
                        explosion_start(EXPLOSION_LARGE, next, 500, 0);
                        unit_free(unit);
                        return 1;
                    }
                }
                /* Stop, and go into a building that stands here. */
                unit_speed(unit, 0);
                if (reference_make(tile, REFERENCE_TILE) == unit->target_move)
                    unit->target_move = 0;
                {
                    Structure far *building;
                    /* EXACT: the assignment inside the test. */
                    if ((building = Cell_Building(tile)) != 0) {
                        unit->trail[0] = unit->trail[1] = 0;
                        unit_enter(unit, building);
                        return 1;
                    }
                }
                /* A spice bloom or a special bloom: opened below. */
                if (unit->type != UNIT_SANDWORM) {
                    if (map_records[tile].ground == (unsigned)bloom_image) {
                        map_records[selected_tile].ground =
                            ground_images[selected_tile] & GROUND_IMAGE_MASK;
                        spice = 1;
                    }
                    if (map_records[tile].ground ==
                        (unsigned)bloom_image + 1) {
                        map_records[selected_tile].ground =
                            ground_images[selected_tile] & GROUND_IMAGE_MASK;
                        special = 1;
                    }
                }
            }
        }
    }

    /* Come to the new place, and open the bloom. */
    unit->remaining = distance;
    unit->position = next;
    Unit_Mark(MARK_ENTER, unit);
    if (special) Open_Special_Bloom(tile, unit_house(unit));
    if (spice) Spice_Bloom(tile, unit_house(unit));
    return arrived;
}

/* [17BE:087D] Allocate and set up a unit.
 *
 *   slot      passed to unit_allocate; -1 takes a free one
 *   position  POSITION_NONE makes a unit that is not on the map yet
 *   returns   the unit, or null when no record is free or the place
 *             is taken
 *
 * A unit on the map starts with the default action of its type: slot
 * ACTION_SLOT_DEFAULT for the player, computer_action for the others.
 * A tracked unit gets UNIT_FLAG_WEARS by the chance of its house.
 *
 * DEFECT: unit_home sets the origin and returns whether there was one
 * before, which is 0 here. That 0 is stored as the origin, so a new unit
 * has none until unit_target or its script asks for one. */
Unit far *far unit_create(int slot, register int type, int owner,
                          Position position, register int heading)
{
    Unit far *unit;
    UnitType far *row = &unit_types[type];
    int permitted;
    unit = unit_allocate(slot, type, owner);
    if (unit) {
        unit->owner = owner;
        request_heading(unit, heading, 1, 0);
        request_heading(unit, heading, 1, 1);
        unit_speed(unit, 0);
        unit->hitpoints = row->hitpoints;
        unit->position = position;
        unit->origin = 0;
        unit->route[0] = -1;
        unit->destination = 0;
        if (position != POSITION_NONE) {
            unit->origin = unit_home(unit);
            unit->trail[0] = position;
            unit->trail[1] = position;
        }
        unit->fire_delay = 0;
        unit->blink = 0;
        unit->wobble = 0;
        unit->frame = 0;
        unit->frame_delay = 0;
        unit->target_move = 0;
        unit->load = 0;
        unit->link = -1;
        unit->queued = -1;
        unit->action = ACTION_GUARD;
        unit->remaining = 0x7fff;
        unit->delay = 0;
        script_state_initialize(&unit->script, &unit_script);
        unit->flags |= OBJECT_ALLOCATED;

        /* Is the place free? An aircraft needs none and starts flying. */
        if (row->movement == MOVEMENT_TRACKED &&
            random_next() < house_info[owner].wear)
            unit->flags |= UNIT_FLAG_WEARS;
        permitted = 1;
        if (row->movement != MOVEMENT_AIR) {
            if (position != POSITION_NONE) permitted = !unit_blocked(unit);
        } else
            unit_speed(unit, 255);
        if (position == POSITION_NONE) {
            unit->flags |= OBJECT_OFF_MAP;
            return unit;
        }
        /* Onto the map with its first action, or give it up. */
        if (permitted) {
            Unit_Mark(MARK_ENTER, unit);
            if (owner != player_house)
                unit_set_action(unit, row->computer_action);
            else
                unit_set_action(unit, row->actions[ACTION_SLOT_DEFAULT]);
        } else {
            unit_free(unit);
            unit = 0;
        }
    }
    return unit;
}

/* [17BE:0AF3] Take hit points from a unit. Only a TRAIT_NORMAL_UNIT
 * type and the sandworm lose any. Each hit also wears off foreign
 * control (unit_recover).
 *
 *   effects  nonzero: show a hit, the larger one from 25 points on
 *   returns  1 when the unit dies, else 0
 *
 * A unit that dies leaves its spice (a harvester, up to 3 tiles around),
 * is announced and gets ACTION_DIE. A computer unit in ambush that is hit
 * attacks, but not a harvester. A survivor below half strength changes: a
 * sandworm dies, a squad of infantry or troopers becomes a single soldier
 * or trooper at full strength and may retreat, a tracked or wheeled unit
 * smokes for a while.
 *
 * DEFECT: a unit of a computer house that is dying already (0 hit points)
 * and is hit again leaves its spice again, and a saboteur is announced
 * again.
 * ORIGINAL: the row lookup precedes the null test.
 * ORIGINAL: hit points, damage and the half strength comparison are
 * signed. */
int far unit_damage(Unit far *unit, register int damage, int effects)
{
    UnitType far *row;
    int alive = 0; /* v1.07: new */
    row = &KIND(unit);
    if (unit && (unit->flags & OBJECT_ALLOCATED) &&
        ((row->traits & TRAIT_NORMAL_UNIT) || unit->type == UNIT_SANDWORM)) {
        if (unit->hitpoints) alive = 1;
        if (unit->hitpoints >= damage)
            unit->hitpoints -= damage;
        else
            unit->hitpoints = 0;
        unit_recover(unit, 0);
        if (!unit->hitpoints) {
            /* It dies. */
            unit_deactivate(unit);
            if (unit->type == UNIT_HARVESTER)
                Create_Spice(position_tile(unit->position), unit->load >> 5);
            if (unit->type == UNIT_SABOTEUR)
                audio_voice_request(VOICE_SABOT_DESTROY);
            /* v1.07: only if it was alive before this hit, so that the loss
             * is announced once. */
            else if (!(row->flags & TYPE_NO_LOSS_MESSAGE) && alive)
                audio_voice_request(
                    unit_house(unit) == player_house || campaign_level > 3
                        ? unit_house(unit) + VOICE_HARK_UNIT_DESTROY
                        : VOICE_ENEMY_UNIT_DESTROY);
            unit_set_action(unit, ACTION_DIE);
            return 1;
        } else {
            /* It lives on. */
            if (effects)
                explosion_start(
                    damage < 25 ? EXPLOSION_HIT_LIGHT : EXPLOSION_HIT_HEAVY,
                    unit->position, 0, 0);
            if (unit_house(unit) != player_house &&
                unit->action == ACTION_AMBUSH && unit->type != UNIT_HARVESTER)
                unit_set_action(unit, ACTION_ATTACK);
            /* Below half strength. */
            if (unit->hitpoints < (row->hitpoints >> 1)) {
                if (unit->type == UNIT_SANDWORM)
                    unit_set_action(unit, ACTION_DIE);
                if (unit->type == UNIT_TROOPERS ||
                    unit->type == UNIT_INFANTRY) {
                    /* INFANTRY to SOLDIER, TROOPERS to TROOPER. */
                    unit->type += 2;
                    /* v1.07: the test for Fremen infantry that stood here,
                     * and never succeeded, is gone. */
                    row = &KIND(unit);
                    unit->hitpoints = row->hitpoints;
                    Unit_Mark(MARK_REDRAW, unit);
                    if ((random_next() & 255) <
                        house_info[unit->owner].susceptibility)
                        unit_set_action(unit, ACTION_RETREAT);
                }
                /* v1.07: a damaged harvester smokes too. */
                if (row->movement == MOVEMENT_HARVESTER ||
                    row->movement == MOVEMENT_TRACKED ||
                    row->movement == MOVEMENT_WHEELED) {
                    unit->flags |= UNIT_FLAG_SMOKING;
                    unit->frame = 0;
                    unit->frame_delay = 0;
                }
            }
        }
    }
    return 0;
}

/* [17BE:0DB3] Can the unit not stand where it is?
 *
 *   returns  nonzero when the ground has speed 0 for its movement
 *            class, another unit holds the tile (a tracked unit may
 *            share it with an enemy foot unit), or a building does.
 *            Sandworms and aircraft are blocked by ground only. */
int far unit_blocked(Unit far *unit)
{
    Unit far *other;
    UnitType far *row;
    register int tile;
    if (!unit) return 1;
    row = &KIND(unit);
    tile = position_tile(unit->position);
    /* EXACT: KIND(unit), not row. */
    if (landscapes[Terrain_Type(tile)].speed[KIND(unit).movement] == 0)
        return 1;
    if (unit->type == UNIT_SANDWORM || row->movement == MOVEMENT_AIR) return 0;
    other = Cell_Unit(tile);
    if (other && other != unit) {
        if (allied(unit_house(other), unit_house(unit)) ||
            row->movement != MOVEMENT_TRACKED ||
            KIND(other).movement != MOVEMENT_FOOT)
            return 1;
    }
    return Cell_Building(tile) != 0;
}

/* [17BE:0ECD] Make a unit the selected one; a null argument selects
 * none, and so does a unit that is not allocated or that the player has
 * not seen, unless debug_mode is set. Redraws the old and the new unit
 * and moves the panel to the fitting state. A unit of the player answers
 * and shows its hint. */
void far unit_select(Unit far *unit)
{
    if (unit == selected_unit) return;
    if (unit && !(unit->flags & OBJECT_ALLOCATED) && !debug_mode) unit = 0;
    if (unit && !(unit->seen & (1 << player_house)) && !debug_mode) unit = 0;
    if (selected_unit) Unit_Mark(MARK_REDRAW, selected_unit);
    if (unit) {
        if (unit_house(unit) == player_house) {
            audio_voice_play(KIND(unit).movement == MOVEMENT_FOOT
                                 ? VOC_REPORT1
                                 : VOC_REPORT2);
            hint_show(KIND(unit).hint_text, KIND(unit).icon);
        }
        if (selected_unit) {
            if (selected_unit != unit) unit_describe(unit);
            selected_unit = unit;
            panel_draw(1);
        } else {
            unit_describe(unit);
            selected_unit = unit;
            ui_state_transition(UI_MODE_UNIT);
        }
        Unit_Mark(MARK_REDRAW, selected_unit);
        selection_move(-1);
    } else {
        selected_unit = 0;
        ui_state_transition(UI_MODE_IDLE);
    }
}

/* [17BE:1071] Take a unit out of the game: forget it as a target,
 * deselect it, clear it from the map and free its record.
 *
 * OBJECT_ALLOCATED is set because reference_make, which unit_untarget
 * calls, gives 0 for a unit without it; UNIT_FLAG_LARGE makes Unit_Mark
 * give up the tile of the destination too. */
void far unit_remove(Unit far *unit)
{
    if (!unit) return;
    unit->flags |= OBJECT_ALLOCATED;
    unit_untarget(unit);
    if (unit == selected_unit) unit_select(NULL);
    unit->flags |= UNIT_FLAG_LARGE;
    Unit_Mark(MARK_CLEAR, unit);
    visibility_clear(unit, -1);
    script_state_initialize(&unit->script, &unit_script);
    unit_free(unit);
}

/* [17BE:1103] How much a unit wants to attack another unit: the sum
 * of the two priorities of the target's type, divided by the distance
 * in tiles and then one more (undivided at distance 0), at most 32000.
 *
 *   returns  0 for a target that is not allocated, not seen by the
 *            unit's house, allied, the unit itself, a projectile, a
 *            transport, an aircraft or outside the part of the map in
 *            use (In_Radar); also when the unit itself is outside it
 *            and within the weapon range of the target.
 *
 * v1.07: flags of the unit table decide instead of "a projectile, a
 * transport, an aircraft": every aircraft, transports too, can be the
 * target of a trooper or a launcher. */
unsigned far unit_priority(Unit far *unit, Unit far *target)
{
    UnitType far *row;
    UnitType far *attacker; /* v1.07: new */
    register unsigned score;
    register int distance;
    if (!unit || !target) return 0;
    if (!(target->flags & OBJECT_ALLOCATED)) return 0;
    if (!(target->seen & (1 << unit_house(unit)))) return 0;
    if (allied(unit_house(target), unit_house(unit))) return 0;
    if (target == unit) return 0;
    row = &KIND(target);
    attacker = &KIND(unit);
    /* v1.07: two flags in the unit table decide. v1.0 refused projectiles,
     * transports and every aircraft; now troopers and launchers aim at
     * aircraft, but not at one of the player over ground that the player
     * does not see. */
    if (!(row->flags & TYPE_MAY_BE_TARGET)) return 0;
    if (row->movement == MOVEMENT_AIR) {
        if (!(attacker->flags & TYPE_TARGETS_AIRCRAFT)) return 0;
        if (!Is_Mapped(position_tile(target->position)) &&
            target->owner == player_house)
            return 0;
    }
    if (!In_Radar(position_tile(target->position))) return 0;
    distance = position_tile_distance(unit->position, target->position);
    if (!In_Radar(position_tile(unit->position)) && row->range >= distance)
        return 0;
    score = row->target_priority + row->build_priority;
    if (distance) {
        score /= distance;
        score++;
    }
    return MINIMUM(32000, score);
}

/* [17BE:1262] The enemy unit that the unit most wants to attack
 * (unit_priority), or null.
 *
 *   policy  1: only units within the weapon range of the unit
 *           2: only units within twice that range of its origin
 *           0, 4: all units
 *
 * A unit without an origin gets the tile it stands on as origin. */
Unit far *far unit_target(Unit far *unit, int policy)
{
    Unit far *other;
    register int mode = policy, best = 0; /* EXACT */
    Unit far *result = 0;
    int score;
    Position origin;
    int range, considered;
    if (!unit) return 0;
    if (!unit->origin) {
        origin = unit->position;
        unit->origin = reference_make(position_tile(origin), REFERENCE_TILE);
    } else
        origin = reference_position(unit->origin);
    range = KIND(unit).range << 8;
    if (mode == 2) range <<= 1;
    considered = 0;
    for (other = unit_first(0, -1, -1); other; other = unit_next(0)) {
        if (allied(unit_house(other), unit_house(unit))) continue;
        if (!(other->seen & (1 << unit->owner))) continue;
        if (mode == 0 || mode == 4 ||
            (mode == 1 && (int)position_distance(unit->position,
                                                 other->position) <= range) ||
            (mode == 2 &&
             (int)position_distance(origin, other->position) <= range)) {
            considered++; /* EXACT: counted, never read */
            score = unit_priority(unit, other);
            if (score > best) {
                result = other;
                best = score;
            }
        }
    }
    if (!best) result = 0;
    return result;
}

/* [17BE:1420] What a target is worth to a sandworm: by movement class
 * 100 (foot), 1000 (tracked, harvester) or 5000 (wheeled), times four
 * when it has speed, a fire delay running or harvests, divided by the
 * distance in tiles. 0 when the target is not on sand or the player does
 * not see its tile (Is_Mapped).
 *
 * v1.07: a harvester that stands still is not worth four times as much
 * because it harvests, and a target nearer than 2 tiles counts double.
 * DEFECT: for a wheeled unit that moves or has fired that is 40000, less
 * than 0 in 16 bits, so prey_find passes over it when it is next to the
 * worm. */
int far prey_score(Unit far *actor, Unit far *target)
{
    UnitType far *row;
    register int score = 0, distance;
    if (!actor || !target) return 0;
    if (Is_Mapped(position_tile(target->position))) {
        row = &KIND(target);
        score = 0; /* EXACT: set again */
        if (landscapes[Terrain_Type(position_tile(target->position))].sand) {
            switch (row->movement) {
            case MOVEMENT_TRACKED:
            case MOVEMENT_HARVESTER: score = 1000; break;
            case MOVEMENT_FOOT: score = 100; break;
            case MOVEMENT_WHEELED: score = 5000; break;
            default: score = 0; break;
            }
            /* v1.07: v1.0 also tested for ACTION_HARVEST. */
            if (target->speed || target->fire_delay) score <<= 2;
            distance = position_tile_distance(actor->position,
                                              target->position);
            if (distance && score) score /= distance;
            if (distance < 2) score *= 2; /* v1.07: new */
        }
    }
    return score;
}

/* [17BE:152A] The best prey of all units (prey_score), or null.
 *
 * ORIGINAL: the last unit with the highest score wins, also at score
 * 0; a best score of 0 is then discarded. */
Unit far *far prey_find(Unit far *actor)
{
    PoolSearch cursor;
    Unit far *other;
    register int best = 0, score;
    Unit far *result = 0;
    for (other = unit_first(&cursor, -1, -1); other;
         other = unit_next(&cursor)) {
        score = prey_score(actor, other);
        if (score >= best) {
            result = other;
            best = score;
        }
    }
    if (!best) result = 0;
    return result;
}

/* [17BE:15B2] Start one step of ground movement in the direction the
 * unit faces, rounded to an eighth of a turn: set the speed from the
 * ground of the next tile (three quarters of it below half strength),
 * claim the tile (not for MOVEMENT_SLITHER) and make it the
 * destination. Each step also wears off foreign control by 10.
 *
 *   returns  0 when the next tile cannot be entered, else 1. A building
 *            that does not expect the unit cannot (step_cost gives -1).
 */
int far unit_begin_step(Unit far *unit)
{
    int tile;
    UnitType far *row;
    int terrain;
    Position next;
    register int angle, speed;
    if (!unit) return 0;
    row = &KIND(unit);
    angle = unit->facing[0].current;
    angle += 16; /* EXACT: two statements */
    angle &= 224;
    request_heading(unit, angle, 1, 0);
    request_heading(unit, angle, 0, 1);
    next = Get_Adjacent_Coord(unit->position, angle);
    tile = position_tile(next);
    unit->remaining = 32767;
    /* `speed` holds the cost of the step first. */
    speed = step_cost(unit, tile, angle >> 5);
    if (speed > 255 || speed == -1) return 0;
    terrain = Terrain_Type(tile);
    if (terrain == LANDSCAPE_STRUCTURE) terrain = LANDSCAPE_SLAB;
    speed = landscapes[terrain].speed[row->movement];
    if (unit->type == UNIT_SABOTEUR && terrain == LANDSCAPE_WALL) speed = 255;
    unit->flags &= ~UNIT_FLAG_WOBBLING;
    if (landscapes[terrain].wobble) unit->flags |= UNIT_FLAG_WOBBLING;
    if ((row->hitpoints >> 1) > unit->hitpoints &&
        row->movement != MOVEMENT_AIR)
        speed -= speed >> 2;
    unit_speed(unit, speed);
    /* Enter the unit on the next tile now, so that no other takes it. */
    if (row->movement != MOVEMENT_SLITHER) {
        Position old = unit->position;
        unit->position = next;
        Unit_Mark(MARK_ENTER, unit);
        unit->position = old;
    }
    unit->destination = next;
    unit_recover(unit, 10);
    return 1;
}

/* [17BE:178F] Try to bring a unit under foreign control: its
 * deviation counter is set to 120, it gets the default action of its
 * type, and it is forgotten as a target and by its team
 * (unit_untarget). It keeps its own target and goal. unit_update_all
 * takes 1 from the counter every 60 ticks.
 *
 *   chance   threshold for one 8-bit draw; 0 takes the susceptibility
 *            value of the owner's house. A unit of a computer house
 *            gets seven eighths of it.
 *   returns  1 on success, 0 for a type that is not a normal unit or
 *            cannot be deviated, and for a unit already deviated */
int far deviate(Unit far *unit, register unsigned chance)
{
    UnitType far *row;
    if (!unit) return 0;
    row = &KIND(unit);
    if (!(row->traits & TRAIT_NORMAL_UNIT)) return 0;
    if (unit->deviation || (row->traits & TRAIT_NO_DEVIATION)) return 0;
    if (!chance) chance = house_info[unit->owner].susceptibility;
    if (unit->owner != player_house) chance -= chance >> 3;
    if ((random_next() & 255) < chance) {
        unit->deviation = 120;
        Unit_Mark(MARK_REDRAW, unit);
        if (player_house == HOUSE_ORDOS)
            unit_set_action(unit, row->actions[ACTION_SLOT_DEFAULT]);
        else
            unit_set_action(unit, row->computer_action);
        unit_untarget(unit);
        return 1;
    }
    return 0;
}

/* [17BE:1875] Wear off foreign control. A unit that is its own
 * again is redrawn, gets the default action of its type and is forgotten
 * as a target and by its team (unit_untarget).
 *
 *   amount   taken from the counter; 0 takes the susceptibility value of
 *            the owner's house
 *   returns  1 when the unit is its own again, else 0
 *
 * ORIGINAL: its own target and goal stay: unit_set_target and
 * unit_set_goal do nothing when the reference is 0. */
int far unit_recover(Unit far *unit, int amount)
{
    UnitType far *row;
    if (!unit) return 0;
    if (!unit->deviation) return 0;
    if (!amount) amount = house_info[unit->owner].susceptibility;
    /* EXACT: the row is looked up for the test and again after it. */
    if (!(KIND(unit).traits & TRAIT_NORMAL_UNIT)) return 0;
    row = &KIND(unit);
    if (unit->deviation <= amount) {
        unit->deviation = 0;
        unit->flags |= UNIT_FLAG_LARGE;
        Unit_Mark(MARK_REDRAW, unit);
        unit->flags &= ~UNIT_FLAG_LARGE;
        if (unit->owner == player_house)
            unit_set_action(unit, row->actions[ACTION_SLOT_DEFAULT]);
        else
            unit_set_action(unit, row->computer_action);
        unit_untarget(unit);
        unit_set_target(unit, 0);
        unit_set_goal(unit, 0);
        return 1;
    }
    unit->deviation -= amount;
    return 0;
}

/* [17BE:199C] Give a unit an attack target. A tile reference becomes
 * the unit or building that stands on the tile; a reference to the
 * unit itself becomes its own tile. A type without TYPE_TURRET also
 * moves there, and its route is dropped. */
void far unit_set_target(Unit far *unit, unsigned value)
{
    Unit far *other;
    Structure far *building;
    register unsigned target = value; /* EXACT */
    register int tile;
    if (!reference_valid(target) || !unit) return;
    if (unit->target_attack == target) return;
    if (reference_kind(target) == REFERENCE_TILE) {
        tile = reference_index(target);
        other = Cell_Unit(tile);
        if (other)
            target = reference_make(other->index, REFERENCE_UNIT);
        else {
            building = Cell_Building(tile);
            if (building)
                target = reference_make(building->index, REFERENCE_STRUCTURE);
        }
    }
    if (reference_make(unit->index, REFERENCE_UNIT) == target)
        target = reference_make(position_tile(unit->position), REFERENCE_TILE);
    unit->target_attack = target;
    if (!(KIND(unit).flags & TYPE_TURRET)) {
        unit->target_move = target;
        unit->route[0] = -1;
    }
}

/* [17BE:1A9E] Give a unit a movement target and drop its route. A
 * tile reference becomes the unit or building on the tile. A building
 * of the unit's house that the unit may enter (any building of that
 * house for an aircraft) is also paired with the unit. */
void far unit_set_goal(Unit far *unit, unsigned value)
{
    Unit far *other;
    Structure far *building;
    register unsigned goal = value; /* EXACT */
    register int tile;
    if (!unit || !reference_valid(goal)) return;
    if (unit->target_move == goal) return;
    if (reference_kind(goal) == REFERENCE_TILE) {
        tile = reference_index(goal);
        other = Cell_Unit(tile);
        if (other) {
            if (other != unit)
                goal = reference_make(other->index, REFERENCE_UNIT);
        } else {
            building = Cell_Building(tile);
            if (building)
                goal = reference_make(building->index, REFERENCE_STRUCTURE);
        }
    }
    building = reference_structure(goal);
    if (building && building->owner == unit_house(unit) &&
        (unit_access(unit, building) == 1 ||
         KIND(unit).movement == MOVEMENT_AIR))
        object_pair(reference_make(unit->index, REFERENCE_UNIT),
                    reference_make(building->index, REFERENCE_STRUCTURE));
    unit->target_move = goal;
    unit->route[0] = -1;
}

/* [17BE:1BE7] Click on one of the four action buttons of the selected
 * unit (widget ids 8..11). An action that needs a map click changes
 * the panel mode; the others start at once. A unit of another house,
 * except a harvester, is offered other_orders.
 *
 * Each click also takes 5 from the counter of foreign control. If the
 * unit is its own again by that, the order is dropped.
 *
 *   returns  always 1 */
int far unit_action_button(Widget far *button)
{
    int far *actions;
    char far *found;
    register int action = button->id - 8U;
    register int previous;

    /* The order the button stands for. */
    actions = KIND(selected_unit).actions;
    if (unit_house(selected_unit) != player_house &&
        selected_unit->type != UNIT_HARVESTER)
        actions = other_orders;
    action = actions[action];
    previous = selected_unit->queued;
    if (previous == -1) previous = selected_unit->action;

    /* Under foreign control the click may set the unit free. */
    if (selected_unit->deviation) {
        unit_recover(selected_unit, 5);
        if (!selected_unit->deviation) {
            ui_widget_deselect(button, 0);
            return 1;
        }
    }

    /* Wait for a click on the map, or start the action now. */
    ui_widget_select(button, 0);
    if (action_types[action].mode != ui_mode) {
        order_unit = selected_unit;
        order_action = action;
        ui_state_transition(action_types[action].mode);
    } else {
        object_unpair((Object far *)selected_unit);
        selected_unit->target_attack = 0;
        selected_unit->target_move = 0;
        selected_unit->route[0] = -1;
        unit_set_action(selected_unit, action);
        if (KIND(selected_unit).movement == MOVEMENT_FOOT)
            audio_voice_play(action_types[action].voice);
        if (previous != action) {
            /* DEFECT: the search scans four bytes although the table
             * holds words; the byte offset found, plus 8, is taken as
             * the number of the button to release. Only the two
             * offsets are subtracted. original-defects-notes.txt. */
            found = memchr(actions, previous, 4);
            if (found) {
                button = ui_widget_find(player_ui_list,
                                        (unsigned)found - (unsigned)actions +
                                            PANEL_BUTTON_ORDER);
                ui_widget_deselect(button, 0);
            }
        }
    }
    return 1;
}

/* [17BE:1DCF] Ask the body or the turret of a unit to turn.
 *
 *   angle   the facing wanted, 0..255
 *   snap    nonzero: turn at once; else at the turn rate of the type,
 *           the shorter way round
 *   turret  0 the body, nonzero the turret */
void far request_heading(Unit far *unit, int angle, int snap, int turret)
{
    Facing far *facing;
    register int difference;
    if (!unit) return;
    facing = &unit->facing[0];
    if (turret) facing = &unit->facing[1];
    facing->speed = 0;
    facing->target = angle;
    if (snap)
        facing->current = angle;
    else if (facing->current != angle) {
        facing->speed = unit_types[unit->type].turn_rate << 2;
        difference = angle - facing->current;
        if ((difference > -128 && difference < 0) || difference > 128)
            facing->speed = -facing->speed;
    }
}

/* [17BE:1E8B] One turning round: advance the body (level 0) or the
 * turret of a unit by its turning speed, and redraw the unit when the
 * visible direction (of 8 or of 16) changes.
 *
 *   returns  always a null far value */
void far *far unit_turn(Unit far *unit, int level)
{
    int target;
    int current;
    int next;
    Facing far *facing;
    register int difference;
    register int speed;

    if (level == 0)
        facing = &unit->facing[0];
    else
        facing = &unit->facing[1];
    speed = facing->speed;
    if (speed == 0) return 0;
    target = facing->target;
    current = facing->current;
    difference = target - current;
    if (difference > 128) difference -= 256;
    if (difference < -128) difference += 256;
    difference = MAGNITUDE(difference);
    next = current + speed;
    if (MAGNITUDE(speed) >= difference) {
        facing->speed = 0;
        next = target;
    }
    facing->current = next;
    if (Facing_To_16(next) != Facing_To_16(current) ||
        Facing_To_8(next) != Facing_To_8(current))
        Unit_Mark(MARK_REDRAW, unit);
    return 0;
}

/* [17BE:1F82] Set the speed of a unit.
 *
 *   requested  0..255, a share of the speed of the type; 0 or more
 *              than 255 stops the unit
 *
 * The result is scaled by the game speed and kept in two members for
 * unit_move_tick: speed, the length of a step in 1/16 tile, and fraction,
 * how many steps are made in 256 movement rounds. Below 16 the step is
 * 1 and the fraction is 16 times the result; from 16 on the step is a
 * sixteenth of the result and the fraction 255. A harvester slows down
 * with its load.
 *
 * ORIGINAL: from 16 on the rest of the division is lost, so all results
 * from 16 to 31 give the same speed.
 * ORIGINAL: the game speed counts a second time in unit_move_tick. */
void far unit_speed(Unit far *unit, unsigned requested)
{
    unsigned fraction = 0;
    unit->speed = 0;
    unit->phase = 0;
    unit->fraction = 0;
    if (unit->type == UNIT_HARVESTER)
        requested = Fixed_To_Cardinal(requested, 255 - unit->load);
    if (requested && requested < 256) {
        unit->pace = requested;
        requested = Fixed_To_Cardinal(unit_types[unit->type].speed, requested);
        requested = speed_scale(requested, 1, 255, 1);
        fraction = requested << 4;
        requested >>= 4;
        if (requested)
            fraction = 255;
        else
            requested = 1;
        unit->speed = requested;
        unit->fraction = fraction;
    } else
        unit->pace = 0;
}

/* [17BE:206A] One movement round, every 3 ticks: add the fraction of the
 * unit, scaled by the game speed, to its phase and, when the byte
 * overflows, move by speed * 16 position units, at most the distance
 * left plus 16.
 *
 *   returns  always zero */
long far unit_move_tick(Unit far *unit)
{
    int phase;
    unsigned range;
    register unsigned step;
    register int fraction;

    step = unit->speed;
    if (!step) return 0;
    phase = unit->phase;
    fraction = unit->fraction;
    fraction = speed_scale(fraction, 1, 255, 1);
    phase += fraction;
    if (phase & 0xff00) {
        phase &= 0xff;
        step <<= 4;
        range = position_distance(unit->position, unit->destination) + 16;
        if (range < step) step = range;
        unit_move(unit, step);
    }
    unit->phase = phase;
    return 0;
}

/* [17BE:2116] Make sure a house has a harvester: if it has none, ask
 * for one at its first refinery.
 *
 * v1.07: a harvester inside a building or a carryall is found through the
 * link. One in a heavy factory does not count: it is still being built.
 * v1.0 counted every harvester off the map, those in work too.
 *
 *   returns  1 when the house has a harvester or a refinery, else 0 */
int far harvester_ensure(register int owner)
{
    Unit far *harvester;
    Unit far *carrier; /* v1.07: new */
    Structure far *refinery;

    /* v1.07: these two loops are new; `refinery` is any building here. */
    for (refinery = structure_first(0, owner, -1); refinery;
         refinery = structure_next(0)) {
        if (refinery->type != STRUCTURE_HEAVY_FACTORY) {
            harvester = linked_unit((Object far *)refinery);
            if (harvester && harvester->type == UNIT_HARVESTER) return 1;
        }
    }
    for (carrier = unit_first(0, owner, UNIT_CARRYALL); carrier;
         carrier = unit_next(0)) {
        harvester = linked_unit((Object far *)carrier);
        if (harvester && harvester->type == UNIT_HARVESTER) return 1;
    }
    if (unit_exists(owner, UNIT_HARVESTER)) return 1;
    /* EXACT: the assignment inside the test. */
    if ((refinery = structure_first(0, owner, STRUCTURE_REFINERY)) != 0) {
        harvester =
            unit_deliver(owner, UNIT_HARVESTER,
                         reference_make(refinery->index, REFERENCE_STRUCTURE));
        /* ORIGINAL: success is reported even when no harvester
         * could be made. */
        if (harvester && owner == player_house)
            message_bar_update(text_string(STR_HARVESTER_IS_HEADING_TO), 0);
        return 1;
    }
    return 0;
}

/* [17BE:21B3] Bring a new unit in from the map edge. An aircraft
 * arrives itself. A ground unit is made off the map as the load of a
 * new carryall, and the carryall gets the destination.
 *
 *   destination  a reference, or 0 for none
 *   returns      the new unit (not the carryall), or null
 *
 * A harvester that cannot be made is noted in the house record, once.
 * UNIT_FLAG_NOT_BUILT is set on a delivered aircraft, and on the carryall
 * of a house allied with the player. */
Unit far *far unit_deliver(register int owner, int type, unsigned destination)
{
    Unit far *unit, far *carrier;
    Position start;
    int angle;
    House far *record;

    start = tile_center(Calculated_Cell(random_next() & 3, owner));
    record = house_get(owner);
    /* Head for the middle of the map, tile 32,32. */
    angle = position_heading(start, 0x20002000UL);
    if (unit_types[type].movement == MOVEMENT_AIR) {
        /* It flies in by itself. checks_suspended: also above the limit
         * of units of the house, here and below. */
        checks_suspended++;
        unit = unit_create(-1, type, owner, start, angle);
        checks_suspended--;
        if (unit) {
            unit->flags |= UNIT_FLAG_NOT_BUILT;
            if (destination) unit_set_goal(unit, destination);
            return unit;
        }
    } else {
        /* First the carryall, then its load. */
        checks_suspended++;
        carrier = unit_create(-1, UNIT_CARRYALL, owner, start, angle);
        checks_suspended--;
        if (carrier) {
            /* v1.07: also if the house has a carryall. The new one is on
             * the map and counts, so in effect every one gets the flag and
             * flies off after the delivery; in v1.0 a hostile house kept
             * it. */
            if (allied(owner, player_house) ||
                unit_exists(owner, UNIT_CARRYALL))
                carrier->flags |= UNIT_FLAG_NOT_BUILT;
            checks_suspended++;
            unit = unit_create(-1, type, owner, POSITION_NONE, 0);
            checks_suspended--;
            if (unit) {
                carrier->flags |= UNIT_FLAG_LOADED;
                carrier->link = unit->index;
                if (type == UNIT_HARVESTER) unit->load = 1;
                if (destination) unit_set_goal(carrier, destination);
                return unit;
            } else {
                unit_remove(carrier);
                if (type == UNIT_HARVESTER && !record->harvesters)
                    record->harvesters++;
            }
        } else {
            if (type == UNIT_HARVESTER && !record->harvesters)
                record->harvesters++;
        }
    }
    return 0;
}

/* [17BE:2376] Fire a projectile.
 *
 *   origin   where it starts
 *   kind     its unit type
 *   damage   becomes the hit points of the shot
 *   target   a reference; nothing is fired at an invalid one
 *   returns  the shot, or null
 *
 * Rockets (UNIT_DEATH_HAND to UNIT_MINIROCKET) fly to the target, or
 * near it for a TRAIT_SCATTERS type, and live twice as long against an
 * aircraft (fire_delay holds the life time). A bullet and a sonic blast
 * start 32 units along heading 0 and 128 units toward the target from
 * the origin.
 *
 * Every shot but a UNIT_DEATH_HAND uncovers the map 2 tiles around its
 * start for the player, whoever fired.
 *
 * ORIGINAL: the two tests of Unit.seen are always true. visibility_add
 * (level.c) passes over shots, so no house ever sees one. */
Unit far *far projectile_create(Position origin, int kind, int house,
                                int damage, unsigned target)
{
    Unit far *shot;
    Unit far *victim;
    UnitType far *row;
    int heading;
    Position goal;
    Position start;
    register int type = kind; /* EXACT */
    register int spread;

    shot = 0; /* EXACT: not in the declaration */
    row = &unit_types[type];
    goal = reference_position(target);
    if (reference_valid(target)) {
        switch (type) {
        case UNIT_DEATH_HAND:
        case UNIT_ROCKET:
        case UNIT_AROCKET:
        case UNIT_GROCKET:
        case UNIT_MINIROCKET:
            /* Rockets: unit_update_all steers them in flight. */
            heading = position_heading(origin, goal);
            shot = unit_create(-1, type, house, origin, heading);
            if (shot) {
                audio_effect_play(row->fire_sound, origin);
                shot->target_attack = target;
                shot->hitpoints = damage;
                shot->destination = goal;
                if (row->traits & TRAIT_SCATTERS) {
                    /* How far it may miss, in 1/16 tile: 8 and as many
                     * as the target is tiles away; one time in 16 it is
                     * 8 to 263. */
                    if (random_next() & 15) {
                        spread = position_distance(origin, goal);
                        spread = spread >> 8; /* EXACT: not >>= */
                    } else
                        spread = random_next() & 255;
                    spread += 8;
                    shot->destination = random_move(goal, spread, 0);
                }
                /* The time of flight. */
                shot->fire_delay = row->range;
                victim = reference_unit(target);
                if (victim && KIND(victim).movement == MOVEMENT_AIR)
                    shot->fire_delay <<= 1;
                if (type != UNIT_DEATH_HAND &&
                    !(shot->seen & (1 << player_house)))
                    Sight_From(shot->position, 2);
            }
            break;
        case UNIT_BULLET:
        case UNIT_SONIC_BLAST:
            /* These go straight on. They start half a tile ahead of a
             * point a little above `origin`. */
            heading = position_heading(origin, goal);
            start = move_heading(origin, 0, 32);
            start = move_heading(start, heading, 128);
            shot = unit_create(-1, type, house, start, heading);
            if (shot) {
                if (type == UNIT_SONIC_BLAST) shot->fire_delay = row->range;
                shot->destination = goal;
                shot->hitpoints = damage;
                /* A strong shot is drawn with the next image. */
                if (damage > 15) shot->flags |= UNIT_FLAG_LARGE;
                if (!(shot->seen & (1 << player_house)))
                    Sight_From(shot->position, 2);
            }
            break;
        default: break; /* EXACT */
        }
    }
    return shot;
}

/* [DS:59C2] The tile itself and its eight neighbours, as distances
 * in tile numbers; used by pick_tile. */
int pick_offsets[9] = {0, -1, 1, -64, 64, -65, -63, 65, 63};

/* [17BE:2620] Show the name of a unit in the message bar: house and
 * type (a sandworm: the type only), for a harvester also what it does and
 * how full it is. */
void far unit_describe(Unit far *unit)
{
    const char far *owner;
    UnitType far *row;
    int message;
    if (!unit) return;
    row = &KIND(unit);
    owner = house_info[unit_house(unit)].name;
    if (unit->type == UNIT_SANDWORM)
        sprintf(text_buffer, "%s", text_string(row->label_text));
    else if (language == 1) /* v1.07: new, French: the type first */
        sprintf(text_buffer, "%s %s", text_string(row->label_text), owner);
    else
        sprintf(text_buffer, "%s %s", owner, text_string(row->label_text));
    switch (unit->type) {
    case UNIT_HARVESTER:
        message = STR_IS_PERCENT_FULL;
        /* v1.07: a full harvester is not "harvesting" any more. */
        if (unit->action == ACTION_HARVEST && unit->load < 100) {
            switch (Terrain_Type(position_tile(unit->position))) {
            case LANDSCAPE_SPICE:
            case LANDSCAPE_THICK_SPICE:
                message = STR_IS_PERCENT_FULL_HARVESTING;
                break;
            default: break; /* EXACT */
            }
        }
        if (unit->action == ACTION_MOVE &&
            reference_structure(unit->target_move))
            message = STR_IS_PERCENT_FULL_AND_HEADING;
        else if (object_has_partner((Object far *)unit))
            message = STR_IS_PERCENT_FULL_AWAITING;
        /* The texts of an empty harvester, 125 to 128, follow the four
         * above in the same order. */
        sprintf(text_buffer + strlen(text_buffer),
                text_string(message + (!unit->load ? 4 : 0)), unit->load);
        break;
    default: break; /* EXACT */
    }
    strcat(text_buffer, ".");
    message_bar_update(text_buffer, 2);
}

/* [17BE:27A9] Put a stored unit back on the map, without a target and
 * with its first action: computer_action for a computer house and for
 * every harvester and saboteur, else the default action of its type.
 *
 *   returns  1; 0 when the place is taken, and the unit stays stored */
int far place_unit(Unit far *unit, Position position)
{
    UnitType far *row;
    if (!unit) return 0;
    row = &KIND(unit);
    unit->flags &= ~OBJECT_OFF_MAP;
    unit->position = position_center(position);
    if (!unit->origin) unit_home(unit);
    unit->script.variables[VAR_LINK] = 0;
    if (!unit_blocked(unit)) {
        unit->destination = 0;
        unit->target_move = 0;
        unit->target_attack = 0;
        /* On an uncovered tile the player sees it as a new unit. */
        if (map_records[position_tile(position)].flags & TILE_UNVEILED) {
            unit->seen &= ~(1 << unit->owner);
            visibility_add(unit, player_house);
        }
        if (unit->owner != player_house || unit->type == UNIT_HARVESTER ||
            unit->type == UNIT_SABOTEUR)
            unit_set_action(unit, row->computer_action);
        else
            unit_set_action(unit, row->actions[ACTION_SLOT_DEFAULT]);
        unit->frame = 0;
        Unit_Mark(MARK_ENTER, unit);
        return 1;
    }
    unit->flags |= OBJECT_OFF_MAP;
    return 0;
}

/* [17BE:28FB] Take a unit off the map without removing it from the pool.
 * Its script stops, it is forgotten as a target and leaves its team
 * (unit_untarget), and no house sees it any more. */
void far unit_store(Unit far *unit)
{
    if (!unit) return;
    unit->flags |= UNIT_FLAG_LARGE;
    Unit_Mark(MARK_CLEAR, unit);
    unit->flags &= ~UNIT_FLAG_LARGE;
    script_state_initialize(&unit->script, &unit_script);
    unit_untarget(unit);
    unit->flags |= OBJECT_OFF_MAP;
    visibility_clear(unit, player_house);
}

/* [17BE:2969] Uncover the map around a unit of the player or of an
 * ally, by the sight radius of its type. v1.07: only if it is on the
 * map. */
void far unit_reveal(Unit far *unit)
{
    int radius;
    UnitType far *row;
    if (!unit) return;
    /* v1.07: the first two tests are new. */
    if (!(unit->flags & OBJECT_OFF_MAP) && unit->position != POSITION_NONE &&
        unit->position && allied(unit_house(unit), player_house)) {
        row = &KIND(unit);
        if (row->sight) {
            radius = row->sight; /* EXACT: through a local */
            Sight_From(unit->position, radius);
        }
    }
}

/* [17BE:29E9] Find a unit of a type and house that has no link and no
 * movement target, and send it to a target.
 *
 *   target   a reference; it becomes the partner of the unit found, but
 *            not the other way round: the caller does that
 *   create   nonzero: a missing carryall is made at position 0, the
 *            top left corner, with UNIT_FLAG_NOT_BUILT
 *   returns  the unit, or null */
Unit far *far find_carrier(int kind, int house, unsigned target, int create)
{
    Unit far *candidate;
    Unit far *selected;
    register int type = kind;   /* EXACT */
    register int owner = house; /* EXACT */

    selected = 0;
    for (candidate = unit_first(0, owner, type); candidate;
         candidate = unit_next(0)) {
        if (candidate->link == -1 && !candidate->target_move) {
            selected = candidate;
            break;
        }
    }
    if (create && !selected && type == UNIT_CARRYALL) {
        checks_suspended++;
        selected = unit_create(-1, type, owner, 0, 96);
        checks_suspended--;
        if (selected) selected->flags |= UNIT_FLAG_NOT_BUILT;
    }
    if (selected) {
        selected->target_move = target;
        object_set_partner((Object far *)selected, target);
    }
    return selected;
}

/* [17BE:2AC9] A unit arrives at a building. A unit that is not
 * allocated is removed. An allied building takes the unit in (it
 * becomes the head of the building's chain of links); a repair bay
 * also starts the repair. In another building a saboteur blows up;
 * any other unit captures a building below a quarter of its strength
 * and damages one above it, by twice its own hit points but at most half
 * of those of the building, and is used up. */
void far unit_enter(Unit far *unit, Structure far *building)
{
    StructureType far *info;
    register unsigned amount;
    if (!unit || !building) return;
    if (unit == selected_unit) unit_select(NULL);
    info = &structure_types[building->type];
    /* v1.07: also when the building has no hit points left. */
    if (!(unit->flags & OBJECT_ALLOCATED) || !building->hitpoints) {
        unit_remove(unit);
        return;
    }
    unit->seen |= building->seen;
    unit_store(unit);
    if (allied(building->owner, unit_house(unit))) {
        /* A building of its own side. */
        structure_set_state(building, info->flags & TYPE_SHOWS_PARTNER
                                          ? STRUCTURE_STATE_READY
                                          : STRUCTURE_STATE_BUSY);
        if (building->type == STRUCTURE_REPAIR) {
            UnitType far *row = &KIND(unit);
            register unsigned work;
            /* The time of the repair: a quarter of the build time, by the
             * share of hit points lost. The unit is whole at once. */
            work = Cardinal_To_Fixed(row->hitpoints,
                                     row->hitpoints - unit->hitpoints);
            /* EXACT: KIND(unit) twice below, not row. */
            work = Fixed_To_Cardinal(KIND(unit).build_time << 6, work);
            building->countdown = MAXIMUM(work, 1);
            unit->hitpoints = KIND(unit).hitpoints;
            unit->flags &= ~UNIT_FLAG_SMOKING;
            unit->frame = 0;
        }
        unit->link = building->link;
        building->link = unit->index;
    } else {
        /* A building of an enemy. */
        if (unit->type == UNIT_SABOTEUR) {
            structure_damage(building, 500, 1);
            unit_free(unit);
            return;
        }
        if (building->hitpoints < (info->hitpoints >> 2)) {
            /* Captured: it changes its owner with what is inside. */
            Unit far *occupant;
            register int owner = building->owner;
            building->owner = unit_house(unit);
            house_get(owner)->structures = structure_mask(owner);
            house_get(unit->owner)->structures = structure_mask(unit->owner);
            if (building->link != -1) {
                /* DEFECT: the link of a construction yard is the number
                 * of a structure, not of a unit. The unit that happens
                 * to have the number changes sides. */
                occupant = unit_get(building->link);
                if (occupant) occupant->owner = unit_house(unit);
            }
            structure_power(building->owner);
            structure_stamp(building);
        } else {
            amount = building->hitpoints >> 1;
            amount = MINIMUM(unit->hitpoints << 1, amount);
            structure_damage(building, amount, 1);
        }
        object_unpair((Object far *)building);
        unit_free(unit);
    }
}

/* [17BE:2DC8] The tile a map click selects: the tile itself for a
 * building or a spice bloom, or in UI_MODE_PLACE; else the tile of the
 * first unit found on it or on a neighbour.
 *
 * ORIGINAL: the neighbours are taken in table order without a test
 * for the map edge, and the result is the tile of the position of the
 * unit found, not the tile tested. */
int far pick_tile(int index)
{
    Unit far *unit;
    register int tile = index; /* EXACT */
    register int i;

    if (ui_mode == UI_MODE_PLACE) return tile;
    if (Cell_Building(tile)) return tile;
    if (Terrain_Type(tile) == LANDSCAPE_BLOOM) return tile;
    for (i = 0; i < 9; i++) {
        unit = Cell_Unit(tile + pick_offsets[i]);
        if (unit) return position_tile(unit->position);
    }
    return tile;
}

/* [17BE:2E3E] May a unit enter a building?
 *
 *   returns  0 no, 1 yes, 2 yes and the two are set on each other: the
 *            building expects the unit, or an enemy building is the
 *            movement target of the unit
 *
 * A building of its own house takes the unit types of its `enters`
 * mask: 2 when it is paired with the unit, 1 when its link is free. A
 * building of another house, an ally too, takes a saboteur that is aimed
 * at it, and foot units if it has TYPE_CAPTURABLE. */
int far unit_access(Unit far *unit, Structure far *building)
{
    StructureType far *info;
    UnitType far *row;
    unsigned self, place;

    if (!unit || !building) return 0;
    info = &structure_types[building->type];
    row = &KIND(unit);
    self = reference_make(unit->index, REFERENCE_UNIT);
    place = reference_make(building->index, REFERENCE_STRUCTURE);
    if (unit_house(unit) != building->owner) {
        if (unit->type == UNIT_SABOTEUR && unit->target_move == place)
            return 2;
        if (row->movement == MOVEMENT_FOOT &&
            (info->flags & TYPE_CAPTURABLE)) {
            /* EXACT: made again, not `place`. */
            if (reference_make(building->index, REFERENCE_STRUCTURE) ==
                unit->target_move)
                return 2;
            else /* EXACT */
                return 1;
        }
    } else {
        if (info->enters & (1UL << unit->type)) {
            if (object_partner((Object far *)building) == self)
                return 2;
            else if (building->link == -1)
                return 1;
        }
    }
    return 0;
}

/* [17BE:2F70] Cost of a step onto a tile, for the path search and for
 * unit_begin_step.
 *
 *   direction  0..7; an odd one is diagonal. path_price (unitscr.c), which
 *              asks for the path search, passes it times 32, so there
 *              no step counts as diagonal
 *   returns    0 for a saboteur at its target unit; 256 when the tile
 *              is closed; minus the result of unit_access (-1 or -2) for
 *              a building that can be entered; else 255 minus the speed
 *              of the ground, less 3/8 for a diagonal step
 *
 * A tile with an enemy on foot is open to tracked units and to
 * harvesters.
 *
 * ORIGINAL: a diagonal step costs less than a straight one, though it is
 * longer. */
int far step_cost(Unit far *unit, register int tile, int direction)
{
    Structure far *building;
    Unit far *other;
    UnitType far *row;
    int terrain;
    register int cost;

    if (!unit) return 0;
    row = &KIND(unit);
    if (!In_Radar(tile) && row->movement != MOVEMENT_AIR) return 256;
    other = Cell_Unit(tile);
    if (other && other != unit && unit->type != UNIT_SANDWORM) {
        if (unit->type == UNIT_SABOTEUR &&
            reference_make(other->index, REFERENCE_UNIT) == unit->target_move)
            return 0;
        if (allied(unit_house(other), unit_house(unit)) ||
            KIND(other).movement != MOVEMENT_FOOT ||
            (row->movement != MOVEMENT_TRACKED &&
             row->movement != MOVEMENT_HARVESTER))
            return 256;
    }
    building = Cell_Building(tile);
    if (building) {
        cost = unit_access(unit, building);
        if (cost)
            return -cost;
        else
            return 256;
    }
    terrain = Terrain_Type(tile);
    cost = landscapes[terrain].speed[row->movement];
    /* v1.07: only for a wall of an enemy, not of an ally or his own. */
    if (unit->type == UNIT_SABOTEUR && terrain == LANDSCAPE_WALL &&
        !allied(map_records[tile].flags & TILE_HOUSE, unit->owner))
        cost = 255;
    if (cost) {
        cost ^= 255;
        if (direction & 1) cost -= (cost >> 2) + (cost >> 3);
    } else
        cost = 256;
    return cost;
}

/* [17BE:3112] Set the origin of a unit: for a harvester the nearest
 * refinery of its house, for the others the tile it stands on. Refineries
 * in STRUCTURE_STATE_BUSY (1, a unit is on its way there) go before all
 * others. Without a refinery the origin stays as it is.
 *
 *   returns  1 when it had an origin before, else 0 */
int far unit_home(Unit far *unit)
{
    int previous;
    Structure far *current, far *best;
    register int nearest, distance;
    previous = unit->origin != 0;
    if (unit->type == UNIT_HARVESTER) {
        best = 0;
        nearest = 0;
        /* The nearest busy one. */
        for (current =
                 structure_first(0, unit_house(unit), STRUCTURE_REFINERY);
             current; current = structure_next(0)) {
            if (current->state == 1) {
                distance = position_distance(unit->position,
                                             current->position);
                if (!nearest || distance < nearest) {
                    nearest = distance;
                    best = current;
                }
            }
        }
        if (!best) {
            /* None is busy: the nearest of all. */
            for (current =
                     structure_first(0, unit_house(unit), STRUCTURE_REFINERY);
                 current; current = structure_next(0)) {
                distance = position_distance(unit->position,
                                             current->position);
                if (!nearest || distance < nearest) {
                    nearest = distance;
                    best = current;
                }
            }
        }
        if (best)
            unit->origin = reference_make(best->index, REFERENCE_STRUCTURE);
    } else
        unit->origin = reference_make(position_tile(unit->position),
                                      REFERENCE_TILE);
    return previous;
}

/* [17BE:3291] The unit linked to a unit or building, or null. */
Unit far *far linked_unit(Object far *item)
{
    Object far *record;

    if (item) {
        record = item; /* EXACT: the copy */
        if (record->link != -1) return unit_get(record->link);
    }
    return 0;
}

/* [17BE:32D0] The building at the link index of a unit or building,
 * or null.
 *
 * ORIGINAL: the index is not checked. */
Structure far *far linked_building(Object far *item)
{
    Object far *record;

    if (item) {
        record = item; /* EXACT: the copy */
        if (record->link != -1) return structure_by_index(record->link);
    }
    return 0;
}

/* [17BE:330F] Pick a target for a unit.
 *
 *   mode     a policy as for unit_target; 4 takes a unit only when
 *            there is no building to attack
 *   returns  a reference to a unit or a structure, or 0
 *
 * Under the other policies the higher priority wins, a building at
 * equal priority, and a deviator picks no building. */
unsigned far choose_target(Unit far *unit, register int mode)
{
    Unit far *other;
    Structure far *building = 0;
    if (!unit) return 0;
    if (mode == 4) {
        building = structure_target(unit, mode);
        if (building)
            return reference_make(building->index, REFERENCE_STRUCTURE);
        other = unit_target(unit, mode);
        if (other) return reference_make(other->index, REFERENCE_UNIT);
        return 0;
    }
    other = unit_target(unit, mode);
    if (unit->type != UNIT_DEVIATOR) building = structure_target(unit, mode);
    if (other && building) {
        if (unit_priority(unit, other) > structure_priority(unit, building))
            return reference_make(other->index, REFERENCE_UNIT);
        else
            return reference_make(building->index, REFERENCE_STRUCTURE);
    }
    if (other) return reference_make(other->index, REFERENCE_UNIT);
    if (building) return reference_make(building->index, REFERENCE_STRUCTURE);
    return 0;
}

/* [17BE:3423] The house a unit fights for: HOUSE_ORDOS while it is
 * under foreign control, else its owner; -1 for a null unit. */
int far unit_house(Unit far *unit)
{
    if (!unit) return -1;
    if (unit->deviation) return HOUSE_ORDOS;
    return unit->owner;
}

/* [17BE:344E] Make every unit and team forget this unit as a target,
 * break its pair and take it out of its team. v1.07: every turret too. */
void far unit_untarget(Unit far *unit)
{
    Unit far *other;
    Structure far *building; /* v1.07: new */
    Team far *team;
    PoolSearch cursor;
    register unsigned target;
    if (!unit) return;
    target = reference_make(unit->index, REFERENCE_UNIT);
    object_unpair((Object far *)unit);
    for (other = unit_first(&cursor, -1, -1); other;
         other = unit_next(&cursor)) {
        if (other->target_move == target) other->target_move = 0;
        if (other->target_attack == target) other->target_attack = 0;
        if (object_partner((Object far *)other) == target)
            object_unpair((Object far *)other);
    }
    /* v1.07: new, the turrets forget the unit too. */
    for (building = structure_first(&cursor, -1, -1); building;
         building = structure_next(&cursor)) {
        if (building->type == STRUCTURE_TURRET ||
            building->type == STRUCTURE_ROCKET_TURRET) {
            if (building->script.variables[VAR_TURRET_TARGET] == target)
                building->script.variables[VAR_TURRET_TARGET] = 0;
        }
    }
    team_leave(unit);
    for (team = team_first(&cursor, -1); team; team = team_next(&cursor)) {
        if (team->target == target) team->target = 0;
    }
}

/* [17BE:3544] Take an allocated unit of the player out of action: it
 * leaves its team, a pending map click for it is cancelled and it is
 * deselected.
 *
 *   returns  1 if that was done, else 0 */
int far unit_deactivate(Unit far *unit)
{
    if (unit && unit_house(unit) == player_house &&
        (unit->flags & OBJECT_ALLOCATED)) {
        unit->flags &= ~OBJECT_ALLOCATED;
        team_leave(unit);
        if (unit == selected_unit) {
            if (ui_mode == UI_MODE_TARGET) {
                order_unit = 0;
                order_action = -1;
                ui_state_transition(UI_MODE_IDLE);
            }
            unit_select(NULL);
        }
        return 1;
    }
    return 0;
}
