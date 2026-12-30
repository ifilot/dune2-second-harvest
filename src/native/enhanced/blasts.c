// What a fight looks like: shots in flight, explosions, wrecks, bodies and
// ruins. The numbers and times of the images are those of Classic (explosn.c,
// unitdata.c and mapview.c in src/dune2-v107/game, and the scripts).
#include "view.h"

enum { BLACK = 12, FLIP = 1, MIRROR = 2 };

typedef struct {
    int16_t image;
    uint8_t ticks;
} Frame;
enum { FRAMES = 8 };

// Those of an explosion one after another. The smoke goes on with its last
// images for some time.
static const struct {
    Frame frames[FRAMES];
    int late;               // begins up to so many ticks later
    int smoke, smoke_count; // the first image and how many times 15 ticks
} looks[BLAST_KINDS] = {
    [BLAST_HIT] = {{{153, 6}}, 0, 0, 0},
    [BLAST_HIT_HEAVY] = {{{154, 3}, {153, 3}, {154, 3}}, 0, 0, 0},
    [BLAST_SMALL] = {{{183, 15}, {184, 15}}, 0, 0, 0},
    [BLAST_SMALL_FAST] = {{{183, 3}, {184, 3}}, 0, 0, 0},
    [BLAST_GAS] = {{{208, 15}, {209, 15}, {210, 15}, {211, 15}, {212, 15}}, 0, 0, 0},
    [BLAST_SAND] = {{{156, 7}, {157, 3}, {158, 3}, {157, 3}}, 0, 0, 0},
    [BLAST_LARGE] = {{{203, 7}, {204, 3}, {205, 3}, {206, 3}, {207, 3}}, 0, 0, 0},
    [BLAST_VEHICLE] = {{{198, 7}, {199, 3}, {200, 3}, {201, 3}, {202, 3}}, 0, 0, 0},
    [BLAST_VEHICLE_SMOKE] = {{{183, 3}, {203, 3}}, 0, 168, 15},
    [BLAST_WHEELED] = {{{151, 7}, {152, 7}}, 0, 0, 0},
    [BLAST_BARRAGE] = {{{188, 7}, {189, 3}, {190, 3}, {191, 3}, {192, 3}}, 60, 0, 0},
    [BLAST_AIRCRAFT] = {{{203, 3}, {207, 3}}, 0, 0, 0},
    [BLAST_SWALLOW] = {{{218, 15}, {219, 15}, {220, 15}, {221, 15}, {222, 30}}, 0, 0, 0},
    [BLAST_COLLAPSE] = {{{188, 7}, {189, 3}, {190, 3}, {191, 3}, {192, 3}}, 60, 0, 0},
    [BLAST_BUILDING_SMOKE] = {{{183, 3}, {184, 3}}, 0, 180, 20}};

static const int8_t up_and_down[4] = {0, 1, 2, 1};

// Which one is later than the others follows from its place.
int blast_late(BlastKind kind, int32_t x, int32_t y, uint32_t tick) {
    const int late = looks[kind].late;
    return late ? (int)((uint32_t)(x * 31 + y * 17 + tick) % (uint32_t)late) : 0;
}

static void middle(const View *v, int32_t x, int32_t y, int left, int top, int *to_x, int *to_y) {
    (void)v;
    *to_x = x * TILE_DOTS / TILE - left;
    *to_y = y * TILE_DOTS / TILE - top;
}

static bool seen(const Surface *s, int x, int y) {
    return x > -40 && y > -40 && x < s->width + 40 && y < s->height + 40;
}

// What lies on the ground: below the units.
void paint_remains(const View *v, Surface s, int left, int top) {
    enum { BODY_TIME = 600, WRECK_TIMES = 3 };
    static const int wreck[WRECK_TIMES] = {20, 50, 95};
    const Match *m = v->match;
    for (int i = 0; i < m->blast_count; i++) {
        const Blast *b = m->blasts + i;
        const int age = (int)(m->tick - b->tick), at = b->y / TILE * m->width + b->x / TILE, house = color_of(m, b->player);
        const bool sand = m->tiles[at].ground != GROUND_ROCK && m->tiles[at].ground != GROUND_MOSTLY_ROCK &&
                          m->tiles[at].ground != GROUND_SLAB && m->tiles[at].ground != GROUND_PARTIAL_ROCK;
        int x, y;
        middle(v, b->x, b->y, left, top, &x, &y);
        if (!seen(&s, x, y) || !view_watches(v, at))
            continue;
        if (b->kind == BLAST_WRECK && age < wreck[WRECK_TIMES - 1]) {
            const int image = age < wreck[0] ? 0 : age < wreck[1] ? 1 : 2;
            paint_sprite(s, v->art, (b->type == UNIT_HARVESTER ? 165 : 162) + image, x, y, 0, house);
        } else if (b->kind == BLAST_BODY || b->kind == BLAST_CRUSHED) {
            if (age >= (sand && b->kind == BLAST_BODY ? 2 : 1) * BODY_TIME || m->tiles[at].building != NOWHERE)
                continue;
            const bool one = b->type == UNIT_SOLDIER || b->type == UNIT_TROOPER;
            const int image = b->kind == BLAST_CRUSHED ? (sand ? 4 : 5) : (one ? 0 : 2) + age / BODY_TIME;
            paint_over(s, v->art, v->art->body[image], x - TILE_DOTS / 2, y - TILE_DOTS / 2, house);
        } else if (b->kind == BLAST_FALLEN) {
            if (age >= (sand ? 2 : 1) * BODY_TIME || m->tiles[at].building != NOWHERE)
                continue;
            const int image = (b->type == UNIT_CARRYALL ? 3 : 0) + (sand ? 1 + age / BODY_TIME : 0);
            paint_over(s, v->art, v->art->fallen[image], at % m->width * TILE_DOTS - left, at / m->width * TILE_DOTS - top, house);
        } else if (b->kind == BLAST_RUBBLE && age < 300) {
            const BuildingRule *rule = building_rules + b->type;
            for (int k = 0; k < rule->width * rule->height; k++) {
                const int column = k % rule->width, row = k / rule->width;
                const int tile = (b->y - rule->height * TILE / 2) / TILE * m->width +
                                 (b->x - rule->width * TILE / 2) / TILE + row * m->width + column;
                if (m->tiles[tile].building == NOWHERE && m->tiles[tile].ground != GROUND_SLAB)
                    paint_over(s, v->art, v->art->building[b->type][rule->width * rule->height + k],
                               x - rule->width * TILE_DOTS / 2 + column * TILE_DOTS,
                               y - rule->height * TILE_DOTS / 2 + row * TILE_DOTS, house);
            }
        }
    }
}

static bool shot_seen(const View *v, const Shot *shot) {
    const int x = shot->x / TILE, y = shot->y / TILE;
    return shot->x >= 0 && shot->y >= 0 && x < v->match->width && y < v->match->height && view_watches(v, y * v->match->width + x);
}

// The ground below the shape of a sprite trembles.
static void tremble(const View *v, Surface s, int sprite, int x, int y) {
    const Shape *shape = v->art->sprites + sprite;
    for (int row = 0; row < shape->height; row++)
        for (int column = 0; column < shape->width; column++) {
            const int to_x = x - shape->width / 2 + column, to_y = y - shape->height / 2 + row;
            const int from = to_x + ((int)v->match->tick / 2 + row) % 3 + 1;
            if (shape->pixels && shape->pixels[row * shape->width + column] && to_x >= 0 && to_y >= 0 &&
                from < s.width && to_y < s.height)
                dot(s, to_x, to_y, s.pixels[(size_t)to_y * s.pitch + from]);
        }
}

// All that is seen of a sandworm: where it is and was, a tile apart.
void paint_worms(const View *v, Surface s, double fraction, int left, int top) {
    enum { WORM = 161, PARTS = 3 };
    const Match *m = v->match;
    for (int i = 0; i < m->worm_count; i++) {
        const Worm *w = m->worms + i;
        if (!view_sees_worm(v, w))
            continue;
        const int way[PARTS + 1] = {w->behind[1], w->behind[0], w->tile, w->next == NOWHERE ? w->tile : w->next};
        const double part = w->duration ? (w->elapsed + fraction) / w->duration : 0;
        for (int k = 0; k < PARTS; k++) {
            const int from = way[k], to = way[k + 1], x = from % m->width, y = from / m->width;
            const int at_x = (int)((x + (to % m->width - x) * part) * TILE_DOTS) + TILE_DOTS / 2 - left;
            const int at_y = (int)((y + (to / m->width - y) * part) * TILE_DOTS) + TILE_DOTS / 2 - top;
            if (seen(&s, at_x, at_y))
                tremble(v, s, WORM, at_x, at_y);
        }
    }
}

static void paint_shot(const View *v, Surface s, const Shot *shot, double fraction, int left, int top) {
    static const uint8_t turned[16][2] = {{0, 0}, {1, 0}, {2, 0}, {3, 0}, {4, 0}, {3, FLIP}, {2, FLIP}, {1, FLIP},
                                          {0, FLIP}, {1, FLIP | MIRROR}, {2, FLIP | MIRROR}, {3, FLIP | MIRROR},
                                          {4, MIRROR}, {3, MIRROR}, {2, MIRROR}, {1, MIRROR}};
    const Match *m = v->match;
    const double part = (m->tick % 3 + fraction) / 3; // it moves in rounds of 3 ticks
    int x, y;
    middle(v, shot->old_x + (int32_t)((shot->x - shot->old_x) * part),
           shot->old_y + (int32_t)((shot->y - shot->old_y) * part), left, top, &x, &y);
    if (shot->fresh || !seen(&s, x, y) || !shot_seen(v, shot))
        return;
    if (shot->type == SHOT_BULLET) {
        paint_sprite(s, v->art, shot->power > 15 ? 175 : 174, x, y, 0, 0);
    } else if (shot->type == SHOT_SONIC) {
        tremble(v, s, 160 + (shot->power > 15), x, y);
    } else {
        const uint8_t *way = turned[(uint8_t)(shot->heading + 8) / 16];
        const int flame = shot->type == SHOT_DEATH_HAND ? 0 : m->tick / 3 % 2 * 5;
        const int first = shot->type == SHOT_DEATH_HAND ? 278 : shot->type == SHOT_MINIROCKET ? 268 : 258;
        paint_sprite(s, v->art, first + way[0] + flame, x, y, way[1], 0);
    }
}

// Shots and explosions: above the units.
void paint_blasts(const View *v, Surface s, double fraction, int left, int top) {
    const Match *m = v->match;
    for (int i = 0; i < m->blast_count; i++) {
        const Blast *b = m->blasts + i;
        int age = (int)(m->tick - b->tick) - blast_late(b->kind, b->x, b->y, b->tick), x, y, image = 0;
        middle(v, b->x, b->y, left, top, &x, &y);
        if (age < 0 || !seen(&s, x, y) || !view_watches(v, b->y / TILE * m->width + b->x / TILE))
            continue;
        for (int k = 0; k < FRAMES && !image && looks[b->kind].frames[k].ticks; k++) {
            if (age < looks[b->kind].frames[k].ticks)
                image = looks[b->kind].frames[k].image;
            age -= looks[b->kind].frames[k].ticks;
        }
        if (!image && looks[b->kind].smoke && age >= 0 && age / 15 < looks[b->kind].smoke_count) {
            image = looks[b->kind].smoke + (looks[b->kind].smoke == 180 ? up_and_down[age / 15 % 4] : age / 15 % 3);
            y -= 5;
        }
        if (image)
            paint_sprite(s, v->art, image, x, y, 0, 0);
    }
    for (int i = 0; i < m->shot_count; i++)
        paint_shot(v, s, m->shots + i, fraction, left, top);
}

int smoke_image(uint32_t tick) { return 180 + up_and_down[tick / 15 % 4]; }
