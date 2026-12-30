/* The battles behind the menu: the scenarios, and the picture of a field
 * wider than the view of the game. As facts.c this file sees the
 * declarations of the translated game; it is in the engine of v1.0 only.
 *
 * THE START. The original has a switch that nothing turns on, menu_skip: no
 * introduction, no menu, no briefing. The house is then still asked for,
 * unless player_house has a value: initialize_game sets it to -1, waits for a
 * fade and asks. backdrop_game_playing gives it one in between.
 *
 * THE FIELD. map_render composes the view on PAGE_BACK and is asked twenty
 * times to paint all of it, each time from another corner (0.05 ms each).
 * What it reads of the view and the selection is put back afterwards. The
 * marks that say what has changed are lost, so the picture on the game's own
 * screen is not right any more; nobody sees it.
 *
 * THE SCENARIOS are ours. The file of one is put together here at run time
 * from tables of numbers and the names that the program has for units. */
#include "dos_lower.h"
#include "dos_library.h"
#include "dune2_lowered.h"
#include "backdrop_game.h"

#undef sprintf
int vsnprintf(char *, __SIZE_TYPE__, const char *, va_list);
void *memcpy(void *, const void *, __SIZE_TYPE__);
extern uint32_t dos_cycles; /* cost.h */

enum { USED = 1, SIDE = 64, VIEW_WIDTH = 240, VIEW_HEIGHT = 160, LINE = 320, TOP = 40, BACK_PAGE = 2 };

/* A row of units or structures: count of them from x, y in steps. */
typedef struct {
    int8_t house, type;
    int8_t x, y, count, step_x, step_y;
    uint8_t facing; /* 0 north, 64 east */
    int8_t action;
} Row;

typedef struct {
    int seed, player;
    BackdropPlace place;
    const Row *units;
    int unit_rows;
    const Row *structures;
    int structure_rows;
} Battle;

#define ROWS(rows) rows, sizeof rows / sizeof *rows
#define HUNT ACTION_HUNT
#define GUARD ACTION_GUARD

enum { NORTH = 0, EAST = 64, SOUTH = 128, WEST = 192, H = HOUSE_HARKONNEN, A = HOUSE_ATREIDES, O = HOUSE_ORDOS, F = HOUSE_FREMEN,
       S = HOUSE_SARDAUKAR };

/* A base of the Harkonnen, with the Ordos in the south and the north-east and
 * the Atreides in the east, whose own base is attacked. The menu covers the
 * left half of the picture, so there is most to see in the right one. */
static const Row base_structures[] = {
    {H, STRUCTURE_CONSTRUCTION_YARD, 25, 29, 1, 0, 0, 0, 0},
    {H, STRUCTURE_WINDTRAP, 23, 27, 4, 2, 0, 0, 0},
    {H, STRUCTURE_WINDTRAP, 23, 29, 1, 0, 0, 0, 0},
    {H, STRUCTURE_STARPORT, 20, 23, 1, 0, 0, 0, 0},
    {H, STRUCTURE_LIGHT_FACTORY, 23, 23, 1, 0, 0, 0, 0},
    {H, STRUCTURE_HEAVY_FACTORY, 25, 23, 1, 0, 0, 0, 0},
    {H, STRUCTURE_HI_TECH, 28, 23, 1, 0, 0, 0, 0},
    {H, STRUCTURE_PALACE, 20, 26, 1, 0, 0, 0, 0},
    {H, STRUCTURE_OUTPOST, 23, 25, 1, 0, 0, 0, 0},
    {H, STRUCTURE_REPAIR, 25, 25, 1, 0, 0, 0, 0},
    {H, STRUCTURE_REFINERY, 28, 25, 1, 0, 0, 0, 0},
    {H, STRUCTURE_SILO, 27, 29, 1, 0, 0, 0, 0},
    {H, STRUCTURE_WOR, 29, 29, 1, 0, 0, 0, 0},
    {H, STRUCTURE_ROCKET_TURRET, 19, 23, 2, 0, 7, 0, 0},
    {H, STRUCTURE_TURRET, 20, 31, 1, 0, 0, 0, 0},
    {A, STRUCTURE_CONSTRUCTION_YARD, 41, 34, 1, 0, 0, 0, 0},
    {A, STRUCTURE_WINDTRAP, 43, 34, 3, 2, 0, 0, 0},
    {A, STRUCTURE_HEAVY_FACTORY, 41, 36, 1, 0, 0, 0, 0},
    {A, STRUCTURE_REFINERY, 44, 36, 1, 0, 0, 0, 0},
    {A, STRUCTURE_OUTPOST, 47, 36, 1, 0, 0, 0, 0},
    {A, STRUCTURE_ROCKET_TURRET, 49, 34, 2, 0, 3, 0, 0},
    {O, STRUCTURE_CONSTRUCTION_YARD, 56, 16, 1, 0, 0, 0, 0},
    {O, STRUCTURE_WINDTRAP, 58, 16, 2, 2, 0, 0, 0},
    {O, STRUCTURE_LIGHT_FACTORY, 56, 18, 1, 0, 0, 0, 0},
    {O, STRUCTURE_BARRACKS, 58, 18, 1, 0, 0, 0, 0},
    {O, STRUCTURE_ROCKET_TURRET, 55, 16, 2, 0, 3, 0, 0},
};
static const Row base_units[] = {
    {H, UNIT_TANK, 32, 20, 3, 0, 4, EAST, HUNT},
    {H, UNIT_SIEGE_TANK, 33, 22, 3, 0, 4, EAST, HUNT},
    {H, UNIT_DEVASTATOR, 32, 23, 2, 0, 5, EAST, HUNT},
    {H, UNIT_LAUNCHER, 31, 24, 2, 0, 4, EAST, HUNT},
    {A, UNIT_TANK, 40, 19, 4, 0, 3, WEST, HUNT},
    {A, UNIT_SONIC_TANK, 42, 20, 2, 0, 6, WEST, HUNT},
    {A, UNIT_SIEGE_TANK, 41, 23, 3, 0, 3, WEST, HUNT},
    {H, UNIT_TANK, 20, 33, 3, 4, 0, SOUTH, HUNT},
    {H, UNIT_SIEGE_TANK, 22, 34, 3, 4, 0, SOUTH, HUNT},
    {H, UNIT_QUAD, 21, 35, 3, 4, 0, SOUTH, HUNT},
    {O, UNIT_SIEGE_TANK, 19, 39, 3, 5, 0, NORTH, HUNT},
    {O, UNIT_TANK, 21, 40, 3, 5, 0, NORTH, HUNT},
    {O, UNIT_DEVIATOR, 24, 41, 2, 6, 0, NORTH, HUNT},
    {O, UNIT_RAIDER_TRIKE, 17, 38, 3, 6, 0, NORTH, HUNT},
    {H, UNIT_TANK, 45, 13, 4, 0, 2, EAST, HUNT},
    {H, UNIT_SIEGE_TANK, 44, 14, 2, 0, 4, EAST, HUNT},
    {H, UNIT_TROOPERS, 46, 12, 3, 0, 3, EAST, HUNT},
    {O, UNIT_TANK, 51, 13, 3, 0, 3, WEST, HUNT},
    {O, UNIT_SIEGE_TANK, 53, 12, 3, 0, 3, WEST, HUNT},
    {O, UNIT_TROOPERS, 50, 14, 3, 0, 2, WEST, HUNT},
    {H, UNIT_TANK, 54, 31, 4, 0, 3, WEST, HUNT},
    {H, UNIT_SIEGE_TANK, 55, 33, 3, 0, 3, WEST, HUNT},
    {H, UNIT_DEVASTATOR, 56, 32, 2, 0, 5, WEST, HUNT},
    {H, UNIT_QUAD, 44, 42, 2, 3, 0, NORTH, HUNT},
    {H, UNIT_LAUNCHER, 57, 34, 2, 0, 4, WEST, HUNT},
    {A, UNIT_TANK, 50, 32, 3, 0, 3, EAST, HUNT},
    {A, UNIT_SIEGE_TANK, 51, 33, 2, 0, 4, EAST, HUNT},
    {A, UNIT_LAUNCHER, 49, 33, 2, 0, 5, EAST, HUNT},
    {A, UNIT_QUAD, 45, 39, 3, 2, 0, SOUTH, HUNT},
};

/* The Ordos on a rock in the middle, with the enemy on all sides. */
static const Row rock_structures[] = {
    {O, STRUCTURE_CONSTRUCTION_YARD, 25, 28, 1, 0, 0, 0, 0},
    {O, STRUCTURE_WINDTRAP, 27, 28, 2, 2, 0, 0, 0},
    {O, STRUCTURE_HEAVY_FACTORY, 31, 28, 1, 0, 0, 0, 0},
    {O, STRUCTURE_REFINERY, 25, 30, 1, 0, 0, 0, 0},
    {O, STRUCTURE_IX, 28, 30, 1, 0, 0, 0, 0},
    {O, STRUCTURE_BARRACKS, 30, 30, 1, 0, 0, 0, 0},
    {O, STRUCTURE_OUTPOST, 32, 30, 1, 0, 0, 0, 0},
    {O, STRUCTURE_PALACE, 22, 29, 1, 0, 0, 0, 0},
    {O, STRUCTURE_ROCKET_TURRET, 24, 27, 2, 11, 0, 0, 0},
    {O, STRUCTURE_ROCKET_TURRET, 24, 32, 2, 11, 0, 0, 0},
    {A, STRUCTURE_CONSTRUCTION_YARD, 7, 36, 1, 0, 0, 0, 0},
    {A, STRUCTURE_WINDTRAP, 9, 36, 3, 2, 0, 0, 0},
    {A, STRUCTURE_LIGHT_FACTORY, 7, 38, 1, 0, 0, 0, 0},
    {A, STRUCTURE_REFINERY, 9, 38, 1, 0, 0, 0, 0},
    {A, STRUCTURE_ROCKET_TURRET, 15, 36, 2, 0, 3, 0, 0},
    {H, STRUCTURE_CONSTRUCTION_YARD, 46, 13, 1, 0, 0, 0, 0},
    {H, STRUCTURE_WINDTRAP, 48, 13, 3, 2, 0, 0, 0},
    {H, STRUCTURE_HEAVY_FACTORY, 43, 13, 1, 0, 0, 0, 0},
    {H, STRUCTURE_REFINERY, 54, 13, 1, 0, 0, 0, 0},
    {H, STRUCTURE_ROCKET_TURRET, 45, 15, 2, 8, 0, 0, 0},
};
static const Row rock_units[] = {
    {O, UNIT_SIEGE_TANK, 21, 24, 3, 0, 4, WEST, HUNT},
    {O, UNIT_TANK, 20, 25, 3, 0, 4, WEST, HUNT},
    {O, UNIT_DEVIATOR, 22, 26, 2, 0, 6, WEST, HUNT},
    {O, UNIT_RAIDER_TRIKE, 19, 26, 2, 0, 5, WEST, HUNT},
    {A, UNIT_TANK, 14, 23, 4, 0, 3, EAST, HUNT},
    {A, UNIT_SIEGE_TANK, 13, 24, 3, 0, 4, EAST, HUNT},
    {A, UNIT_SONIC_TANK, 12, 26, 2, 0, 5, EAST, HUNT},
    {A, UNIT_TROOPERS, 15, 24, 3, 0, 4, EAST, HUNT},
    {O, UNIT_SIEGE_TANK, 38, 22, 3, 3, 0, NORTH, HUNT},
    {O, UNIT_TANK, 37, 23, 4, 3, 0, NORTH, HUNT},
    {O, UNIT_LAUNCHER, 39, 24, 2, 5, 0, NORTH, HUNT},
    {O, UNIT_TROOPERS, 38, 21, 3, 3, 0, NORTH, HUNT},
    {H, UNIT_TANK, 38, 17, 4, 3, 0, SOUTH, HUNT},
    {H, UNIT_SIEGE_TANK, 39, 16, 3, 4, 0, SOUTH, HUNT},
    {H, UNIT_DEVASTATOR, 41, 18, 2, 5, 0, SOUTH, HUNT},
    {H, UNIT_TROOPERS, 40, 19, 3, 3, 0, SOUTH, HUNT},
    {O, UNIT_TANK, 44, 32, 4, 0, 3, EAST, HUNT},
    {O, UNIT_SIEGE_TANK, 43, 33, 3, 0, 3, EAST, HUNT},
    {O, UNIT_QUAD, 45, 34, 2, 0, 4, EAST, HUNT},
    {H, UNIT_TANK, 51, 32, 3, 0, 3, WEST, HUNT},
    {H, UNIT_SIEGE_TANK, 52, 33, 3, 0, 3, WEST, HUNT},
    {H, UNIT_LAUNCHER, 54, 32, 2, 0, 5, WEST, HUNT},
    {H, UNIT_QUAD, 50, 34, 2, 0, 4, WEST, HUNT},
    {O, UNIT_TANK, 22, 38, 3, 3, 0, SOUTH, HUNT},
    {O, UNIT_TROOPERS, 23, 37, 3, 3, 0, SOUTH, HUNT},
    {A, UNIT_TANK, 21, 43, 3, 3, 0, NORTH, HUNT},
    {A, UNIT_QUAD, 23, 44, 3, 3, 0, NORTH, HUNT},
    {A, UNIT_TROOPERS, 22, 42, 2, 4, 0, NORTH, HUNT},
};

/* The Atreides against the Sardaukar and the Harkonnen, most of it on sand. */
static const Row sand_structures[] = {
    {A, STRUCTURE_CONSTRUCTION_YARD, 18, 26, 1, 0, 0, 0, 0},
    {A, STRUCTURE_WINDTRAP, 20, 26, 2, 2, 0, 0, 0},
    {A, STRUCTURE_HEAVY_FACTORY, 17, 28, 1, 0, 0, 0, 0},
    {A, STRUCTURE_REFINERY, 20, 28, 1, 0, 0, 0, 0},
    {A, STRUCTURE_OUTPOST, 18, 24, 1, 0, 0, 0, 0},
    {A, STRUCTURE_WINDTRAP, 20, 24, 1, 0, 0, 0, 0},
    {A, STRUCTURE_ROCKET_TURRET, 24, 25, 2, 0, 3, 0, 0},
    {A, STRUCTURE_TURRET, 25, 26, 2, 0, 1, 0, 0},
    {H, STRUCTURE_CONSTRUCTION_YARD, 41, 41, 1, 0, 0, 0, 0},
    {H, STRUCTURE_WINDTRAP, 43, 41, 3, 2, 0, 0, 0},
    {H, STRUCTURE_HEAVY_FACTORY, 41, 43, 1, 0, 0, 0, 0},
    {H, STRUCTURE_ROCKET_TURRET, 40, 40, 2, 9, 0, 0, 0},
    {S, STRUCTURE_BARRACKS, 48, 17, 1, 0, 0, 0, 0},
    {S, STRUCTURE_WINDTRAP, 48, 19, 2, 0, 2, 0, 0},
    {S, STRUCTURE_ROCKET_TURRET, 47, 18, 2, 0, 4, 0, 0},
};
static const Row sand_units[] = {
    {A, UNIT_TANK, 30, 20, 4, 0, 3, EAST, HUNT},
    {A, UNIT_SIEGE_TANK, 29, 22, 3, 0, 3, EAST, HUNT},
    {A, UNIT_SONIC_TANK, 28, 21, 3, 0, 4, EAST, HUNT},
    {A, UNIT_LAUNCHER, 27, 23, 2, 0, 5, EAST, HUNT},
    {A, UNIT_TROOPERS, 31, 21, 3, 0, 3, EAST, HUNT},
    {S, UNIT_TANK, 37, 20, 4, 0, 3, WEST, HUNT},
    {S, UNIT_TROOPERS, 36, 21, 4, 0, 3, WEST, HUNT},
    {S, UNIT_SIEGE_TANK, 39, 22, 3, 0, 3, WEST, HUNT},
    {S, UNIT_LAUNCHER, 41, 21, 2, 0, 6, WEST, HUNT},
    {A, UNIT_TANK, 33, 34, 4, 2, 0, SOUTH, HUNT},
    {A, UNIT_SIEGE_TANK, 34, 33, 3, 3, 0, SOUTH, HUNT},
    {A, UNIT_QUAD, 32, 35, 4, 3, 0, SOUTH, HUNT},
    {A, UNIT_TRIKE, 33, 36, 3, 3, 0, SOUTH, HUNT},
    {H, UNIT_TANK, 33, 40, 4, 2, 0, NORTH, HUNT},
    {H, UNIT_SIEGE_TANK, 34, 41, 2, 4, 0, NORTH, HUNT},
    {H, UNIT_DEVASTATOR, 37, 42, 2, 4, 0, NORTH, HUNT},
    {H, UNIT_QUAD, 32, 39, 4, 3, 0, NORTH, HUNT},
    {A, UNIT_TANK, 24, 13, 3, 3, 0, NORTH, HUNT},
    {A, UNIT_QUAD, 25, 14, 3, 3, 0, NORTH, HUNT},
    {A, UNIT_TROOPERS, 26, 15, 2, 4, 0, NORTH, HUNT},
    {S, UNIT_TANK, 50, 29, 3, 0, 3, WEST, HUNT},
    {S, UNIT_QUAD, 49, 30, 3, 0, 3, WEST, HUNT},
    {A, UNIT_TANK, 45, 30, 3, 0, 3, EAST, HUNT},
    {A, UNIT_TRIKE, 46, 31, 2, 0, 3, EAST, HUNT},
    {H, UNIT_TROOPERS, 24, 9, 3, 3, 0, SOUTH, HUNT},
    {H, UNIT_TANK, 25, 8, 3, 3, 0, SOUTH, HUNT},
    {F, UNIT_SANDWORM, 36, 28, 1, 0, 0, NORTH, ACTION_AMBUSH},
};

static const Battle scenarios[] = {
    {2774, H, {8, 1, 75}, ROWS(base_units), ROWS(base_structures)},
    {5083, O, {11, 1, 100}, ROWS(rock_units), ROWS(rock_structures)},
    {328, A, {8, 1, 100}, ROWS(sand_units), ROWS(sand_structures)},
};
const int backdrop_scenarios = sizeof scenarios / sizeof *scenarios;

static struct {
    char *text;
    int room, used;
} out;

static void add(const char *format, ...)
{
    va_list arguments;

    va_start(arguments, format);
    if (out.used < out.room)
        out.used += vsnprintf(out.text + out.used, (__SIZE_TYPE__)(out.room - out.used), format, arguments);
    va_end(arguments);
}

int backdrop_scenario(int number, char *text, int room, BackdropPlace *place)
{
    const Battle *one = &scenarios[number % backdrop_scenarios];
    int id = 0;

    out.text = text, out.room = room, out.used = 0;
    /* No flags of an end: the battle has none of its own. */
    add("[BASIC]\nMapScale=0\nWinFlags=0\nLoseFlags=0\nCursorPos=65\nTacticalPos=65\n");
    add("[MAP]\nSeed=%d\n", one->seed);
    for (int house = 0; house < HOUSE_SARDAUKAR + 1; house++)
        add("[%s]\nBrain=%s\nCredits=1000\nMaxUnit=%d\n", house_info[house].name,
            house == one->player ? "Human" : "CPU", house == one->player ? 45 : 40);
    add("[UNITS]\n");
    for (const Row *row = one->units; row < one->units + one->unit_rows; row++)
        for (int i = 0; i < row->count; i++)
            add("ID%d=%s,%s,256,%d,%d,%s\n", ++id, house_info[row->house].name, unit_types[row->type].name,
                (row->y + i * row->step_y) * SIDE + row->x + i * row->step_x, row->facing,
                action_types[row->action].name);
    add("[STRUCTURES]\n");
    id = 0;
    for (const Row *row = one->structures; row < one->structures + one->structure_rows; row++)
        for (int i = 0; i < row->count; i++)
            add("ID%d=%s,%s,256,%d\n", id++, house_info[row->house].name, structure_types[row->type].name,
                (row->y + i * row->step_y) * SIDE + row->x + i * row->step_x);
    *place = one->place;
    return out.used < room ? out.used : -1;
}

void backdrop_game_prepare(void)
{
    menu_skip = 1;
}

bool backdrop_game_playing(void)
{
    /* The file is SCENH001.INI for every scenario; the house of the player
     * is the one that it calls human. */
    if (player_house == -1) player_house = HOUSE_HARKONNEN;
    return ui_mode == UI_MODE_IDLE;
}

void backdrop_game_uncover(void)
{
    for (int tile = 0; tile < SIDE * SIDE; tile++) Map_Cell((int16_t)tile, player_house);
}

/* A battle needs three units in each of two houses. */
bool backdrop_game_over(void)
{
    int count[HOUSE_TYPES] = {0}, fighting = 0;

    for (int i = 0; i < unit_list_count; i++) {
        const struct Unit *one = unit_list[i];

        if (one && one->flags & USED && one->owner >= 0 && one->owner < HOUSE_TYPES &&
            one->type >= UNIT_INFANTRY && one->type <= UNIT_QUAD)
            count[(int)one->owner]++;
    }
    for (int i = 0; i < HOUSE_TYPES; i++) fighting += count[i] >= 3;
    return fighting < 2;
}

void backdrop_game_draw(int top, uint8_t *pixels, uint8_t *colors)
{
    struct Unit *unit = selected_unit;
    uint16_t origin = view_origin, wanted = view_wanted;
    int16_t blinks = view_text_blinks, redraw = selection_frame_redraw;
    uint32_t cycles = dos_cycles;

    selected_unit = 0;
    selection_frame_redraw = 0;
    view_text_blinks = 0;
    for (int down = 0; down < BACKDROP_HEIGHT; down += VIEW_HEIGHT)
        for (int across = 0; across < BACKDROP_WIDTH; across += VIEW_WIDTH) {
            const uint8_t *from;

            /* The last view of a row ends with the map. */
            if (across > BACKDROP_WIDTH - VIEW_WIDTH) across = BACKDROP_WIDTH - VIEW_WIDTH;
            view_origin = view_wanted = (top + down / 16) * SIDE + across / 16;
            minimap_queue_count = 0; /* it would be drawn on the back page too */
            map_render(1, 0, 1);
            from = (const uint8_t *)resource_slot(BACK_PAGE) + TOP * LINE;
            for (int line = 0; line < VIEW_HEIGHT; line++)
                memcpy(pixels + (down + line) * BACKDROP_WIDTH + across, from + line * LINE, VIEW_WIDTH);
        }
    memcpy(colors, palette_active, 768);
    selected_unit = unit;
    view_origin = origin;
    view_wanted = wanted;
    view_text_blinks = blinks;
    selection_frame_redraw = redraw;
    dos_cycles = cycles; /* the game is not to pay for this */
}
