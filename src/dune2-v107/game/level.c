/* The end of a level, the weapon of a palace, what a house sees of the
 * units, what a computer house builds next, its alarm, and which houses
 * are allied.
 *
 * Resident segment 11D0 (directory row 25), 0002..0F52. One original
 * source file; the names are assigned, not historical. The bytes
 * 11D0:0000..0001 fill up the segment before it.
 *
 * Main data
 *   scenario       the conditions of the level and its score
 *                  (Scenario, scenario.h)
 *   House          a record of the house pool, house.h
 *   Unit.seen      one bit for each house that has seen the unit
 *   missile_unit   the missile of a palace, from the moment it is ready
 *                  until it is launched, else 0
 *
 * How the routines relate
 *   end of a level  the game loop (gameloop.c) calls scenario_end_check,
 *                   which asks scenario_ended and then scenario_won.
 *   palace          struscr.c and the button of the player (widggame.c)
 *                   call palace_activate. A missile of the player waits
 *                   for a click on the map (widggame.c) or for the end
 *                   of the countdown (house.c), then comes
 *                   missile_launch.
 *   sight           map.c calls visibility_add for a unit of the player
 *                   or on a tile he has uncovered, and
 *                   visibility_clear for any other; unit.c clears a
 *                   unit that leaves the map.
 *
 * Build: bcc -ml -y -i64. */
#include <stdlib.h>
#include "dune2.h"
#include "g_data.h"
#include "g_flow.h"
#include "g_units.h"
#include "g_struct.h"
#include "g_houses.h"
#include "g_tiles.h"
#include "g_widget.h"
#include "g_menus.h"
#include "g_mentat.h"
#include "g_scenes.h"
#include "g_sounds.h"
#include "e_video.h"
#include "e_text.h"
#include "e_files.h"
#include "e_input.h"
#include "e_time.h"


/* The type row of the house a palace belongs to, and of a unit. */
#define FACTION house_info[palace->owner]
#define INFO(u) unit_types[(u)->type]

/* The bit of a unit type in the mask of structure_options. */
#define UNIT_BIT(type) (1L << (type))

/* A warning about a unit, a worm or an attack is not given again until
 * its count in the house record has gone from this to 0; house.c counts
 * it down every 900 ticks. */
#define WARNING_PASSES 8

/* The initialized data of this file, DS:578C..57D0; the string literals
 * come last. */

/* [DS:578C] The value of clock_game_ticks after which
 * scenario_end_check looks again. */
static long next_end_check = 0;

/* [DS:5790] The Fremen a palace calls, one of these at random. */
int fremen_types[4] = {
    UNIT_TROOPERS, UNIT_TROOPER, UNIT_TROOPERS, UNIT_TROOPERS
};

/* [11D0:0002] Has the level ended? Each condition that win_flags turns
 * on can end it:
 *
 *   SCENARIO_ENEMY_STRUCTURES  only the player has structures left
 *   SCENARIO_OWN_STRUCTURES    the player has none left
 *   SCENARIO_QUOTA             the player has the credits of his quota
 *   SCENARIO_TIMEOUT           see below
 *
 * When scenario_end_forced is set the level has ended at once; none of
 * the conditions is tested in the first 7200 ticks. Turrets do not count
 * as structures. The reason is shown on the monochrome screen.
 *
 *   returns  nonzero when the level has ended
 *
 * DEFECT: the timeout is true before scenario_timeout is reached, not
 * after it, and nothing sets that variable to anything but 0: the
 * TimeOut of the scenario file goes to scenario.timeout, which nothing
 * reads. So this condition is never true. See
 * original-defects-notes.txt. */
int far scenario_ended(void)
{
    int result = 0;
    int own;
    Structure far *building;
    int enemy;

    if (scenario_end_forced) {
        console_print_at("Forced end.", 0, 0, 2);
        return 1;
    }
    if (clock_game_ticks - scenario_start_ticks < 7200) return 0;
    if (scenario.win_flags &
        (SCENARIO_ENEMY_STRUCTURES | SCENARIO_OWN_STRUCTURES)) {
        own = 0;
        enemy = 0;
        for (building = structure_first(0, -1, -1); building;
             building = structure_next(0)) {
            if (building->type != STRUCTURE_TURRET &&
                building->type != STRUCTURE_ROCKET_TURRET) {
                if (building->owner == player_house)
                    own++;
                else
                    enemy++;
            }
        }
        if ((scenario.win_flags & SCENARIO_ENEMY_STRUCTURES) && enemy == 0)
            result |= 1;
        if ((scenario.win_flags & SCENARIO_OWN_STRUCTURES) && own == 0)
            result |= 1;
        if (result) console_print_at("Destroy end.", 0, 0, 2);
    }
    /* credit_visible, the credits the counter shows, is -1 until the
     * counter has been drawn. */
    if ((scenario.win_flags & SCENARIO_QUOTA) && credit_visible != -1) {
        result |= player_house_record->quota <= credit_visible;
        if (result) console_print_at("Quota win.", 0, 0, 2);
    }
    if (scenario.win_flags & SCENARIO_TIMEOUT) {
        result |= clock_game_ticks < scenario_timeout;
        if (result) console_print_at("Timeout win.", 0, 0, 2);
    }
    return result;
}

/* [11D0:0184] Has the player won? Asked when the level has ended. Here
 * lose_flags says what is looked at, unless scenario_end_forced is set:
 * then the player has won.
 *
 *   SCENARIO_ENEMY_STRUCTURES  only the player has structures left
 *   SCENARIO_OWN_STRUCTURES    the player has at least one left
 *   SCENARIO_QUOTA             the quota is reached; enough by itself
 *   SCENARIO_TIMEOUT           see below
 *
 * The first two must both hold where both are turned on. Turrets and
 * walls do not count as structures.
 *
 *   returns  nonzero when the player has won
 *
 * ORIGINAL: walls count in scenario_ended, but not here.
 * DEFECT: scenario_timeout stays 0 (see above), so the timeout
 * condition makes every level a lost one. See
 * original-defects-notes.txt. */
int far scenario_won(void)
{
    int result;
    int own;
    Structure far *building;
    int enemy;

    if (scenario_end_forced) return 1;
    if (scenario.lose_flags &
        (SCENARIO_ENEMY_STRUCTURES | SCENARIO_OWN_STRUCTURES)) {
        own = 0;
        enemy = 0;
        for (building = structure_first(0, -1, -1); building;
             building = structure_next(0)) {
            if (building->type != STRUCTURE_TURRET &&
                building->type != STRUCTURE_ROCKET_TURRET &&
                building->type != STRUCTURE_WALL) {
                if (building->owner == player_house)
                    own++;
                else
                    enemy++;
            }
        }
        result = 1;
        if (scenario.lose_flags & SCENARIO_ENEMY_STRUCTURES)
            result &= enemy == 0;
        if (scenario.lose_flags & SCENARIO_OWN_STRUCTURES) result &= own != 0;
    } else
        result = 0;
    if ((scenario.lose_flags & SCENARIO_QUOTA) && !result &&
        credit_visible != -1)
        result = player_house_record->quota <= credit_visible;
    if (scenario.lose_flags & SCENARIO_TIMEOUT)
        result &= clock_game_ticks < scenario_timeout;
    return result;
}

/* [11D0:029E] Every 300 ticks, or at once when scenario_end_forced is
 * set, see whether the level has ended. If so, show what follows and ask
 * for the next scenario:
 *
 *   won   a message, the mentat, the results, the cut scene of the
 *         level if it has one and the map of the campaign, which gives
 *         the number of the next scenario. When campaign_level becomes
 *         1 or 7, questions about the manual follow, and a result of 0
 *         from them ends the program. (Left out when the program is
 *         built with NO_MANUAL_QUESTIONS; the original has them.) When
 *         it becomes 9, the finale comes after the results and the
 *         program ends.
 *   lost  a message, the mentat and the map of the campaign; the level
 *         stays the same
 *
 *   returns  1
 *
 * ORIGINAL: the game loop takes a result of 0 as the end of the game,
 * but the result is 1 on every path that returns. */
int far scenario_end_check(void)
{
    int result = 1; /* EXACT: returned through a variable */

    if (next_end_check < clock_game_ticks || scenario_end_forced) {
        if (scenario_ended() || scenario_end_forced) {
            audio_sequence_select(MUSIC_NONE);
            cursor_shape = 0;
            mouse_sprite_update(0, 0, sprites[0]);
            audio_voice_request(VOICE_SILENCE); /* stop the voice */
            ui_state_transition(UI_MODE_OFF);
            if (scenario_won()) {
                /* The mission is won, spoken and as text. */
                audio_voice_request(VOICE_WIN);
                dialog_show(text_string(STR_YOU_HAVE_SUCCESSFULLY), -1);
                brief_win();
                initialize_icons_discard();
                campaign_level++;
                fame_results(scenario.allied_units_lost,
                             scenario.enemy_units_lost,
                             scenario.allied_structures_lost,
                             scenario.enemy_structures_lost,
                             scenario.allied_spice, scenario.enemy_spice,
                             scenario.score, player_house);
                if (campaign_level == 9) {
                    mouse_hide();
                    palette_fade(palette_black, 15);
                    page_clear(PAGE_SCREEN);
                    finale_show();
                    game_cleanup();
                    exit(0);
                }
                mouse_hide();
                meanwhile_show();
                mouse_show();
                resource_read_file("IBM.PAL", palette_active, 768);
                scenario_number = region_map_show(campaign_level, 1);
                palette_fade(palette_black, 15);
#ifndef NO_MANUAL_QUESTIONS
                if (campaign_level == 1 || campaign_level == 7) {
                    /* Sprite set 1 has the mentats, set 0 the game. */
                    sprite_files_load(SPRITES_MENTAT, SLOT_SPRITES, sprites);
                    page_copy_rect(0, 0, 0, 0, 40, 200, PAGE_BACK,
                                   PAGE_SCREEN);
                    if (!mentat_manual_questions()) {
                        game_cleanup();
                        exit(0);
                    }
                    sprite_files_load(SPRITES_GAME, SLOT_SPRITES, sprites);
                }
#endif
            } else {
                /* The mission is lost, spoken and as text. */
                audio_voice_request(VOICE_LOSE);
                dialog_show(text_string(STR_YOU_HAVE_FAILED_YOUR), -1);
                brief_lose();
                initialize_icons_discard();
                scenario_number = region_map_show(campaign_level, 0);
            }
            player_house_record->flags &= ~HOUSE_FLAG_ALERTED;
            sprite_files_load(SPRITES_GAME, SLOT_SPRITES, sprites);
            initialize_icons();
            scenario_request = SCENARIO_REQUEST_START;
            scenario_end_forced = 0;
        }
        next_end_check = clock_game_ticks + 300;
    }
    return result;
}

/* [11D0:050E] Use the special weapon of a palace, by the house:
 *
 *   PALACE_MISSILE   get a missile ready. The player is asked for a
 *                    target; for a computer house it goes at once to
 *                    the first structure of an enemy in the list.
 *   PALACE_FREMEN    call up to five Fremen units, which hunt, near a
 *                    random tile
 *   PALACE_SABOTEUR  send a saboteur out of the palace
 *
 * Structure.countdown of a palace is the time until the next use.
 *
 *   returns  0 when the missile or the saboteur could not be created,
 *            else 1
 *
 * DEFECT: a missile of a computer house that finds no enemy is taken
 * back, but the countdown starts all the same. */
int far palace_activate(Structure far *palace)
{
    Unit far *unit;
    House far *house = house_get(palace->owner);
    int player = (house->flags & HOUSE_FLAG_HUMAN) != 0;
    register int tile, i;
    if (!player && !(house->flags & HOUSE_FLAG_USED)) return 0;
    switch (FACTION.palace_action) {
    case PALACE_MISSILE:
        checks_suspended++;
        missile_unit = unit_create(-1, UNIT_DEATH_HAND, palace->owner,
                                   POSITION_NONE, random_next());
        checks_suspended--;
        if (!missile_unit) return 0;
        palace->countdown = FACTION.palace_delay;
        if (player) {
            missile_countdown = 7; /* counted by house_update_all */
            ui_state_transition(UI_MODE_TARGET);
        } else {
            Structure far *target;
            for (target = structure_first(0, -1, -1); target;
                 target = structure_next(0)) {
                if (!allied(target->owner, palace->owner)) {
                    missile_launch(position_tile(target->position));
                    return 1;
                }
            }
            unit_free(missile_unit);
            missile_unit = 0;
            /* v1.07: v1.0 sets the countdown here again, to the value
             * it has already. */
        }
        break;
    case PALACE_FREMEN:
        tile = Calculated_Cell(LOCATION_AIR, -1);
        for (i = 0; i < 5; i++) {
            checks_suspended++;
            /* 32: within two tiles. */
            unit = unit_create(-1, fremen_types[random_range(0, 3)],
                               HOUSE_FREMEN,
                               random_move(tile_center(tile), 32, 1),
                               random_next());
            checks_suspended--;
            if (unit) unit_set_action(unit, ACTION_HUNT);
        }
        palace->countdown = FACTION.palace_delay;
        break;
    case PALACE_SABOTEUR:
        tile = exit_tile(palace, 0);
        if (tile) {
            checks_suspended++;
            unit = unit_create(-1, UNIT_SABOTEUR, palace->owner,
                               tile_center(tile), random_next());
            checks_suspended--;
            if (!unit) return 0;
            unit_set_action(unit, ACTION_SABOTAGE);
            palace->countdown = FACTION.palace_delay;
        } else {
            /* v1.07: no free tile next to the palace. The weapon is
             * ready again after the next count. In v1.0 the result was 1,
             * as if a saboteur had come out, and the countdown stayed
             * at 0. */
            palace->countdown = 1;
            return 0;
        }
        break;
    default: return 0;
    }
    if (palace->owner == player_house) panel_draw(1);
    return 1;
}

/* [11D0:07ED] Launch the missile of a palace, missile_unit, at a tile.
 * It comes down up to 10 tiles away from it, by chance.
 *
 * DEFECT: the owner and the type are read from the record of the unit
 * after it was freed. unit_free leaves these two members as they are.
 * See original-defects-notes.txt. */
void far missile_launch(register int tile)
{
    Position goal;
    int player;
    if (!missile_unit) return;
    goal = tile_center(tile);
    goal = random_move(goal, 160, 0); /* in 1/16 tile */
    tile = position_tile(goal);
    player = missile_unit->owner == player_house;
    unit_free(missile_unit);
    audio_voice_request(VOICE_SILENCE); /* stop the voice */
    projectile_create(house_get(missile_unit->owner)->location,
                      missile_unit->type, missile_unit->owner, 500,
                      reference_make(tile, REFERENCE_TILE));
    if (missile_unit->owner != player_house)
        audio_voice_request(VOICE_WARNING_MISSILE_APPRCH);
    missile_countdown = 0;
    missile_unit = 0;
    if (player) ui_state_transition(UI_MODE_IDLE);
}

/* [11D0:08F5] A house sees a unit. Note that in Unit.seen and count the
 * unit among the allies or the enemies of the house when it is new.
 *
 *   observer  the house; what Atreides sees, the Fremen see too
 *
 * - An enemy that is not an aircraft makes contact between the two
 *   houses: from then on the teams, palaces and
 *   factories of a computer house work (HOUSE_FLAG_CONTACT).
 * - The player is warned of an enemy and of any sandworm, at most once
 *   in a while, and the music changes (audio_alert_state).
 * - An enemy in ambush goes hunting.
 * - A unit of the player is marked as seen by all houses, and so is one
 *   of the Fremen when the player is Atreides.
 *
 * Nothing is done for a unit the house knows already, once it has made
 * contact, nor for a type that is neither a TRAIT_NORMAL_UNIT nor the
 * sandworm.
 *
 * DEFECT: Unit.team is the index of the team plus 1 and should be
 * lowered by 1 here, as elsewhere. So variable 4 is set for the team
 * after the one of the unit, and for team 0 when the unit has none. See
 * original-defects-notes.txt. */
void far visibility_add(Unit far *unit, int observer)
{
    Team far *team;
    House far *house;
    unsigned mask;
    Structure far *base;
    register unsigned direction;

    if (!unit) return;
    house = house_get(observer);
    /* The houses that see it. */
    mask = 1 << observer;
    /* v1.07: except a sandworm. */
    if (observer == HOUSE_ATREIDES && unit->type != UNIT_SANDWORM)
        mask |= 1 << HOUSE_FREMEN;
    /* v1.07: here and below it is enough that one house of the mask knows
     * the unit; the other gets its bit. In v1.0 a unit that only one of
     * the two knew was new and was counted for the observer. */
    if ((unit->seen & mask) && (house->flags & HOUSE_FLAG_CONTACT)) {
        unit->seen |= mask;
        return;
    }
    if (!(INFO(unit).traits & TRAIT_NORMAL_UNIT) &&
        unit->type != UNIT_SANDWORM)
        return;

    /* It is new: count it. */
    if (!(unit->seen & mask)) {
        if (allied(unit_house(unit), observer))
            house->allies++;
        else
            house->enemies++;
    }
    /* The first contact of the two houses. */
    if (INFO(unit).movement != MOVEMENT_AIR &&
        !allied(unit_house(unit), observer)) {
        house->flags |= HOUSE_FLAG_CONTACT;
        house_get(unit->owner)->flags |= HOUSE_FLAG_CONTACT;
    }
    /* Warn the player. */
    if (observer == player_house && ui_mode != UI_MODE_OFF &&
        /* v1.07: the player is warned of a sandworm of an allied house
         * too. */
        (!allied(unit_house(unit), player_house) ||
         unit->type == UNIT_SANDWORM)) {
        if (unit->type == UNIT_SANDWORM) {
            if (!player_house_record->attack_worm) {
                if (!audio_alert_state) audio_alert_state = 1;
                audio_voice_request(VOICE_WARNING_WORMY);
                hint_show(HINT_WARNING_SANDWORMS, 105);
                player_house_record->attack_worm = WARNING_PASSES;
            }
        } else {
            if (!player_house_record->attack_unit) {
                if (!audio_alert_state) audio_alert_state = 1;
                if (unit->type == UNIT_SABOTEUR) {
                    audio_voice_request(VOICE_WARNING_SABOT_APPRCH);
                } else if ((unsigned)scenario_number < 3) { /* EXACT */
                    /* An enemy unit approaches: messages 2 to 5 add from
                     * the north, east, south or west, as seen from the
                     * construction yard; message 1 does not say. */
                    base = structure_first(0, player_house,
                                           STRUCTURE_CONSTRUCTION_YARD);
                    if (base) {
                        direction = Facing_To_8(
                            position_heading(base->position, unit->position));
                        /* Eight directions to four.
                         * EXACT: in three statements, and not >>=. */
                        ++direction;
                        direction &= 7;
                        direction = direction >> 1;
                        audio_voice_request(direction +
                                            VOICE_ENEMY_UNIT_APPRCH_NORTH);
                    } else {
                        audio_voice_request(VOICE_WARNING_ENEMY_UNIT_APPRCH);
                    }
                } else {
                    /* messages 6 to 11, by the house */
                    audio_voice_request(unit->owner +
                                        VOICE_WARNING_HARK_UNIT_APPRCH);
                }
                player_house_record->attack_unit = WARNING_PASSES;
            }
            team = team_get(unit->team);
            if (team) team->script.variables[4] = 1;
        }
    }
    if (!allied(unit->owner, observer) && unit->action == ACTION_AMBUSH)
        unit_set_action(unit, ACTION_HUNT);
    /* v1.07: so are the Fremen of an Atreides player. */
    if (unit->owner == player_house ||
        (unit->owner == HOUSE_FREMEN && player_house == HOUSE_ATREIDES))
        unit->seen = 0xff;
    else
        unit->seen |= mask;
}

/* [11D0:0BC4] No house sees a unit any more: clear Unit.seen and take
 * the unit out of the counts of the houses that saw it.
 *
 *   player   not used
 *
 * DEFECT: the counts need not return to what they were: visibility_add
 * can mark a unit as seen by houses for which it does not count it. */
void far visibility_clear(Unit far *unit, int player)
{
    House far *house;
    if (!unit) return;
    if (unit->seen != 0) {
        for (house = house_first(0); house; house = house_next(0)) {
            if (unit->seen & (1 << house->index)) {
                /* v1.07: the same question as in visibility_add. v1.0
                 * took every unit of another house for an enemy. */
                if (!allied(unit_house(unit), house->index))
                    house->enemies--;
                else
                    house->allies--;
                unit->seen &= ~(1 << house->index);
            }
        }
    }
}

/* [11D0:0C5A] What a factory of a computer house should make next.
 *
 *   returns  a structure type for a construction yard, a unit type for
 *            the others; -1 for nothing
 *
 * A construction yard only replaces what the house has lost, in the
 * order of House.rebuild. For the others the highest build_priority
 * wins, but each type that can be built has one chance in four to be
 * taken at once. No harvester and no MCV comes from a heavy factory
 * here, and a second carryall is not made.
 *
 * DEFECT: the loop runs over 32 types, but unit_types has 27 rows. For
 * a starport structure_options turns on all 32 bits, so the loop can
 * read past the table. */
int far structure_choose_product(Structure far *building)
{
    int best = -1;
    unsigned long mask;
    int i;
    House far *house;
    int type;

    if (building) {
        house = house_get(building->owner);
        mask = structure_options(building);
        if (building->type == STRUCTURE_HI_TECH &&
            unit_first(0, building->owner, UNIT_CARRYALL))
            mask &= ~UNIT_BIT(UNIT_CARRYALL);
        if (building->type == STRUCTURE_HEAVY_FACTORY)
            mask &= ~(UNIT_BIT(UNIT_HARVESTER) | UNIT_BIT(UNIT_MCV));
        if (building->type == STRUCTURE_CONSTRUCTION_YARD) {
            for (i = 0; i < REBUILD_SLOTS; i++) {
                type = house->rebuild[i].type;
                if (type && (mask & (1L << type))) return type;
            }
            return -1;
        }
        for (i = 0; i < 32; i++) {
            if (mask & (1L << i)) {
                if (!(random_next() & 3)) {
                    best = i;
                    break;
                }
                if (best == -1 || unit_types[i].build_priority >
                                      unit_types[best].build_priority)
                    best = i;
            }
        }
    }
    return best;
}

/* [11D0:0DA9] Work out how much spice a house can store: the sum over
 * its structures, at most 32000. */
void far house_storage_update(register int owner)
{
    Structure far *item;
    register unsigned total;
    /* v1.07: structures off the map are never counted. In v1.0 they were
     * when the routine was called while checks_suspended was set. */
    int suspended = checks_suspended;
    checks_suspended = 0;
    total = 0;
    for (item = structure_first(0, owner, -1); item; item = structure_next(0))
        total += structure_types[item->type].storage;
    total = MINIMUM(total, 32000);
    house_get(owner)->storage = total;
    checks_suspended = suspended;
}

/* [11D0:0E23] A structure of a house is under attack. The player hears a
 * warning, at most once in a while. A computer house reacts to the first
 * attack only (HOUSE_FLAG_ALERTED).
 *
 *   returns  0 when a computer house has reacted before, else 1
 *
 * DEFECT: apart from the flag, a computer house does nothing. The loop
 * goes through the units of type 0, UNIT_CARRYALL, only, and their type
 * row has no projectile, so no unit passes the test.
 * DEFECT: the test for "guard and ambush" at once is never true; only
 * ACTION_AREA_GUARD would pass. See original-defects-notes.txt. */
int far house_alert(register int owner)
{
    House far *house;
    Unit far *unit;
    house = house_get(owner);
    if (owner != player_house && (house->flags & HOUSE_FLAG_ALERTED)) return 0;
    house->flags |= HOUSE_FLAG_ALERTED;
    if (house->flags & HOUSE_FLAG_HUMAN) {
        if (!house->attack_structure) {
            audio_voice_request(VOICE_ATTACK); /* base is under attack */
            house->attack_structure = WARNING_PASSES;
        }
    } else {
        for (unit = unit_first(0, owner, UNIT_CARRYALL); unit;
             unit = unit_next(0)) {
            if (unit_types[unit->type].projectile != -1 &&
                ((unit->action == ACTION_GUARD &&
                  unit->action == ACTION_AMBUSH) ||
                 unit->action == ACTION_AREA_GUARD))
                unit_set_action(unit, ACTION_HUNT);
        }
    }
    return 1;
}

/* [11D0:0F08] Whether two houses are allied:
 *
 *   - a house with itself
 *   - the Fremen with Atreides and with no other house
 *   - all other houses with each other, except with the player
 *
 *   returns  1 or 0; 0 also when a house is -1 */
int far allied(int first, int second)
{
    if (first == -1 || second == -1) return 0;
    if (first == second) return 1;
    if (first == HOUSE_FREMEN || second == HOUSE_FREMEN) {
        /* EXACT: two returns, not the value of the test. */
        if (first == HOUSE_ATREIDES || second == HOUSE_ATREIDES) return 1;
        return 0;
    }
    if (first == player_house || second == player_house) return 0;
    return 1;
}
