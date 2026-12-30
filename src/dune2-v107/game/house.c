/* Houses: the periodic work of the game that belongs to a house and not
 * to a unit or a structure (credits, power, deliveries, reinforcements,
 * the countdown of the palace missile), and four script callbacks for
 * houses.
 *
 * Resident segment 1147 (directory row 24), 000D..0892. One original
 * source file; the names are assigned, not historical.
 *
 * Main data
 *   House           a record of the house pool (houspool.c), house.h
 *   house_current   the house at work: set by the tick of teams, units
 *                   and structures as well, and read by the callbacks
 *   Reinforcement   an entry of scenario.reinforcements, scenario.h
 *   starport_stock  units for sale at the starport, by type: 0 never
 *                   sold, -1 sold out (globbss.c)
 *   tick_...        the game time at which each kind of work is due
 *
 * How the routines relate
 *   house_update_all is called once in each pass of the game loop
 *   (gameloop.c), after the teams, units and structures. The callbacks
 *   stand in house_callbacks; no reader of that table is known.
 *
 * Build: bcc -ml -y -i64. */
#include "dune2.h"
#include "g_data.h"
#include "g_flow.h"
#include "g_units.h"
#include "g_struct.h"
#include "g_houses.h"
#include "g_script.h"
#include "g_tiles.h"
#include "g_widget.h"
#include "g_menus.h"
#include "g_sounds.h"
#include "e_time.h"


/* The value on top of the stack of a script, and those below it. */
#define ARGUMENT(n) script->stack[script->stack_index + (n)]

/* [DS:573C] The callbacks a script of a house can call, by number.
 * No reader of this table is known. */
/* clang-format off */
ScriptCallback house_callbacks[13] = {
    script_delay,                   /*  0 */
    house_unused,                   /*  1 */
    vm_message,                     /*  2 */
    vm_random_range,                /*  3 */
    vm_house_unit_create,           /*  4 */
    vm_house_sound,                 /*  5 */
    vm_house_harvester,             /*  6 */
    vm_scenario_number,             /*  7 */
    house_unused,                   /*  8 */
    house_unused,                   /*  9 */
    vm_dialog,                      /* 10 */
    vm_hint,                        /* 11 */
    house_unused                    /* 12 */
};

/* The value of clock_game_ticks at which each kind of work is due. */
long tick_house = 0;                /* [DS:5770] harvesters, warnings */
long tick_power = 0;                /* [DS:5774] credits for power */
long tick_starport = 0;             /* [DS:5778] deliveries */
long tick_reinforcement = 0;        /* [DS:577C] */
long tick_unused = 0;               /* [DS:5780] nothing is done then */
long tick_missile = 0;              /* [DS:5784] missile countdown */
long tick_available = 0;            /* [DS:5788] stock of the starport */
/* clang-format on */

/* [1147:000D] One pass over all houses. Seven timers decide which kinds
 * of work are done in this pass:
 *
 *   60 ticks     count the missile of the player down; at 0 launch it
 *                at a random tile, for the player did not pick one
 *   600          bring the reinforcements whose time has come (each 60
 *                ticks in debug mode)
 *   900          per house: warn the player of low credits or a full
 *                storage, bring a harvester to a house without one,
 *                work out power and hit point limits, count the attack
 *                warnings down
 *   180          per house: count a starport delivery down and send the
 *                frigate
 *   10800        per house: take the credits for its power
 *   5            nothing
 *   1800         add one to the stock of a random type at the starport,
 *                if the type is sold there, up to 10
 *
 * Each pass also cuts the credits of one house to what it can store,
 * see below.
 *
 * v1.07: the seventh, tick_available, works. In v1.0 its time was
 * 60 * 600 ticks ahead, which does not fit an int and gives -29536, so
 * the stock grew in each pass. */
void far house_update_all(void)
{
    int house_due = 0;
    int power_due = 0;
    int starport_due = 0;
    int reinforcement_due = 0;
    int unused_due = 0;
    int missile_due = 0;
    int available_due = 0;
    PoolSearch find;
    Unit far *created;
    Unit far *other;
    int location;
    int deployed;

    if (editor_mode) return;

    /* Which kinds of work are due? */
    if (tick_house <= clock_game_ticks) {
        house_due = 1;
        tick_house = clock_game_ticks + 900;
    }
    if (tick_power_hold <= clock_game_ticks && tick_power < clock_game_ticks) {
        power_due = 1;
        tick_power = clock_game_ticks + 10800;
    }
    if (tick_starport <= clock_game_ticks) {
        starport_due = 1;
        tick_starport = clock_game_ticks + 180;
    }
    if (tick_reinforcement <= clock_game_ticks) {
        reinforcement_due = 1;
        tick_reinforcement = clock_game_ticks + (debug_mode ? 60 : 600);
    }
    if (tick_unused <= clock_game_ticks) {
        unused_due = 1;
        tick_unused = clock_game_ticks + 5;
    }
    if (tick_missile <= clock_game_ticks) {
        missile_due = 1;
        tick_missile = clock_game_ticks + 60;
    }
    if (tick_available <= clock_game_ticks) {
        available_due = 1;
        /* v1.07: half a minute. v1.0 has 60 here and set the time again
         * after the work, see above. */
        tick_available = clock_game_ticks + 60 * 30;
    }

    /* The missile of the player. */
    if (missile_due && missile_countdown) {
        missile_countdown--;
        /* 6 to 2 give the messages 47 to 43, VOICE_FIVE to VOICE_ONE, and
         * 1 gives VOICE_MISSILE_LAUNCH, one count before the launch at 0.
         * DEFECT: at 0 this asks for message 41, VOICE_LOSE, the one for
         * a lost mission; missile_launch stops it again at once. */
        audio_voice_request(missile_countdown + (VOICE_MISSILE_LAUNCH - 1));
        if (!missile_countdown)
            missile_launch(Calculated_Cell(LOCATION_AIR, player_house));
    }

    /* The starport gets one more unit to sell. */
    if (available_due) {
        int type = random_range(0, UNIT_TYPES - 1);
        /* v1.07: not above 10. */
        if (starport_stock[type] && starport_stock[type] < 10) {
            if (starport_stock[type] == -1)
                starport_stock[type] = 1;
            else
                starport_stock[type]++;
        }
    }

    /* The reinforcements: by air in a carryall, or at an edge of the map. */
    if (reinforcement_due) {
        int i;
        created = 0;
        other = 0;
        for (i = 0; i < REINFORCEMENT_SLOTS; i++) {
            if (scenario.reinforcements[i].unit_index == -1) continue;
            if (!scenario.reinforcements[i].left) continue;
            scenario.reinforcements[i].left--;
            if (scenario.reinforcements[i].left) continue;
            other = unit_get(scenario.reinforcements[i].unit_index);
            location = scenario.reinforcements[i].location;
            deployed = 0;
            if (location >= LOCATION_AIR) {
                /* DEFECT: one carryall takes the units of all entries
                 * due in this pass, to the place and for the house of
                 * the first. The result of unit_create is used here
                 * without a test, so the test below comes too late. */
                if (!created) {
                    created = unit_create(
                        -1, UNIT_CARRYALL, other->owner,
                        tile_center(Calculated_Cell(random_next() & 3,
                                                    other->owner)),
                        100);
                    created->flags |= UNIT_FLAG_NOT_BUILT;
                    unit_set_goal(
                        created,
                        reference_make(Calculated_Cell(location, other->owner),
                                       REFERENCE_TILE));
                }
                if (created) {
                    other->link = created->link;
                    created->link = other->index;
                    created->flags |= UNIT_FLAG_LOADED;
                    scenario.reinforcements[i].unit_index = -1;
                    deployed = 1;
                } else {
                    scenario.reinforcements[i].left = 1;
                }
            }
            /* DEFECT: a unit that cannot be placed at the edge is not
             * tried again, because its count stays at 0. */
            if (location < LOCATION_AIR) /* EXACT: not an else */
                deployed = place_unit(
                    other,
                    tile_center(Calculated_Cell(location, other->owner)));
            /* Make the same unit again for the next time. */
            if (deployed && scenario.reinforcements[i].repeat) {
                checks_suspended++;
                other = unit_create(-1, other->type, other->owner,
                                    POSITION_NONE, 0);
                checks_suspended--;
                if (other) {
                    scenario.reinforcements[i].unit_index = other->index;
                    scenario.reinforcements[i].left =
                        scenario.reinforcements[i].between;
                }
            }
        }
    }

    /* Credits above the storage are lost.
     * DEFECT: only one house loses its surplus, the one an earlier
     * tick left in house_current: the owner of the last structure that
     * structure_update_all went through, or else of the last unit. The
     * player may keep credit_start_limit, the credits of the start, without
     * storage for them. */
    if (house_current->index != player_house) {
        if (house_current->storage < house_current->credits)
            house_current->credits = house_current->storage;
    } else {
        unsigned limit = MAXIMUM(house_current->storage, credit_start_limit);
        if (house_current->credits > limit) {
            house_current->credits = limit;
            message_bar_update(text_string(STR_INSUFFICIENT_SPICE_STORAGE), 1);
        }
    }

    /* EXACT: a while loop, not for. */
    house_current = house_first(&find);
    while (house_current) {
        /* Warn the player that spice or room for it runs short. */
        if (house_due) {
            unsigned limit = house_current->storage;
            if (house_current->index == player_house) {
                if (house_current->storage > credit_start_limit)
                    credit_start_limit = 0;
                limit = MAXIMUM(limit, credit_start_limit);
                /* 200 of 256: more than 78 percent full. */
                if (!credit_start_limit && campaign_level > 1 &&
                    house_current->credits &&
                    Cardinal_To_Fixed(limit, house_current->credits) > 200)
                    message_bar_update(
                        text_string(STR_SPICE_STORAGE_CAPACITY_LOW), 0);
                if (house_current->credits < 100 && credit_start_limit)
                    message_bar_update(
                        text_string(STR_CREDITS_ARE_LOW_HARVEST), 0);
            }
        }
        if (house_due) /* EXACT: a test of its own */
            harvester_ensure(house_current->index);
        /* The delivery of the starport.
         * v1.07: a delay of 0 is no obstacle any more, the order is due. */
        if (house_current->delivery_head != -1 && starport_due) {
            house_current->delivery_delay--;
            house_current->delivery_delay =
                MAXIMUM(house_current->delivery_delay, 0);
            if (!house_current->delivery_delay) {
                /* Send a frigate with the whole order to a starport.
                 * `other` is a structure here; only the members units
                 * and structures share are used.
                 * v1.07: to the one where the player ordered,
                 * starport_index, if it is one of this house; v1.0 did
                 * not know it. Else, as in v1.0, to the first one that
                 * holds no unit: those of an earlier delivery have all
                 * left.
                 * ORIGINAL: whether the record is still in use is not
                 * tested. structure_free leaves type and owner in it. */
                created = 0;
                other = (Unit far *)structure_by_index(starport_index);
                if (other && other->type == STRUCTURE_STARPORT &&
                    other->owner == house_current->index) {
                    created = unit_deliver(
                        house_current->index, UNIT_FRIGATE,
                        reference_make(other->index, REFERENCE_STRUCTURE));
                    if (created) {
                        created->link = house_current->delivery_head;
                        house_current->delivery_head = -1;
                        created->flags |= UNIT_FLAG_LOADED;
                        audio_voice_request(VOICE_FRIGATE_ARRIVE);
                    }
                } else {
                    other = (Unit far *)structure_first(
                        0, house_current->index, STRUCTURE_STARPORT);
                    while (other) {
                        if (other->link == -1) {
                            created = unit_deliver(
                                house_current->index, UNIT_FRIGATE,
                                reference_make(other->index,
                                               REFERENCE_STRUCTURE));
                            if (created) {
                                created->link = house_current->delivery_head;
                                house_current->delivery_head = -1;
                                created->flags |= UNIT_FLAG_LOADED;
                                audio_voice_request(VOICE_FRIGATE_ARRIVE);
                            }
                            break;
                        }
                        other = (Unit far *)structure_next(0);
                    }
                }
                /* v1.07: whenever none was sent it is tried again in the
                 * next starport pass, in v1.0 only when the frigate could
                 * not be made. Without a starport, or with a unit linked
                 * to every one, the delay stayed at 0 there and nothing
                 * was sent until the next order. */
                if (created)
                    house_current->delivery_delay =
                        house_info[house_current->index].delivery_time;
                else
                    house_current->delivery_delay = 1;
            }
        }
        /* Power and strength of the structures, the countdowns of the
         * warnings, and a harvester that is still owed. */
        if (house_due) {
            structure_power(house_current->index);
            structure_hp_max(house_current->index);
            if (house_current->attack_unit) house_current->attack_unit--;
            if (house_current->attack_worm) house_current->attack_worm--;
            if (house_current->attack_structure)
                house_current->attack_structure--;
            if (house_current->harvesters > 0 && /* EXACT: "> 0" */
                unit_deliver(house_current->index, UNIT_HARVESTER, 0))
                house_current->harvesters--;
        }
        if (power_due) {
            /* A credit for each 32 units of power, and one more; at
             * most all there are.
             * EXACT: worked out in a local of its own. */
            unsigned upkeep = (house_current->power_required >> 5) + 1;
            upkeep = house_current->credits > upkeep ? upkeep
                                                     : house_current->credits;
            house_current->credits -= upkeep;
        }
        house_current = house_next(&find);
    }
}

/* [1147:07B8] Callbacks 1, 8, 9 and 12: do nothing.
 *
 *   returns  0 */
unsigned far house_unused(Script far *script)
{
    return 0;
}

/* [1147:07C1] Callback 6: make sure the current house has a harvester.
 *
 *   returns  what harvester_ensure returns: 1 if the house has a
 *            harvester or a refinery, else 0 */
unsigned far vm_house_harvester(Script far *script)
{
    return harvester_ensure(house_current->index);
}

/* [1147:07D5] Callback 5: play the sound effect whose number is on top
 * of the stack, at no place on the map.
 *
 *   returns  0 */
unsigned far vm_house_sound(Script far *script)
{
    audio_effect_play(ARGUMENT(0), 0);
    return 0;
}

/* [1147:07FF] Callback 4: create a unit for the current house and let
 * it attack. The stack holds the unit type, then the column and the row
 * of the tile.
 *
 *   returns  1, or 0 when the unit cannot be created */
unsigned far vm_house_unit_create(Script far *script)
{
    Unit far *unit;

    /* EXACT: the assignment inside the test. */
    if ((unit = unit_create(-1, ARGUMENT(0), house_current->index,
                            position_center(position_swap_bytes(
                                ARGUMENT(1), ARGUMENT(2))),
                            0)) != 0) {
        unit_set_action(unit, ACTION_ATTACK);
        return 1;
    }
    return 0;
}
