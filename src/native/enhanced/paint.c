// The map of a match with its units and buildings, and the marks on it. Which
// images a unit has, and how they turn with it, is from map_render in
// src/dune2-v107/game/mapview.c.
#include "view.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

// In the colours of the game.
enum { BLACK = 12, MARK = 15, HOUSE_FIRST = 144, HOUSE_LAST = 152, HOUSE_STEP = 16 };
enum { STEP_TICKS = 10 }; // of an image of somebody walking

typedef struct {
    int body, weapon; // sprite numbers of v1.07; weapon 0: none
    int foot;         // images for each heading of a unit on foot, or 0
} Look;
static const Look looks[UNIT_TYPES] = {
    [UNIT_INFANTRY] = {329, 0, 4},   [UNIT_TROOPERS] = {341, 0, 4},
    [UNIT_SOLDIER] = {311, 0, 3},    [UNIT_TROOPER] = {320, 0, 3},
    [UNIT_LAUNCHER] = {111, 146, 0}, [UNIT_DEVIATOR] = {111, 146, 0},
    [UNIT_TANK] = {111, 116, 0},     [UNIT_SIEGE_TANK] = {121, 126, 0},
    [UNIT_DEVASTATOR] = {131, 136, 0}, [UNIT_SONIC_TANK] = {111, 141, 0},
    [UNIT_TRIKE] = {243, 0, 0},      [UNIT_RAIDER_TRIKE] = {243, 0, 0},
    [UNIT_QUAD] = {238, 0, 0},       [UNIT_HARVESTER] = {248, 0, 0},
    [UNIT_MCV] = {253, 0, 0},        [UNIT_SABOTEUR] = {301, 0, 3}};

int whole(double value) { return (int)floor(value); }

void unit_dot(const Match *m, const Unit *u, double fraction, int *x, int *y) {
    (void)m;
    *x = whole((u->old_x + (u->x - u->old_x) * fraction) * TILE_DOTS / TILE + .5);
    *y = whole((u->old_y + (u->y - u->old_y) * fraction) * TILE_DOTS / TILE + .5);
}

// That of its house; the next players with the same one get those of the three
// houses that nobody plays, so that no two of up to four are the same.
int color_of(const Match *m, int player) {
    enum { PLAYED = 3, COLORS = 6 };
    if (player < 0 || player >= m->player_count)
        return player;
    unsigned taken = 0;
    int color = 0;
    for (int i = 0; i <= player; i++) {
        color = (int)m->players[i].house;
        if (taken >> color & 1)
            color = (color + PLAYED) % COLORS;
        for (int tries = 0; tries < PLAYED && taken >> color & 1; tries++)
            color = PLAYED + (color + 1) % PLAYED;
        taken |= 1u << color;
    }
    return color;
}

void paint_sprite(Surface s, const Art *art, int number, int x, int y, unsigned flip, int house) {
    const Shape *shape = art->sprites + number;
    if (!shape->pixels)
        return;
    const int change = art->of_house[number] ? house * HOUSE_STEP : 0;
    x -= shape->width / 2;
    y -= shape->height / 2;
    for (int row = 0; row < shape->height; row++)
        for (int column = 0; column < shape->width; column++) {
            const int from_x = flip & 2 ? shape->width - 1 - column : column;
            const int from_y = flip & 1 ? shape->height - 1 - row : row;
            const int c = shape->pixels[from_y * shape->width + from_x];
            if (c)
                dot(s, x + column, y + row, c >= HOUSE_FIRST && c <= HOUSE_LAST ? c + change : c);
        }
}

void paint_over(Surface s, const Art *art, int tile, int x, int y, int house) {
    for (int i = 0; i < TILE_DOTS * TILE_DOTS; i++) {
        const int c = art->tiles[tile][i];
        if (c)
            dot(s, x + i % TILE_DOTS, y + i / TILE_DOTS,
                c >= HOUSE_FIRST && c <= HOUSE_LAST ? c + house * HOUSE_STEP : c);
    }
}

static void paint_weapon(Surface s, const Art *art, const Unit *u, int x, int y, int house) {
    const int heading = (uint8_t)(u->aim + 16) / 32;
    static const int8_t siege[8][2] = {{0, -5}, {0, -5}, {2, -3}, {2, -1},
                                       {-1, -3}, {-2, -1}, {-2, -3}, {-1, -5}};
    static const int8_t devastator[8][2] = {{0, -4}, {-1, -3}, {2, -4}, {0, -3},
                                            {-1, -3}, {0, -3}, {-2, -4}, {1, -3}};
    switch (u->type) {
    case UNIT_SONIC_TANK: y -= 2; break;
    case UNIT_LAUNCHER:
    case UNIT_DEVIATOR: y -= 3; break;
    case UNIT_SIEGE_TANK:
        x += siege[heading][0];
        y += siege[heading][1];
        break;
    case UNIT_DEVASTATOR:
        x += devastator[heading][0];
        y += devastator[heading][1];
        break;
    default: break;
    }
    paint_sprite(s, art, looks[u->type].weapon + (heading > 4 ? 8 - heading : heading), x, y, heading > 4 ? 2 : 0, house);
}

// All that is below it a third darker, one dot to the right and three down.
static void paint_shadow(Surface s, const Art *art, int number, int x, int y, unsigned flip) {
    const Shape *shape = art->sprites + number;
    if (!shape->pixels)
        return;
    x += 1 - shape->width / 2;
    y += 3 - shape->height / 2;
    for (int row = 0; row < shape->height; row++)
        for (int column = 0; column < shape->width; column++) {
            const int from_x = flip & 2 ? shape->width - 1 - column : column;
            const int from_y = flip & 1 ? shape->height - 1 - row : row, to_x = x + column, to_y = y + row;
            if (shape->pixels[from_y * shape->width + from_x] && to_x >= 0 && to_y >= 0 && to_x < s.width && to_y < s.height)
                dot(s, to_x, to_y, art->dark[s.pixels[(size_t)to_y * s.pitch + to_x]]);
        }
}

static void paint_aircraft(Surface s, const Art *art, const Match *m, const Unit *u, int x, int y, bool shadow) {
    enum { CARRYALL = 283, LOADED = 3, THOPTER = 289, WING_TICKS = 5 };
    static const uint8_t turned[8][2] = {{0, 0}, {1, 0}, {2, 0}, {1, 1}, {0, 1}, {1, 3}, {2, 2}, {1, 2}}, wings[4] = {2, 1, 0, 1};
    const uint8_t *way = turned[(uint8_t)(u->facing + 16) / 32];
    const Unit *load = match_unit(m, u->partner);
    const int number = u->type == UNIT_THOPTER ? THOPTER + 3 * way[0] + wings[(m->tick / WING_TICKS + u->id) & 3]
                                               : CARRYALL + way[0] + (load && load->work == WORK_CARRIED ? LOADED : 0);
    if (shadow)
        paint_shadow(s, art, number, x, y, way[1]);
    else
        paint_sprite(s, art, number, x, y, way[1], color_of(m, u->player));
}

// A harvester at work raises dust behind it, but only over spice.
static void paint_dust(Surface s, const Art *art, const Match *m, const Unit *u, int x, int y, int house) {
    enum { DUST = 223, IMAGES = 3, DUST_TICKS = 25 };
    static const int8_t behind[8][2] = {{0, 7}, {-7, 6}, {-14, 1}, {-9, -6}, {0, -9}, {9, -6}, {14, 1}, {7, 6}};
    if (u->type != UNIT_HARVESTER || u->work != WORK_HARVEST || !has_spice(m, u->y / TILE * m->width + u->x / TILE))
        return;
    const int heading = (uint8_t)(u->facing + 16) / 32, turned = heading > 4 ? 8 - heading : heading;
    paint_sprite(s, art, DUST + IMAGES * turned + (int)((m->tick / DUST_TICKS + u->id) % IMAGES),
                 x + behind[heading][0], y + behind[heading][1], heading > 4 ? 2 : 0, house);
}

static void paint_unit(Surface s, const Art *art, const Match *m, const Unit *u, int x, int y) {
    const Look *look = looks + u->type;
    const int house = color_of(m, u->player);
    const int heading = (uint8_t)(u->facing + 16) / 32;
    const bool mirror = heading > 4;
    const int turned = mirror ? 8 - heading : heading; // of 5 images
    if (look->foot) {
        // Three groups: north, all that looks to the side, and south.
        const int group = heading == 0 ? 0 : heading == 4 ? 2 : 1;
        const int step = u->next == NOWHERE ? 0 : (m->tick / STEP_TICKS + u->id) & 3;
        static const int three[4] = {0, 1, 0, 2};
        const int image = look->foot == 3 ? three[step] : step;
        paint_sprite(s, art, look->body + group * look->foot + image, x, y, mirror ? 2 : 0, house);
        return;
    }
    paint_sprite(s, art, look->body + turned, x, y, mirror ? 2 : 0, house);
    paint_dust(s, art, m, u, x, y, house);
    const int smoke_x = x, smoke_y = y - 14;
    if (look->weapon)
        paint_weapon(s, art, u, x, y, house);
    if (2 * u->hitpoints < unit_rules[u->type].hitpoints)
        paint_sprite(s, art, smoke_image(m->tick + 7 * u->id), smoke_x, smoke_y, 0, 0);
}

// Four corners with a dark edge, so that they are seen on every ground.
static void corners(Surface s, Rect r, int arm, int color) {
    for (int pass = 0; pass < 2; pass++)
        for (int side = 0; side < 4; side++) {
            const int sx = side & 1 ? 1 : -1, sy = side & 2 ? 1 : -1;
            const int cx = side & 1 ? r.x + r.w - 1 : r.x, cy = side & 2 ? r.y + r.h - 1 : r.y;
            const Rect flat = {sx < 0 ? cx : cx - arm + 1, cy, arm, 1}, tall = {cx, sy < 0 ? cy : cy - arm + 1, 1, arm};
            if (pass) {
                box(s, flat, color);
                box(s, tall, color);
            } else {
                box(s, (Rect){flat.x - 1, flat.y - 1, flat.w + 2, 3}, BLACK);
                box(s, (Rect){tall.x - 1, tall.y - 1, 3, tall.h + 2}, BLACK);
            }
        }
}

// Four corners, and how much is left of it.
static void paint_mark(Surface s, const Unit *u, int x, int y, int around) {
    enum { HALF = 8, ARM = 4, BAR = 13 };
    corners(s, (Rect){x - HALF, y - HALF, 2 * HALF, 2 * HALF}, ARM, around);
    const int all = unit_rules[u->type].hitpoints, left = (u->hitpoints * BAR + all - 1) / all;
    // Those of the houses: green, and the red of the first one.
    const int color = 2 * u->hitpoints > all ? HOUSE_FIRST + 2 * HOUSE_STEP + 2 : HOUSE_FIRST + 2;
    box(s, (Rect){x - BAR / 2 - 1, y - HALF, BAR + 1, 3}, BLACK);
    box(s, (Rect){x - BAR / 2 - 1, y - HALF + 1, left, 1}, color);
}

// The animations of Classic, from strudata.c: the frames from when a building is in a state.
// After the last one it goes on with the one numbered again.
typedef struct {
    uint8_t count, again, ticks;
    uint8_t frames[7];
} Film;

static const Film *film_of(const Building *b) {
    static const Film lamps = {2, 0, 30, {2, 3}}, outpost = {4, 0, 30, {2, 3, 4, 5}};
    static const Film light = {7, 5, 30, {2, 5, 3, 4, 2, 5, 4}}; // its lamp is green when something is ready
    static const Film comes = {4, 0, 30, {2, 5, 6, 7}}, docked = {2, 0, 30, {8, 9}};
    // A tank rolls out, in the second that it takes to come out. In Classic that takes two,
    // and seldom all of it is seen.
    static const Film heavy = {4, 2, 15, {4, 5, 6, 7}};
    // The dome: half open while something is made, and all of it to let it out.
    static const Film making = {4, 2, 30, {7, 6, 5, 4}};
    static const Film left = {6, 4, 60, {8, 9, 6, 5, 2, 3}}, mends = {2, 0, 60, {2, 3}}, mended = {5, 3, 60, {2, 5, 6, 9, 8}};
    const BuildingState state = b->state;
    switch (b->type) {
    case BUILDING_OUTPOST: return &outpost;
    case BUILDING_LIGHT_FACTORY: return state == BUILDING_READY ? &light : &lamps;
    case BUILDING_HEAVY_FACTORY: return state == BUILDING_READY ? &heavy : &lamps;
    case BUILDING_HI_TECH: return state == BUILDING_READY ? &heavy : state == BUILDING_BUSY ? &making : &lamps;
    case BUILDING_STARPORT:
    case BUILDING_REFINERY: return state == BUILDING_READY ? &docked : state == BUILDING_BUSY ? &comes : &lamps;
    case BUILDING_REPAIR: return state == BUILDING_READY ? &mended : state == BUILDING_BUSY ? &mends : &left;
    default: return &lamps;
    }
}

static int frame_of(const Match *m, const Building *b, int frames) {
    enum { FIRST = 2 };
    if (b->type == BUILDING_TURRET || b->type == BUILDING_ROCKET_TURRET)
        return FIRST + b->aim;
    const Film *film = film_of(b);
    int at = (int)((m->tick - b->state_tick) / film->ticks);
    if (at >= film->count)
        at = film->again + (at - film->again) % (film->count - film->again);
    return film->frames[at] < frames ? film->frames[at] : frames - 1;
}

static bool is_wall(const Match *m, int tile) {
    return tile != NOWHERE && m->tiles[tile].ground == GROUND_WALL;
}

// The picture of a tile; house: of whom its colors are, or NOBODY.
static const uint8_t *tile_picture(const View *v, int at, int *house) {
    const Art *art = v->art;
    const Match *m = v->match;
    const Tile *tile = m->tiles + at;
    *house = NOBODY;
    if (tile->building != NOWHERE && view_knows(v, m->buildings + tile->building)) {
        const Building *b = m->buildings + tile->building;
        const BuildingRule *rule = building_rules + b->type;
        const int part = (at / m->width - b->tile / m->width) * rule->width + at % m->width - b->tile % m->width;
        *house = color_of(m, b->player);
        return art->tiles[art->building[b->type][frame_of(m, b, art->frames[b->type]) * rule->width * rule->height + part]];
    }
    if (tile->ground == GROUND_SLAB)
        return art->tiles[art->slab];
    if (tile->ground == GROUND_BLOOM)
        return art->tiles[art->bloom];
    if (tile->ground == GROUND_WALL) {
        // By the sides that join another wall, 1 north to 8 west (wall_connect in structur.c).
        static const uint8_t joined[16] = {0, 3, 1, 2, 3, 3, 4, 5, 1, 6, 1, 7, 8, 9, 10, 11};
        int sides = 0;
        for (int i = 0; i < 4; i++)
            sides |= is_wall(m, tile_beside(m, at, 2 * i)) << i;
        *house = color_of(m, tile->owner);
        return art->tiles[art->wall[joined[sides]]];
    }
    return art->tiles[art->ground[tile->image]];
}

// Of the colours of the game the one that is the most like it.
static int like(const Art *art, int red, int green, int blue) {
    int best = 0, least = INT32_MAX;
    for (int i = 0; i < 256; i++) {
        const int r = art->colors[i][0] - red, g = art->colors[i][1] - green, b = art->colors[i][2] - blue;
        if (r * r + g * g + b * b < least)
            best = i, least = r * r + g * g + b * b;
    }
    return best;
}

static void bar(Surface s, int x, int y, int width, int part, int all, int color) {
    box(s, (Rect){x - 1, y - 1, width + 2, 4}, BLACK);
    box(s, (Rect){x, y, (int)(((int64_t)part * width + all - 1) / all), 2}, color);
}

// All marks of a building stay on its own tiles, so that they do not lie over what
// is beside it, or is about to be put there.
static Rect own_tiles(const Match *m, const Building *b, int left, int top) {
    const BuildingRule *rule = building_rules + b->type;
    return (Rect){b->tile % m->width * TILE_DOTS - left, b->tile / m->width * TILE_DOTS - top, rule->width * TILE_DOTS,
                  rule->height * TILE_DOTS};
}

static void inner_corners(Surface s, Rect r, int color) {
    corners(s, (Rect){r.x + 1, r.y + 1, r.w - 2, r.h - 2}, r.h > TILE_DOTS ? 8 : 4, color);
}

enum { BADGE = 18, LOW_BADGE = 12 }; // the sides of the sign of a repair; the small one for a turret

// Below the bars.
Rect repair_sign(const Match *m, const Building *b) {
    if (b->hitpoints >= building_rules[b->type].hitpoints)
        return (Rect){0};
    const bool low = building_rules[b->type].height == 1;
    const int side = low ? LOW_BADGE : BADGE;
    return (Rect){b->tile % m->width * TILE_DOTS + (low ? 2 : 4), b->tile / m->width * TILE_DOTS + (low ? 4 : 11), side, side};
}

// A wrench of steel on a round plate with an edge of gold, or of green while it repairs.
// G g b: the edge, from light to dark; f: the plate; w l m d: the steel.
static void paint_badge(Surface s, const Art *art, int x, int y, bool low, bool on) {
    static const char *const large[BADGE] = {
        "......KKKKKK......",
        "....KKGGGGGGKK....",
        "...KGGffffffggK...",
        "..KGGffffffffggK..",
        ".KGGfffffwwfffggK.",
        ".KGfffffwlfffffgK.",
        "KGffffffwlffflffbK",
        "KGffffffwllflmffbK",
        "KGffffffwllllmffbK",
        "KGfffffwllmmdfffbK",
        "KGffffwllmdfffffbK",
        "KGfffwllmdffffffbK",
        ".KgfwllmdffffffbK.",
        ".KggllmdffffffbbK.",
        "..KggmdffffffbbK..",
        "...KggffffffbbK...",
        "....KKbbbbbbKK....",
        "......KKKKKK......"};
    static const char *const little[LOW_BADGE] = {
        "....KKKK....",
        "..KKGGGGKK..",
        ".KGGfwlfggK.",
        ".KGfwlfffgK.",
        "KGffwlfflfbK",
        "KGffwlllmfbK",
        "KGffwllmdfbK",
        "KGfwlmdfffbK",
        ".KwlmdfffbK.",
        ".KlmdfffbbK.",
        "..KKbbbbKK..",
        "....KKKK...."};
    static const char letters[] = "GgbfwlmdK";
    static const uint8_t shades[2][sizeof letters - 1][3] = {
        {{255, 214, 110}, {206, 142, 48}, {112, 66, 22}, {44, 48, 60}, {255, 255, 255}, {200, 206, 216}, {140, 146, 162}, {76, 80, 98}, {0, 0, 0}},
        {{190, 240, 120}, {110, 180, 60}, {40, 90, 30}, {20, 56, 34}, {255, 255, 255}, {200, 206, 216}, {140, 146, 162}, {76, 80, 98}, {0, 0, 0}}};
    int colors[sizeof letters - 1];
    for (size_t i = 0; i < sizeof colors / sizeof *colors; i++)
        colors[i] = like(art, shades[on][i][0], shades[on][i][1], shades[on][i][2]);
    for (int row = 0; row < (low ? LOW_BADGE : BADGE); row++)
        for (const char *at = low ? little[row] : large[row], *from = at; *at; at++)
            if (*at != '.')
                dot(s, x + (int)(at - from), y + row, colors[strchr(letters, *at) - letters]);
}

// How far the work in the buildings of the player is; green: ready to be placed.
static void paint_work(Surface s, const View *v, int left, int top) {
    const Match *m = v->match;
    const int blue = like(v->art, 115, 222, 255), green = like(v->art, 172, 229, 91), red = like(v->art, 255, 87, 70);
    for (int i = 0; i < m->building_count; i++) {
        const Building *b = m->buildings + i;
        if (b->id && b->player == v->player && (b->upgrading || b->queue_count || (b->type == BUILDING_REPAIR && b->inside) || b->type == BUILDING_PALACE)) {
            const Rect r = own_tiles(m, b, left, top);
            bar(s, r.x + 4, r.y + (b->id == v->building ? 8 : 4), r.w - 8, building_done(m, b), 256,
                b->waiting ? red : (b->ready && !b->upgrading) || (b->type == BUILDING_PALACE && !b->due) ? green : blue);
        }
    }
}

// The corners, the hit points, the wrench and the rally point.
static void paint_building_mark(Surface s, const View *v, const Building *b, int left, int top, int around) {
    const Match *m = v->match;
    const BuildingRule *rule = building_rules + b->type;
    const Rect all = own_tiles(m, b, left, top);
    const int x = all.x, y = all.y, w = all.w, h = all.h;
    const int green = like(v->art, 172, 229, 91), red = like(v->art, 255, 87, 70);
    const bool low = h == TILE_DOTS; // no room between the corners
    inner_corners(s, (Rect){x, y, w, h}, around);
    bar(s, x + (low ? 1 : 4), y + (low ? 1 : 4), w - (low ? 2 : 8), b->hitpoints, rule->hitpoints, 2 * b->hitpoints > rule->hitpoints ? green : red);
    if (b->player != v->player)
        return;
    const Rect sign = repair_sign(m, b);
    if (sign.w)
        paint_badge(s, v->art, sign.x - left, sign.y - top, low, b->repairing);
    if (b->rally == NOWHERE)
        return;
    const int to_x = b->rally % m->width * TILE_DOTS + 8 - left, to_y = b->rally / m->width * TILE_DOTS + 9 - top;
    const int dx = to_x - x - w / 2, dy = to_y - y - h / 2, steps = (abs(dx) > abs(dy) ? abs(dx) : abs(dy)) / 6;
    for (int i = 1; i < steps; i++) {
        const int px = x + w / 2 + dx * i / steps, py = y + h / 2 + dy * i / steps;
        if (px < x || py < y || px >= x + w || py >= y + h)
            box(s, (Rect){px, py, 2, 1}, MARK);
    }
    box(s, (Rect){to_x - 1, to_y - 17, 3, 18}, BLACK);
    box(s, (Rect){to_x, to_y - 16, 1, 16}, MARK);
    for (int i = 0; i < 9; i++)
        box(s, (Rect){to_x + 1, to_y - 16 + i, 11 - 2 * abs(i - 4), 1}, like(v->art, 255, 204, 66));
}

// The finished building at the pointer: every other dot of it, and for each
// tile a frame: green, yellow where it lacks a slab, red where it cannot be.
static void paint_placing(Surface s, const View *v, int left, int top) {
    const Building *b = match_building(v->match, v->building);
    int32_t tile;
    if (!v->placing || !b || !b->ready || (tile = placing_tile(v)) == NOWHERE)
        return;
    const Match *m = v->match;
    const BuildingType type = b->queue[0];
    const BuildingRule *rule = building_rules + type;
    const int x = tile % m->width, y = tile / m->width;
    const bool site = building_site(m, type, v->player, x, y) != NO_SITE;
    const bool ground = type == BUILDING_SLAB || type == BUILDING_SLAB4 || type == BUILDING_WALL;
    const int house = color_of(m, v->player);
    for (int j = 0; j < rule->height; j++)
        for (int i = 0; i < rule->width; i++) {
            const int part = j * rule->width + i;
            const int px = (x + i) * TILE_DOTS - left, py = (y + j) * TILE_DOTS - top;
            const uint8_t *picture = v->art->tiles[type == BUILDING_WALL ? v->art->wall[0]
                                                   : ground              ? v->art->slab
                                                                         : v->art->building[type][2 * rule->width * rule->height + part]];
            for (int k = 0; k < TILE_DOTS * TILE_DOTS; k++) {
                const int c = picture[k];
                if ((k + k / TILE_DOTS) & 1)
                    dot(s, px + k % TILE_DOTS, py + k / TILE_DOTS,
                        c >= HOUSE_FIRST && c <= HOUSE_LAST ? c + house * HOUSE_STEP : c);
            }
            const bool open = site && building_tile_open(m, type, x + i, y + j);
            const bool slab = ground || (open && m->tiles[(y + j) * m->width + x + i].ground == GROUND_SLAB);
            const int color = !open  ? like(v->art, 255, 87, 70)
                              : slab ? like(v->art, 172, 229, 91)
                                     : like(v->art, 255, 204, 66);
            frame(s, (Rect){px, py, TILE_DOTS, TILE_DOTS}, color, color);
        }
}

static void paint_ground(Surface s, const View *v, int left, int top) {
    const Art *art = v->art;
    const Match *m = v->match;
    memset(s.pixels, BLACK, (size_t)s.pitch * s.height);
    for (int row = 0; row < m->height; row++) {
        const int y = row * TILE_DOTS - top;
        if (y <= -TILE_DOTS || y >= s.height)
            continue;
        for (int column = 0; column < m->width; column++) {
            const int x = column * TILE_DOTS - left;
            if (x <= -TILE_DOTS || x >= s.width || !view_sees(v, row * m->width + column))
                continue;
            int house;
            const int at = row * m->width + column, mark = m->tiles[at].mark;
            const uint8_t *tile = tile_picture(v, at, &house);
            const int from = x < 0 ? -x : 0;
            const int end = x + TILE_DOTS > s.width ? s.width - x : TILE_DOTS;
            for (int line = 0; line < TILE_DOTS; line++) {
                if (y + line < 0 || y + line >= s.height)
                    continue;
                uint8_t *to = s.pixels + (size_t)(y + line) * s.pitch + x;
                memcpy(to + from, tile + line * TILE_DOTS + from, end - from);
                for (int i = from; house > 0 && i < end; i++)
                    if (to[i] >= HOUSE_FIRST && to[i] <= HOUSE_LAST)
                        to[i] = (uint8_t)(to[i] + house * HOUSE_STEP);
            }
            if (mark) {
                const Ground ground = m->tiles[at].ground;
                const bool rock = ground == GROUND_ROCK || ground == GROUND_MOSTLY_ROCK || ground == GROUND_SLAB;
                paint_over(s, art, mark == MARK_RUIN ? art->ruin : art->crater[rock][mark - MARK_CRATER], x, y, 0);
            }
        }
    }
}

// The sides of a tile where the next one is out of sight, for the pictures of the fog.
static int sides_without(const View *v, int at, bool (*known)(const View *, int)) {
    int sides = 0;
    for (int i = 0; i < 4; i++) {
        const int beside = tile_beside(v->match, at, 2 * i);
        sides |= (beside != NOWHERE && !known(v, beside)) << i;
    }
    return sides;
}

// The ground and the buildings where nobody watches; below the units.
static void paint_grey(Surface s, const View *v, int left, int top) {
    const Match *m = v->match;
    const int right = left + s.width, bottom = top + s.height;
    for (int row = top > 0 ? top / TILE_DOTS : 0; row < m->height && row * TILE_DOTS < bottom; row++)
        for (int column = left > 0 ? left / TILE_DOTS : 0; column < m->width && column * TILE_DOTS < right; column++) {
            const int at = row * m->width + column, x = column * TILE_DOTS - left, y = row * TILE_DOTS - top;
            const int sides = view_watches(v, at) ? sides_without(v, at, view_watches) : -1;
            if (!sides || !view_sees(v, at))
                continue;
            const uint8_t *edge = sides > 0 ? v->art->tiles[v->art->fog[sides]] : NULL;
            for (int i = 0; i < TILE_DOTS * TILE_DOTS; i++) {
                const int to_x = x + i % TILE_DOTS, to_y = y + i / TILE_DOTS;
                if ((!edge || edge[i]) && to_x >= 0 && to_y >= 0 && to_x < s.width && to_y < s.height) {
                    uint8_t *to = s.pixels + (size_t)to_y * s.pitch + to_x;
                    *to = v->art->grey[*to];
                }
            }
        }
}

// Over all that is on the map: what reaches out of the fog is cut off.
static void paint_fog(Surface s, const View *v, int left, int top) {
    const Match *m = v->match;
    const int right = left + s.width, bottom = top + s.height;
    for (int row = top > 0 ? top / TILE_DOTS : 0; row < m->height && row * TILE_DOTS < bottom; row++)
        for (int column = left > 0 ? left / TILE_DOTS : 0; column < m->width && column * TILE_DOTS < right; column++) {
            const int at = row * m->width + column, x = column * TILE_DOTS - left, y = row * TILE_DOTS - top;
            if (!view_sees(v, at)) {
                box(s, (Rect){x, y, TILE_DOTS, TILE_DOTS}, BLACK);
                continue;
            }
            const int sides = sides_without(v, at, view_sees);
            if (sides)
                paint_over(s, v->art, v->art->fog[sides], x, y, 0);
        }
}

// x: of the map.
static bool ship_seen(const View *v, const Building *b, int x) {
    const int column = x / TILE_DOTS;
    return b->player == v->player || (x >= 0 && column < v->match->width &&
                                      view_watches(v, (b->tile / v->match->width + 1) * v->match->width + column));
}

void paint_ships(const View *v, Surface s, double fraction, int left, int top) {
    enum { SHIP = 300, SPEED = 96, STAY = 90 }; // dots of the map in a second; ticks on the ground
    const Match *m = v->match;
    for (int i = 0; i < m->building_count; i++) {
        const Building *b = m->buildings + i;
        if (!b->id || b->type != BUILDING_STARPORT)
            continue;
        const int x = (b->tile % m->width + 1) * TILE_DOTS - left, y = (b->tile / m->width + 2) * TILE_DOTS - top;
        const double now = m->tick + fraction, until = b->due * TICKS - (now - m->tick / TICKS * TICKS);
        if (b->due && ship_seen(v, b, x - whole(until * SPEED / TICKS) + left))
            paint_sprite(s, v->art, SHIP, x - whole(until * SPEED / TICKS), y, 0, color_of(m, b->player));
        const double since = now - b->landed_tick - STAY;
        if (b->landed_tick && since < (double)m->width * TILE_DOTS * TICKS / SPEED &&
            ship_seen(v, b, x + (since > 0 ? whole(since * SPEED / TICKS) : 0) + left))
            paint_sprite(s, v->art, SHIP, x + (since > 0 ? whole(since * SPEED / TICKS) : 0), y, 0, color_of(m, b->player));
    }
}

// Where the last order went to: four arrows that come together there.
static void paint_order(Surface s, const View *v, int left, int top) {
    enum { SIZE = 5 };
    static const double TIME = .6;
    const double since = v->seconds - v->ordered;
    if (since >= TIME)
        return;
    const int x = v->ordered_to % v->match->width * TILE_DOTS + TILE_DOTS / 2 - left;
    const int y = v->ordered_to / v->match->width * TILE_DOTS + TILE_DOTS / 2 - top;
    const int away = 2 + (int)((TIME - since) / TIME * 14);
    const int color = v->ordered_attack ? like(v->art, 255, 87, 70) : like(v->art, 172, 229, 91);
    for (int pass = 0; pass < 2; pass++)
        for (int row = pass ? 0 : -1; row < (pass ? SIZE : SIZE + 1); row++) {
            const int half = pass ? row : row + 1, at = away + row, c = pass ? color : BLACK;
            box(s, (Rect){x - half, y - at, 2 * half + 1, 1}, c);
            box(s, (Rect){x - half, y + at, 2 * half + 1, 1}, c);
            box(s, (Rect){x - at, y - half, 1, 2 * half + 1}, c);
            box(s, (Rect){x + at, y - half, 1, 2 * half + 1}, c);
        }
}

static bool is_selected(const View *v, UnitId id) {
    for (int i = 0; i < v->selected.count; i++)
        if (v->selected.ids[i] == id)
            return true;
    return false;
}

// A small white diamond with a dark edge: it belongs to an ally.
void paint_ally(Surface s, int x, int y, int color) {
    enum { HALF = 2 };
    for (int pass = 0; pass < 2; pass++)
        for (int row = -HALF - 1; row <= HALF + 1; row++) {
            const int wide = (pass ? HALF : HALF + 1) - abs(row);
            if (wide >= 0)
                box(s, (Rect){x - wide, y + row, 2 * wide + 1, 1}, pass ? color : BLACK);
        }
}

bool is_ally(const View *v, int player) {
    return !v->all && player >= 0 && player != v->player && !match_enemies(v->match, v->player, player);
}

static void paint_ally_buildings(Surface s, const View *v, int left, int top) {
    enum { CORNER = 5 };
    const Match *m = v->match;
    const int color = like(v->art, 255, 255, 255);
    for (int i = 0; i < m->building_count; i++) {
        const Building *b = m->buildings + i;
        if (b->id && is_ally(v, b->player) && view_knows(v, b))
            paint_ally(s, b->tile % m->width * TILE_DOTS - left + CORNER, b->tile / m->width * TILE_DOTS - top + CORNER, color);
    }
}

// It has a worm near, and says so.
static void paint_alarm(Surface s, const Art *art, int x, int y) {
    enum { HIGH = 9 };
    const int color = like(art, 255, 204, 66);
    box(s, (Rect){x - 2, y - 12 - HIGH, 4, HIGH + 2}, BLACK);
    box(s, (Rect){x - 1, y - 11 - HIGH, 2, HIGH - 4}, color);
    box(s, (Rect){x - 1, y - 14, 2, 2}, color);
}

// Those on the ground or those in the air, and the marks over all of them.
static void paint_units(const View *v, Surface s, double fraction, int left, int top, bool air) {
    enum { SHADOWS, UNITS, MARKS };
    const Match *m = v->match;
    const Target pointed = target_at_pointer(v);
    const UnitId own = own_unit_at_pointer(v);
    const int light = like(v->art, 190, 190, 190);
    for (int pass = air ? SHADOWS : UNITS; pass <= MARKS; pass++)
        for (int i = 0; i < m->unit_count; i++) {
            const Unit *u = m->units + i;
            int x, y;
            if (!u->id || unit_flies(u->type) != air || !view_sees_unit(v, u))
                continue;
            unit_dot(m, u, fraction, &x, &y);
            x -= left;
            y -= top;
            if (unit_inside(u) || x < -24 || y < -24 || x > s.width + 24 || y > s.height + 24)
                continue;
            if (pass != MARKS && air)
                paint_aircraft(s, v->art, m, u, x, y, pass == SHADOWS);
            else if (pass != MARKS)
                paint_unit(s, v->art, m, u, x, y);
            else if (is_selected(v, u->id))
                paint_mark(s, u, x, y, MARK);
            else if (u->id == own || in_drag(v, u)) // it would be selected
                paint_mark(s, u, x, y, light);
            else if (pointed.kind == TARGET_UNIT && pointed.id == u->id)
                paint_mark(s, u, x, y, like(v->art, 255, 87, 70));
            if (pass == MARKS && is_ally(v, u->player))
                paint_ally(s, x, y - 13, like(v->art, 255, 255, 255));
            if (pass == MARKS && u->alarm && u->player == v->player && m->tick / 15 % 2)
                paint_alarm(s, v->art, x, y);
        }
}

static void paint_map(View *v, double fraction) {
    Layer *l = v->layers + LAYER_MAP;
    const Surface s = l->picture;
    const Match *m = v->match;
    const int left = whole(v->x), top = whole(v->y);
    for (int i = 0; i < 256; i++) {
        memcpy(l->colors[i], v->art->colors[i], 3);
        l->colors[i][3] = 255;
    }
    // The lights of the windtraps go from one colour to another and back.
    enum { LIGHT = 223, LIGHT_FROM = 12, LIGHT_TO = 10, LIGHT_TIME = 300 };
    const int time = (int)(m->tick % (2 * LIGHT_TIME)), part = time < LIGHT_TIME ? time : 2 * LIGHT_TIME - time;
    for (int i = 0; i < 3; i++)
        l->colors[LIGHT][i] = (uint8_t)((v->art->colors[LIGHT_FROM][i] * (LIGHT_TIME - part) +
                                         v->art->colors[LIGHT_TO][i] * part) / LIGHT_TIME);
    l->scale = v->zoom;
    l->x = -whole((v->x - left) * v->zoom);
    l->y = -whole((v->y - top) * v->zoom);
    paint_ground(s, v, left, top);
    paint_remains(v, s, left, top);
    if (m->fades && !v->all)
        paint_grey(s, v, left, top);
    const Target pointed = target_at_pointer(v);
    const int light = like(v->art, 190, 190, 190);
    paint_worms(v, s, fraction, left, top);
    paint_ally_buildings(s, v, left, top);
    paint_units(v, s, fraction, left, top, false);
    paint_ships(v, s, fraction, left, top);
    paint_units(v, s, fraction, left, top, true);
    paint_blasts(v, s, fraction, left, top);
    paint_fog(s, v, left, top);
    paint_work(s, v, left, top);
    const Building *b = match_building(m, v->building);
    if (b)
        paint_building_mark(s, v, b, left, top, MARK);
    const Building *under = match_building(m, own_building_at_pointer(v));
    if (under && under != b)
        inner_corners(s, own_tiles(m, under, left, top), light);
    if (pointed.kind == TARGET_BUILDING)
        paint_building_mark(s, v, m->buildings + pointed.slot, left, top, like(v->art, 255, 87, 70));
    if (pointed.kind == TARGET_BLOOM || pointed.kind == TARGET_WALL)
        inner_corners(s, (Rect){pointed.slot % m->width * TILE_DOTS - left, pointed.slot / m->width * TILE_DOTS - top,
                                TILE_DOTS, TILE_DOTS}, like(v->art, 255, 87, 70));
    if (pointed.kind == TARGET_WORM)
        inner_corners(s, (Rect){m->worms[pointed.slot].x * TILE_DOTS / TILE - TILE_DOTS / 2 - left,
                                m->worms[pointed.slot].y * TILE_DOTS / TILE - TILE_DOTS / 2 - top, TILE_DOTS, TILE_DOTS},
                      like(v->art, 255, 87, 70));
    paint_order(s, v, left, top);
    paint_placing(s, v, left, top);
    if (is_dragging(v)) {
        Rect r = drag_rect(v);
        r.x -= left;
        r.y -= top;
        frame(s, (Rect){r.x - 1, r.y - 1, r.w + 2, r.h + 2}, BLACK, BLACK);
        frame(s, (Rect){r.x + 1, r.y + 1, r.w - 2, r.h - 2}, BLACK, BLACK);
        frame(s, r, MARK, MARK);
    }
}

void view_draw(View *v, double fraction) {
    paint_map(v, fraction);
    panel_paint(v);
}

void view_compose(const View *v, uint8_t *rgb) {
    for (int y = 0; y < v->height; y++)
        for (int x = 0; x < v->width; x++, rgb += 3) {
            for (int i = 0; i < LAYERS; i++) {
                const Layer *l = v->layers + i;
                if (!l->picture.width) // the menu while it is closed
                    continue;
                const uint8_t *c = l->colors[l->picture.pixels[(y - l->y) / l->scale *
                                                               l->picture.pitch +
                                                               (x - l->x) / l->scale]];
                for (int k = 0; k < 3; k++)
                    rgb[k] = (uint8_t)((c[k] * c[3] + (i ? rgb[k] : 0) * (255 - c[3]) + 127) / 255);
            }
        }
}
