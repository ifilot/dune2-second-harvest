/* The scenario loader: reads the SCEN*.INI file of a mission and builds
 * the mission from it: the scenario record, the map, the houses, units,
 * structures, reinforcements, teams and starport stock.
 *
 * Segment 32B4 (overlay, directory row 192), 0000..104C, one original
 * source file; the names are assigned, not historical. Its string
 * literals are at DS:1922..1A74.
 *
 * Main data: the file text in audio_voice_buffer (the voice buffer is
 * borrowed), with the list of the key names of one section behind the
 * text; scenario (the record that saved games keep).
 *
 * How the routines relate: there is one, scenario_load. mission.c calls it
 * to start a mission; the INI readers are in ini.c.
 *
 * Build: -ml -i64 -d -Oe -rd.
 * EXACT: -d shares equal literals (the empty "" is the end of another),
 * -Oe -rd put i in SI and keep the two parameters on the stack. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dune2.h"

#define BASIC "BASIC"
#define MAP "MAP"
#define UNITS "UNITS"
#define STRUCTURES "STRUCTURES"
#define NEXT() strtok(0, ",")
#define GET(section) ini_get(section, key, 0, value, 127, ini)
/* Read the names of all keys of a section into the text buffer, behind the
 * text and one NUL more; key is left at the first name. */
#define KEYS(section)                                                         \
    length = strlen(ini) + 2;                                                 \
    key = ini + length;                                                       \
    ini_get(section, 0, 0, key, audio_voice_capacity - length, ini)
#define SCEN scenario
#define PLAYER player_house_record

/* Units the houses share: the player gets what the others leave, if the
 * file gives its house a MaxUnit of 0. */
#define SCENARIO_UNIT_TOTAL 80

#include "g_data.h"
#include "g_flow.h"
#include "g_units.h"
#include "g_struct.h"
#include "g_houses.h"
#include "g_tiles.h"
#include "g_saves.h"
#include "e_files.h"
#include "e_time.h"

/* [32B4:0000] Load the scenario of a mission for a house.
 *
 *   returns  1 when the mission is loaded; 0 if owner is -1 or the file
 *            SCEN<first letter of the house><mission>.INI is not found
 *
 * The caller has to empty the pools first: the loader only adds to them.
 * The house whose Brain is Human becomes the house of the player,
 * whatever owner says.
 *
 * DEFECT: the key TimeOut goes to scenario.timeout, which nothing
 * reads; the end of a mission tests another variable
 * (original-defects-notes.txt, scenario_ended). v1.07: scenario_save,
 * which read it, is gone. */
int far scenario_load(int mission, int owner)
{
    Text ini;
    /* EXACT: the unions, several variables share one place on the stack;
     * the names they are used under are defined below. */
    union {
        House far *house;
        Unit far *unit;
        Structure far *building;
        Text token;
    } obj;
    union {
        Text key;
        char coord[4];
        struct {
            int kind, action;
        } team;
    } field;
    union {
        Text brain;
        struct {
            int length, id;
        } v;
    } tmp;
    int tile, amount;
    char filename[14], value[128];
    register int i, j; /* SI, DI */
#define key field.key
#define house obj.house
#define unit obj.unit
#define length tmp.v.length
#define id tmp.v.id

    /* Read the file, and begin an empty record. */
    if (owner == -1) return 0;
    ini = audio_voice_buffer;
    scenario_number = mission;
    sprintf(filename, "SCEN%c%03d.INI", *house_info[owner].name, mission);
    if (!file_find(filename)) return 0;
    /* The buffer is cleared, so the file text ends in a NUL. */
    memset(audio_voice_buffer, 0, audio_voice_capacity);
    resource_read_file(filename, ini, audio_voice_capacity);
    memset(&SCEN, 0, sizeof SCEN);
    SCEN.version = SCENARIO_VERSION;
    /* The settings of the mission: what ends it and what wins it, the
     * places of the view and the selection, the size of the map, the
     * animations. A key that is missing leaves the value given as third
     * argument. */
    SCEN.win_flags = ini_number(BASIC, "WinFlags", SCEN.win_flags, ini);
    SCEN.lose_flags = ini_number(BASIC, "LoseFlags", SCEN.lose_flags, ini);
    SCEN.seed = ini_number(MAP, "Seed", SCEN.seed, ini);
    SCEN.timeout = ini_number(BASIC, "TimeOut", 0, ini);
    view_wanted = view_origin =
        ini_number(BASIC, "TacticalPos", view_origin, ini);
    selected_tile = selection_shown_tile =
        ini_number(BASIC, "CursorPos", selection_shown_tile, ini);
    SCEN.map_scale = ini_number(BASIC, "MapScale", SCEN.map_scale, ini);
    ini_get(BASIC, "BriefPicture", "HARVEST.WSA", SCEN.brief_picture, 13, ini);
    ini_get(BASIC, "WinPicture", "WIN1.WSA", SCEN.win_picture, 13, ini);
    ini_get(BASIC, "LosePicture", "LOSTBILD.WSA", SCEN.lose_picture, 13, ini);
    /* The terrain is generated from the seed; the file only changes single
     * tiles of it, further down. */
    initialize_icons();
    map_generate(SCEN.seed);

    /* The houses: each section named after a house with a Brain of Human or
     * CPU. */
    for (i = 0; i < HOUSE_TYPES; i++) {
        key = house_info[i].name;
        value[0] = 0;
        ini_get(key, "Brain", "NONE", value, 127, ini);
        tmp.brain = strstr("HUMAN$CPU", strupr(value));
        if (!tmp.brain) continue;
        if (!strlen(value)) continue;
        house = house_allocate(i);
        house->credits = ini_number(key, "Credits", 0, ini);
        house->quota = ini_number(key, "Quota", 0, ini);
        house->unit_maximum = ini_number(key, "MaxUnit", 39, ini);
        if (*tmp.brain == 'H') {
            house->flags |= HOUSE_FLAG_HUMAN;
            player_house = i;
            PLAYER = house;
            credit_start_limit = house->credits;
        }
    }
    /* The limit of units of the player, if the file gives 0. */
    if (!PLAYER->unit_maximum) {
        j = SCENARIO_UNIT_TOTAL;
        for (house = house_first(0); house; house = house_next(0))
            if (!(house->flags & HOUSE_FLAG_HUMAN)) j -= house->unit_maximum;
        PLAYER->unit_maximum = j;
    }
    /* Units: ID<number>=house,type,strength,tile,facing,action */
    KEYS(UNITS);
    for (; *key; key += strlen(key) + 1) {
        id = atoi(key + 2); /* parsed, then not used */
        GET(UNITS);
        i = scenario_house(strtok(value, ","));
        if (i == -1) continue;
        j = scenario_unit(NEXT());
        if (j == -1) continue;
        unit = unit_allocate(-1, j, i);
        if (!unit) continue;
        unit->flags |= UNIT_FLAG_NOT_BUILT;
        /* The file gives the strength in 256ths of that of the type. */
        unit->hitpoints = Fixed_To_Cardinal(unit_types[unit->type].hitpoints,
                                            atoi(NEXT()));
        unit->position = tile_center(atoi(NEXT()));
        unit->facing[0].current = atoi(NEXT());
        unit->action = scenario_action(strtok(0, ",\n\r"));
        unit->queued = -1;
        /* v1.07: once three levels are won, a unit that the file puts
         * outside the part of the map in play is left out. */
        if (!In_Radar(position_tile(unit->position)) && campaign_level > 2) {
            unit_free(unit);
            continue;
        }
        /* It starts its action, is known to its own house only, and stands
         * still with body and turret turned as the file says. */
        if (!(unit->flags & OBJECT_OFF_MAP))
            unit_set_action(unit, unit->action);
        unit->seen = 0;
        visibility_add(unit, unit->owner);
        request_heading(unit, unit->facing[0].current, 1, 0);
        request_heading(unit, unit->facing[0].current, 1, 1);
        unit_speed(unit, 0);
    }
    /* Structures: ID<number>=house,type,strength,tile for a building,
     * GEN<tile>=house,type for one at the tile in the key (scensave.c
     * of v1.0 wrote slabs and walls so). An ID line for a tile that has a
     * building already is left out. */
    KEYS(STRUCTURES);
    for (; *key; key += strlen(key) + 1) {
        if (!memicmp(key, "GEN", 3)) {
            tile = atoi(key + 3);
            GET(STRUCTURES);
            i = scenario_house(strtok(value, ","));
            j = structure_type_by_name(NEXT());
            if (i != -1 && j != -1) structure_create(-1, j, i, tile);
        } else {
            id = atoi(key + 2);
            GET(STRUCTURES);
            i = scenario_house(strtok(value, ","));
            j = structure_type_by_name(NEXT());
            if (i == -1) continue;
            if (j == -1) continue;
            amount = atoi(NEXT()); /* EXACT: not used, see below */
            tile = atoi(NEXT());
            if (!Cell_Building(tile)) {
                obj.building = structure_create(id, j, i, tile);
                if (obj.building) {
                    /* ORIGINAL: the full strength of the type replaces
                     * the strength read above. EXACT: through amount. */
                    amount = structure_types[obj.building->type].hitpoints;
                    obj.building->flags &= ~STRUCTURE_FLAG_DECAYS;
                    obj.building->state = STRUCTURE_STATE_IDLE;
                    obj.building->hitpoints = amount;
                }
            }
        }
    }

    /* Single tiles: a key that begins with C, two digits of x from the
     * fifth character and y after them; the value is flags,ground. No
     * scenario of the game has such a key. */
#define CELL map_records[j]
#define BASE ground_images[j]
#define token obj.token
    id = strlen(ini) + 2;
    token = ini + id;
    ini_get(MAP, 0, 0, token, audio_voice_capacity - id, ini);
    for (; *token; token += strlen(token) + 1) {
        if (*token != 'C') continue;
        j = atoi(token + 6);
        memcpy(field.coord, token + 4, 2);
        /* DEFECT: ends the text one byte too late: the third byte is
         * what the union held before, a byte of the pointer key. */
        field.coord[3] = 0;
        j = tile_pack(atoi(field.coord), j);
        j &= MAP_TILES - 1;
        if (j >= MAP_TILES) continue;
        ini_get(MAP, token, 0, value, 127, ini);
        CELL.flags = atoi(strtok(value, ","));
        CELL.ground = atoi(strtok(0, ",\n\r"));
        if (BASE != CELL.ground) BASE |= GROUND_CHANGED;
        if ((CELL.flags & TILE_UNVEILED) == 0) CELL.overlay = fog_image;
    }
/* Run the block for every tile number in the comma separated list that the
 * key label of [MAP] gives. */
#define PLACES(label)                                                         \
    ini_get(MAP, label, "", value, 127, ini);                                 \
    token = strtok(value, ",\n");                                             \
    if (token)                                                                \
        while (token)
    /* clang-format off */
    /* Spice blooms, spice fields (spice up to 5 tiles around the place; the
     * editor marks the place itself) and special blooms. */
    PLACES("Bloom") {
        j = atoi(token);
        CELL.ground = bloom_image;
        BASE |= GROUND_CHANGED;
        token = strtok(0, ",\n");
    }
    PLACES("Field") {
        j = atoi(token);
        Spice_Bloom(j, -1);
        if (editor_mode) CELL.ground = GROUND_EDITOR_FIELD;
        token = strtok(0, ",\n");
    }
    PLACES("Special") {
        j = atoi(token);
        CELL.ground = bloom_image + 1;
        BASE |= GROUND_CHANGED;
        token = strtok(0, ",\n");
    }
    /* clang-format on */

    /* Reinforcements: <number>=house,type,place,time. The unit is made now,
     * off the map; house_update_all brings it in when its time is up.
     * ORIGINAL: the number is not tested against REINFORCEMENT_SLOTS; the
     * files go up to 15.
     * v1.07: ini_get gives the keys behind a ';' as well. DEFECT: atoi makes
     * 0 of a key like ";10", so all such lines of a file fill entry 0; the
     * unit of the last one comes, the others stay off the map for good. */
    length = strlen(ini) + 2;
    key = ini + length;
    for (i = 0; i < REINFORCEMENT_SLOTS; i++)
        SCEN.reinforcements[i].unit_index = -1;
    ini_get("REINFORCEMENTS", 0, 0, key, audio_voice_capacity - length, ini);
    for (; *key; key += strlen(key) + 1) {
        i = atoi(key);
        GET("REINFORCEMENTS");
        j = scenario_house(strtok(value, ","));
        if (j == -1) continue;
        id = scenario_unit(NEXT());
        if (id == -1) continue;
        unit = unit_create(-1, id, j, POSITION_NONE, 0);
        if (!unit) continue;
        SCEN.reinforcements[i].unit_index = unit->index;
        /* The place is the digit in front of its name, 0..7. DEFECT: a
         * name that is not in the list is not tested for. */
        SCEN.reinforcements[i].location =
            strstr("0NORTH$1EAST$2SOUTH$3WEST$4AIR$5VISIBLE$6ENEMYBASE"
                   "$7HOMEBASE",
                   strupr(NEXT()))[-1] -
            '0';
        /* The time in the file is in minutes. left is counted down once in
         * 600 ticks (house_update_all): six for each minute, and one. */
        SCEN.reinforcements[i].left = atoi(NEXT()) * 6 + 1;
        /* DEFECT: a '+' after the time should set repeat, but strtok has
         * cut value at its first comma, so this tests the first letter of
         * the house name and repeat is 0. */
        if (*strtok(value, ",") == '+')
            tile = 1;
        else
            tile = 0;
        SCEN.reinforcements[i].between = SCEN.reinforcements[i].left;
        SCEN.reinforcements[i].repeat = tile;
    }

/* As KEYS, with j and token. */
#define LIST(section)                                                         \
    j = strlen(ini) + 2;                                                      \
    token = ini + j;                                                          \
    ini_get(section, 0, 0, token, audio_voice_capacity - j, ini)
    /* Teams: <key>=house,action,movement,minimum,maximum */
    LIST("TEAMS");
    for (; *token; token += strlen(token) + 1) {
        ini_get("TEAMS", token, 0, value, 127, ini);
        i = scenario_house(strtok(value, ","));
        if (i == -1) continue;
        field.team.action = scenario_team_action(NEXT());
        if (field.team.action != -1) {
            field.team.kind = scenario_movement(NEXT());
            if (field.team.kind != -1) {
                id = atoi(NEXT());     /* minimum */
                length = atoi(NEXT()); /* maximum */
                team_create(i, field.team.action, field.team.kind, id, length);
            }
        }
    }
    /* Starport stock: <unit type>=count */
    LIST("CHOAM");
    for (; *token; token += strlen(token) + 1) {
        i = scenario_unit(token);
        if (i != -1) {
            ini_get("CHOAM", token, 0, value, 127, ini);
            field.team.action = atoi(value); /* EXACT: through a local */
            starport_stock[i] = field.team.action;
        }
    }
    scenario_start_ticks = clock_game_ticks;
    return 1;
}
