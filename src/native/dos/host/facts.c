/* What the game is about, for scripts: the commands facts, until and answer
 * of script.c. This file sees the declarations of the translated game, so it
 * is part of the program dune2 only. Without it the three commands are
 * mistakes. It reads the game's variables and changes nothing. */
#include "dos_lower.h"
#include "dos_library.h"
#include "dune2_lowered.h"
#include "facts.h"

#undef sprintf
int snprintf(char *, __SIZE_TYPE__, const char *, ...);
int strcmp(const char *, const char *);
int strncmp(const char *, const char *, __SIZE_TYPE__);
int strcasecmp(const char *, const char *);
int atoi(const char *);
uint32_t dos_rand_state(void); /* rtl: the state of Borland's rand */

enum { USED = 1, OFF_MAP = 4, READY = 2, QUESTION = 10 };

/* How many structures or units of a type the player has, of those in the
 * state, -1 for any. */
static int structures(int type, int state)
{
    int count = 0;

    if (!structure_pool) return 0;
    for (int i = 0; i < structure_count; i++) {
        const struct Structure *one = structure_list[i];

        count += one && (one->flags & USED) && one->owner == player_house &&
                 one->type == type && (state < 0 || one->state == state);
    }
    return count;
}

static int units(int type)
{
    int count = 0;

    if (!unit_pool) return 0;
    for (int i = 0; i < unit_list_count; i++) {
        const struct Unit *one = unit_list[i];

        count += one && (one->flags & USED) && one->owner == player_house && one->type == type;
    }
    return count;
}

/* The place on the screen of the player's first unit of a type that is on
 * the map and in the view of 15 by 10 tiles; returns how many there are. */
static int place(int type, int *x, int *y)
{
    int count = 0;

    if (!unit_pool || !ui_mode) return 0;
    for (int i = 0; i < unit_list_count; i++) {
        const struct Unit *one = unit_list[i];
        int across, down;

        if (!one || (one->flags & (USED | OFF_MAP)) != USED || one->owner != player_house || one->type != type)
            continue;
        across = (position_x(one->position) - (tile_x(view_origin) << 8)) / 16;
        down = (position_y(one->position) - (tile_y(view_origin) << 8)) / 16 + 40;
        if (across < 0 || across >= 240 || down < 40 || down >= 200) continue;
        if (!count++ && x) *x = across, *y = down;
    }
    return count;
}

/* The number of the question about the manual that waits for an answer, 0
 * when none does. mentat_manual_questions keeps the table in the voice
 * buffer and the text of the question at its end; several questions have the
 * same words, so the picture opened last has to be the right one too. */
static int question(char *answer)
{
    const char *asked;
    char text[1000];
    int count;

    if (!mentat_hold || !audio_voice_buffer) return 0;
    asked = (const char *)audio_voice_buffer + audio_voice_capacity - 1000;
    text_decode(text_at(audio_voice_buffer, 0), text);
    count = atoi(text);
    for (int i = QUESTION; i < QUESTION + 3 * count; i += 3) {
        text_decode(text_at(audio_voice_buffer, i), text);
        if (strcmp(text, asked)) continue;
        text_decode(text_at(audio_voice_buffer, i + 1), text);
        if (file_slots[0].catalogue_index < 0 ||
            strcasecmp(text, file_catalogue[file_slots[0].catalogue_index].name)) continue;
        if (answer) text_decode(text_at(audio_voice_buffer, i + 2), answer);
        return i;
    }
    return 0;
}

static bool value(const char *name, int32_t *result)
{
    int type;

    if (!strcmp(name, "mission")) *result = scenario_number;
    else if (!strcmp(name, "house")) *result = player_house;
    else if (!strcmp(name, "level")) *result = campaign_level;
    else if (!strcmp(name, "mode")) *result = ui_mode;
    else if (!strcmp(name, "credits")) *result = credit_visible;
    else if (!strcmp(name, "asked")) *result = question(0) != 0;
    else if (!strncmp(name, "built", 5) && (type = atoi(name + 5)) < 19) *result = structures(type, -1);
    else if (!strncmp(name, "ready", 5) && (type = atoi(name + 5)) < 19) *result = structures(type, READY);
    else if (!strncmp(name, "units", 5) && (type = atoi(name + 5)) < 27) *result = units(type);
    else if (!strncmp(name, "seen", 4) && (type = atoi(name + 4)) < 27) *result = place(type, 0, 0);
    else return false;
    return true;
}

static void line(char *out, int room)
{
    int at = snprintf(out, room, "mission=%d house=%d level=%d mode=%d asked=%d built=", scenario_number,
                      player_house, campaign_level, ui_mode, question(0) != 0);

    for (int type = 0; type < 19 && at < room; type++)
        if (structures(type, -1)) at += snprintf(out + at, room - at, "%d:%d,", type, structures(type, -1));
    if (at < room) at += snprintf(out + at, room - at, " units=");
    for (int type = 0; type < 27 && at < room; type++)
        if (units(type)) at += snprintf(out + at, room - at, "%d:%d,", type, units(type));
    if (at < room) at += snprintf(out + at, room - at, " at=");
    for (int i = 0, named = 0; unit_pool && i < unit_list_count && named < 20 && at < room; i++) {
        const struct Unit *one = unit_list[i];

        if (!one || (one->flags & (USED | OFF_MAP)) != USED || one->owner != player_house) continue;
        at += snprintf(out + at, room - at, "%d%s@%d.%d,", one->type, one == selected_unit ? "*" : "",
                       position_x(one->position) >> 8, position_y(one->position) >> 8);
        named++;
    }
}

static bool answer(char *out)
{
    return question(out) != 0;
}

static bool where(int type, int *x, int *y)
{
    return place(type, x, y) != 0;
}

/* THE STATE. A sum of what the game is in, for "frame": two runs that print
 * the same sum have the same game, also where the screen does not show it.
 * In it are what a saved game holds (savegame.c: the scenario and the
 * variables of INFO, every tile, the records of houses, units, structures
 * and teams), the records of the animations on the map, both random
 * generators, the three clocks and the times at which the passes are due
 * next. Whole pools are taken, also the records that are free: what a dead
 * unit left behind is state too.
 *
 * No address of this machine is in it. A pointer to a record counts as the
 * number of the record, -1 for none; the position of a script as the number
 * of the word in its program, as save_pc writes it, and which of the three
 * programs it is (-1: it does not run, -2: it points elsewhere); of the
 * stream of an animation only whether there is one,
 * its place is the record's cursor. The records are packed and are taken
 * byte for byte, so the sum is that of a machine with the low byte first. */
enum { UNITS = 102, STRUCTURES = 80 + 1, TEAMS = 16, HOUSES = 6, STAMPS = 110, TILES = 4096 }; /* unit.h, map.h, team.h */

static uint64_t sum;

static void add(const void *data, __SIZE_TYPE__ bytes)
{
    const uint8_t *from = data;

    while (bytes--) sum = (sum ^ *from++) * 0x100000001b3u; /* FNV-1a */
}

static void add_number(int32_t value) { add(&value, sizeof value); }

/* A record that is free, or a pool that the game has given back (the finale),
 * holds what was left there: its pointers are compared, never followed. */
static void add_script(const struct Script *script)
{
    const struct ScriptImage *const known[] = {&unit_script, &build_script, &team_script};
    int32_t which = script->image ? 4 : 0, word = script->instruction ? -2 : -1;

    for (int i = 0; i < 3; i++)
        if (script->image == known[i]) which = i + 1;
    if (which >= 1 && which <= 3 && script->instruction && known[which - 1]->data) {
        __UINTPTR_TYPE__ bytes = (__UINTPTR_TYPE__)script->instruction - (__UINTPTR_TYPE__)known[which - 1]->data;

        if (!(bytes & 1) && bytes / 2 <= known[which - 1]->data_word_count) word = (int32_t)(bytes / 2);
    }
    add_number(word);
    add_number(which);
    add(&script->result, sizeof *script - __builtin_offsetof(struct Script, result));
}

/* The records of a pool: what stands before the script, the script, the rest. */
#define ADD_POOL(pool, count) do { \
        add_number((pool) != 0); \
        for (int i = 0; (pool) && i < (count); i++) { \
            add(&(pool)[i], __builtin_offsetof(__typeof__(*(pool)), script)); \
            add_script(&(pool)[i].script); \
            add((const uint8_t *)&(pool)[i].script + sizeof(struct Script), \
                sizeof *(pool) - __builtin_offsetof(__typeof__(*(pool)), script) - sizeof(struct Script)); \
        } \
    } while (0)
#define ADD(variable) add(&(variable), sizeof(variable))
/* The number of the record that a pointer names: its place in the pool. */
#define INDEX(record, pool, count) add_number(!(record) ? -1 : (pool) && (record) >= (pool) && \
        (record) < (pool) + (count) ? (int32_t)((record) - (pool)) : -2)

static uint64_t state(void)
{
    sum = 0xcbf29ce484222325u;
    ADD(scenario);
    ADD(credit_start_limit); ADD(view_origin); ADD(selection_shown_tile); ADD(selection_saved_tile);
    ADD(ui_mode); ADD(ui_mode_wanted); ADD(placement_type); ADD(order_action); ADD(region_chosen);
    ADD(scenario_number); ADD(campaign_level); ADD(hints_shown); ADD(scenario_start_ticks);
    ADD(starport_stock); ADD(missile_countdown); ADD(player_house); ADD(credit_visible);
    INDEX(placement_structure, structure_pool, STRUCTURES); INDEX(selected_unit, unit_pool, UNITS);
    INDEX(order_unit, unit_pool, UNITS); INDEX(missile_unit, unit_pool, UNITS);
    ADD(house_count); ADD(structure_count); ADD(team_count); ADD(unit_list_count);

    add_number(map_records != 0);
    if (map_records) add(map_records, TILES * sizeof *map_records);
    ADD(ground_images);
    add_number(house_pool != 0);
    if (house_pool) add(house_pool, HOUSES * sizeof *house_pool);
    ADD_POOL(unit_pool, UNITS);
    ADD_POOL(structure_pool, STRUCTURES);
    ADD_POOL(team_pool, TEAMS);
    add_number(image_stamp_records != 0);
    for (int i = 0; image_stamp_records && i < STAMPS; i++) {
        const struct Stamp *one = &image_stamp_records[i];

        ADD(one->deadline); ADD(one->kind); ADD(one->owner); ADD(one->cursor); ADD(one->image_kind);
        add_number(one->stream != 0);
        ADD(one->position);
    }

    ADD(random_generator_state);
    add_number((int32_t)dos_rand_state());
    ADD(clock_ticks); ADD(clock_ui_ticks); ADD(clock_game_ticks); ADD(clock_countdown);
    ADD(tick_house); ADD(tick_power); ADD(tick_starport); ADD(tick_reinforcement); ADD(tick_missile);
    ADD(tick_available); ADD(tick_unit_move); ADD(tick_unit_rotate); ADD(tick_unit_blink);
    ADD(tick_unit_target); ADD(tick_unit_script); ADD(tick_unit_frame); ADD(tick_unit_deviation);
    return sum;
}

static const HostFacts facts = {value, line, answer, where, state};

__attribute__((constructor)) static void offer(void) { host_facts = &facts; }
