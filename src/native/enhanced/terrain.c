// The landscape out of a number, by the way of the original (map_generate and
// map_spice_add, src/dune2/game/gameinit.c). On a map of 64 by 64 tiles the
// result is that of Classic, tile for tile; larger maps have more clusters and
// more spice in proportion.
#include "match.h"
#include <stdlib.h>
#include <string.h>

enum { SQUARE = 4 }; // each fourth tile gets a random height
enum { CLUSTER = 21, MIDDLES = 21 };
enum { CLASSIC_SIDE = 64 };
// The first image of each kind; sand has one, the others have 16 for the sides
// on which the neighbour is of the kind too.
enum { ROCK_IMAGE = 1, DUNE_IMAGE = 17, MOUNTAIN_IMAGE = 33, SPICE_IMAGE = 49, THICK_IMAGE = 65 };
enum { NORTH = 1, EAST = 2, SOUTH = 4, WEST = 8 };

// The generator of the original, a shift register of 24 bits.
static unsigned next(uint32_t *state) {
    unsigned a = *state & 255, b = *state >> 8 & 255, c = *state >> 16 & 255;
    unsigned feedback = ((a >> 2) - a - (1 - (b >> 7))) & 1;
    c = (c << 1 | (a >> 1 & 1)) | (c & 128) << 9; // its top bit goes on to b
    b = b << 1 | (c >> 16 & 1);
    a = a >> 1 | feedback << 7;
    b &= 255;
    c &= 255;
    *state = a | b << 8 | c << 16;
    return a ^ b;
}

// 0 to count - 1. For 256 it is one number of the generator, as it was.
static int below(uint32_t *state, int count) {
    unsigned n = next(state);
    for (int range = 256; range < count; range *= 256)
        n = n << 8 | next(state);
    return (int)(n % (unsigned)count);
}

static int least(int a, int b) { return a < b ? a : b; }
static int most(int a, int b) { return a > b ? a : b; }

// Columns and rows around the middle of a cluster.
static const int8_t cluster[CLUSTER][2] = {
    {0, 0},  {-1, 0}, {1, 0},  {0, -1}, {0, 1},  {-1, -1}, {1, 1}, {1, -1}, {-1, 1}, {-2, 0}, {2, 0},
    {0, -2}, {0, 2},  {-4, 0}, {4, 0},  {0, -4}, {0, 4},   {2, -2}, {-2, 2}, {-2, -2}, {2, 2}};

static void heights_fill(uint8_t *heights, int columns, int rows, uint32_t *state) {
    const int cells = columns * rows, all = cells + columns; // one row more, as it was
    const int more = most(1, cells / 256);
    for (int i = 0; i < all; i++)
        heights[i] = (uint8_t)least(next(state) & 15, 10);
    for (int low = 0; low < 2; low++) {
        int count = ((next(state) & (low ? 3 : 15)) + 1) * more;
        while (count--) {
            int middle = below(state, cells);
            for (int j = 0; j < CLUSTER; j++) {
                int at = middle + cluster[j][1] * columns + cluster[j][0];
                at = least(all, most(0, at)); // one behind the end too, as it was
                heights[at] = low ? next(state) & 3 : (heights[at] + (next(state) & 15)) & 15;
            }
        }
    }
}

// Two points of a square, whose mean goes halfway between them. Every other
// square takes its middle from the other diagonal.
static const int8_t middles[MIDDLES][4] = {
    {0, 0, 4, 0}, {4, 0, 4, 4}, {0, 0, 0, 4}, {0, 4, 4, 4}, {0, 0, 0, 2}, {0, 2, 0, 4}, {0, 0, 2, 0},
    {2, 0, 4, 0}, {4, 0, 4, 2}, {4, 2, 4, 4}, {0, 4, 2, 4}, {2, 4, 4, 4}, {0, 0, 4, 4}, {2, 0, 2, 2},
    {0, 0, 2, 2}, {4, 0, 2, 2}, {0, 2, 2, 2}, {2, 2, 4, 2}, {2, 2, 0, 4}, {2, 2, 4, 4}, {2, 2, 2, 4}};

// land has a row more than the map; it stays 0.
static void heights_spread(uint8_t *land, const uint8_t *heights, int width, int height) {
    for (int y = 0; y < height; y += SQUARE)
        for (int x = 0; x < width; x += SQUARE)
            land[y * width + x] = *heights++;
    bool other = false;
    for (int y = 0; y < height; y += SQUARE)
        for (int x = 0; x < width; x += SQUARE) {
            other = !other;
            for (int i = 0; i < MIDDLES; i++) {
                const int8_t *p = middles[i];
                int8_t diagonal[4] = {4, 0, 0, 4};
                if (i == 12 && other)
                    p = diagonal;
                // At the right edge the point falls into the next row, and the
                // height comes from the left edge, as it was.
                int middle = ((y + p[1]) * width + x + p[0] + (y + p[3]) * width + x + p[2]) / 2;
                int a = land[(y + p[1]) * width + (x + p[0]) % width];
                int b = land[(y + p[3]) * width + (x + p[2]) % width];
                if (middle < width * height)
                    land[middle] = (uint8_t)((a + b + 1) / 2);
            }
        }
}

static void heights_smooth(uint8_t *land, int width, int height) {
    uint8_t *old = match_room(NULL, (size_t)width * height, 1);
    memcpy(old, land, (size_t)width * height);
    for (int y = 0; y < height; y++)
        for (int x = 0; x < width; x++) {
            int sum = 0;
            for (int dy = -1; dy <= 1; dy++)
                for (int dx = -1; dx <= 1; dx++) {
                    int u = x + dx, v = y + dy;
                    bool inside = u >= 0 && v >= 0 && u < width && v < height;
                    sum += old[inside ? v * width + u : y * width + x];
                }
            land[y * width + x] = (uint8_t)(sum / 9);
        }
    free(old);
}

// Not in the original: around the starting places the land is high enough for a
// base, with an edge as uneven as the land is. No mountains there.
static void starts_raise(uint8_t *land, const Match *m, const int32_t *starts, int count, int level) {
    enum { RAISED = 14, FLAT = 7 };
    for (int i = 0; i < count; i++)
        for (int at = 0; at < m->width * m->height; at++) {
            const int far = unit_goal_distance(m, starts[i], at);
            if (far >= RAISED)
                continue;
            const int raised = land[at] + RAISED - far, limit = level + 3;
            if (raised > land[at] && (land[at] <= limit || far <= FLAT))
                land[at] = (uint8_t)least(raised, limit);
            if (far <= FLAT && land[at] < level)
                land[at] = (uint8_t)level;
        }
}

static void grounds_choose(uint8_t *land, const Match *m, const int32_t *starts, int starts_count,
                           uint32_t *state) {
    const int count = m->width * m->height;

    int level = least(12, most(8, next(state) & 15));
    int low = (int)(next(state) & 3) - 1;
    if (low < 0 || low > level - 3) // -1 was the largest number there
        low = level - 3;
    starts_raise(land, m, starts, starts_count, level);
    for (int i = 0; i < count; i++)
        land[i] = land[i] > level + 4 ? GROUND_MOUNTAIN
                  : land[i] >= level  ? GROUND_ROCK
                  : land[i] <= low    ? GROUND_DUNE
                                      : GROUND_SAND;
}

// The number of a tile. One column too far to the right is column 0, of the
// same row when that is odd and else of the next, as it was.
static int packed(int width, int x, int y) {
    return y * width + (x < width ? x : y & 1 ? 0 : width);
}

static void spice_add(uint8_t *land, int width, int height, int x, int y) {
    uint8_t *here = land + y * width + x;
    if (*here == GROUND_SPICE)
        *here = GROUND_THICK_SPICE;
    else if (*here != GROUND_THICK_SPICE) {
        if (ground_rules[*here].spice)
            *here = GROUND_SPICE;
        return;
    }
    // Thick spice has spice around it, or is none.
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++) {
            if (x + dx < 0 || y + dy < 0)
                continue;
            int at = packed(width, x + dx, y + dy);
            if (at >= width * height)
                continue;
            if (!ground_rules[land[at]].spice)
                *here = GROUND_SPICE;
            else if (land[at] != GROUND_THICK_SPICE)
                land[at] = GROUND_SPICE;
        }
}

// Sine times 127 in steps of 1/256 turn, a quarter of it.
static const uint8_t sines[65] = {
    0,   3,   6,   9,   12,  15,  18,  21,  24,  27,  30,  33,  36,  39,  42,  45,  48,
    51,  54,  57,  59,  62,  65,  67,  70,  73,  75,  78,  80,  82,  85,  87,  89,  91,
    94,  96,  98,  100, 102, 103, 105, 107, 108, 110, 111, 113, 114, 116, 117, 118, 119,
    120, 121, 122, 123, 123, 124, 125, 125, 126, 126, 126, 126, 126, 127};
static int sine(unsigned heading) {
    heading &= 255;
    int half = heading & 127, value = sines[half > 64 ? 128 - half : half];
    return heading & 128 ? -value : value;
}
// The table of the original has 101 and not 102 in one place, the 38th.
static int across(unsigned heading) { return heading == 38 ? 101 : sine(heading); }

static void spice_spread(uint8_t *land, int width, int height, uint32_t *state) {
    const int count = width * height;
    int fields = (next(state) & 47) * most(1, count / (CLASSIC_SIDE * CLASSIC_SIDE));
    // The original looks for a place until there is one, for ever if need be.
    for (long tries = 0; fields && tries < 1000L * count; tries++) {
        const int fy = below(state, height), fx = below(state, width); // in this order
        if (!ground_rules[land[fy * width + fx]].spice)
            continue;
        for (int spots = next(state) & 31; spots; spots--) {
            int px, py;
            do {
                unsigned radius = next(state) & 63;
                px = fx * TILE + TILE / 2;
                py = fy * TILE + TILE / 2;
                if (!radius)
                    break;
                unsigned length = next(state);
                while (length > radius)
                    length >>= 1;
                unsigned heading = next(state);
                int nx = px + (across(heading) * (int)length >> 7) * 16;
                int ny = py + (-sine(heading + 64) * (int)length >> 7) * 16;
                if (nx < 0 || ny < 0 || nx > width * TILE || ny > height * TILE)
                    break; // stays where it is
                px = nx, py = ny;
            } while (packed(width, px / TILE, py / TILE) >= count);
            int at = packed(width, px / TILE, py / TILE);
            spice_add(land, width, height, at % width, at / width);
        }
        fields--;
    }
}

// Nor this: a field within reach of each starting place, towards the middle of
// the map, when there is little spice there.
static void starts_spice(uint8_t *land, const Match *m, const int32_t *starts, int count) {
    enum { REACH = 22, ENOUGH = 60, AWAY = 17, FIELD = 6 };
    for (int i = 0; i < count; i++) {
        int spice = 0;
        for (int at = 0; at < m->width * m->height; at++)
            spice += (land[at] == GROUND_SPICE || land[at] == GROUND_THICK_SPICE) &&
                     unit_goal_distance(m, starts[i], at) <= REACH;
        if (spice >= ENOUGH)
            continue;
        const int x = starts[i] % m->width, y = starts[i] / m->width;
        const int dx = m->width / 2 - x, dy = m->height / 2 - y, way = most(1, most(abs(dx), abs(dy)));
        const int middle = (y + dy * AWAY / way) * m->width + x + dx * AWAY / way;
        for (int layer = 0; layer < 2; layer++) // thick in the middle
            for (int at = 0; at < m->width * m->height; at++)
                if (unit_goal_distance(m, middle, at) * (layer + 1) <= FIELD + (at * 7 + at / m->width * 5) % 3)
                    spice_add(land, m->width, m->height, at % m->width, at / m->width);
    }
}

void terrain_starts(int width, int height, int count, uint32_t seed, int32_t *tiles) {
    // Around the middle, as far from each other as from the edge.
    for (int i = 0; i < count; i++) {
        const unsigned heading = seed * 37 + 256u * (unsigned)i / (unsigned)count;
        tiles[i] = (height / 2 - height * 5 / 16 * sine(heading + 64) / 127) * width + width / 2 +
                   width * 5 / 16 * sine(heading) / 127;
    }
}

static bool fits(int here, int beside) {
    return beside == here || (here == GROUND_ROCK && beside == GROUND_MOUNTAIN) ||
           (here == GROUND_SPICE && beside == GROUND_THICK_SPICE);
}

static uint8_t image_of(const uint8_t *land, int width, int height, int x, int y) {
    const uint8_t *at = land + y * width + x;
    int here = *at, sides = 0, first = 0;
    if (!y || fits(here, at[-width]))
        sides |= NORTH;
    if (x == width - 1 || fits(here, at[1]))
        sides |= EAST;
    if (y == height - 1 || fits(here, at[width]))
        sides |= SOUTH;
    if (!x || fits(here, at[-1]))
        sides |= WEST;
    switch (here) {
    case GROUND_ROCK: first = ROCK_IMAGE; break;
    case GROUND_DUNE: first = DUNE_IMAGE; break;
    case GROUND_MOUNTAIN: first = MOUNTAIN_IMAGE; break;
    case GROUND_SPICE: first = SPICE_IMAGE; break;
    case GROUND_THICK_SPICE: first = THICK_IMAGE; break;
    default: return 0; // sand
    }
    return (uint8_t)(first + sides);
}

// What an image is to a unit: the edge of a kind is another ground than its
// inside (terrain_types, src/dune2/game/map.c).
Ground terrain_ground(int image) {
    if (image < ROCK_IMAGE)
        return GROUND_SAND;
    if (image < DUNE_IMAGE) {
        int sides = image - ROCK_IMAGE;
        return sides == 15 ? GROUND_ROCK : sides < 3 || sides == 4 ? GROUND_PARTIAL_ROCK : GROUND_MOSTLY_ROCK;
    }
    if (image < MOUNTAIN_IMAGE)
        return image == MOUNTAIN_IMAGE - 1 ? GROUND_DUNE : GROUND_PARTIAL_DUNE;
    if (image < SPICE_IMAGE)
        return image == SPICE_IMAGE - 1 ? GROUND_MOUNTAIN : GROUND_PARTIAL_MOUNTAIN;
    return image < THICK_IMAGE ? GROUND_SPICE : GROUND_THICK_SPICE;
}

void terrain_lay(Match *m, const uint8_t *land) {
    for (int y = 0; y < m->height; y++)
        for (int x = 0; x < m->width; x++) {
            Tile *tile = m->tiles + y * m->width + x;
            tile->image = image_of(land, m->width, m->height, x, y);
            tile->ground = (uint8_t)terrain_ground(tile->image);
        }
}

void terrain_generate(Match *m, uint32_t seed, const int32_t *starts, int count) {
    const int width = m->width, height = m->height, columns = width / SQUARE, rows = height / SQUARE;
    uint32_t state = seed;
    uint8_t *heights = match_room(NULL, (size_t)columns * (rows + 1) + 1, 1);
    uint8_t *land = match_room(NULL, (size_t)width * (height + 1), 1);
    heights_fill(heights, columns, rows, &state);
    heights_spread(land, heights, width, height);
    free(heights);
    heights_smooth(land, width, height);
    grounds_choose(land, m, starts, count, &state);
    spice_spread(land, width, height, &state);
    starts_spice(land, m, starts, count);
    terrain_lay(m, land);
    free(land);
}

bool has_spice(const Match *m, int tile) {
    return m->tiles[tile].ground == GROUND_SPICE || m->tiles[tile].ground == GROUND_THICK_SPICE;
}

// Thick spice becomes spice and spice sand, and the edges around it follow.
// The images of a tile with spice and of those around it fit each other.
static void join_spice(Match *m, int tile) {
    for (int i = -1; i < 4; i++) {
        const int here = i < 0 ? tile : tile_beside(m, tile, 2 * i);
        if (here == NOWHERE || !has_spice(m, here))
            continue;
        Tile *of = m->tiles + here;
        int sides = 0;
        for (int side = 0; side < 4; side++) {
            const int beside = tile_beside(m, here, 2 * side);
            if (beside == NOWHERE || fits(of->ground, m->tiles[beside].ground))
                sides |= 1 << side; // NORTH, EAST, SOUTH, WEST
        }
        of->image = (uint8_t)((of->ground == GROUND_SPICE ? SPICE_IMAGE : THICK_IMAGE) + sides);
    }
}

void terrain_less_spice(Match *m, int tile) {
    Tile *t = m->tiles + tile;
    if (!has_spice(m, tile))
        return;
    t->ground = t->ground == GROUND_THICK_SPICE ? GROUND_SPICE : GROUND_SAND;
    t->image = 0;
    join_spice(m, tile);
}

void terrain_more_spice(Match *m, int tile, int radius) {
    for (int y = -radius; y <= radius; y++)
        for (int x = -radius; x <= radius; x++) {
            const int i = tile % m->width + x, j = tile / m->width + y, here = j * m->width + i;
            if (i < 0 || j < 0 || i >= m->width || j >= m->height)
                continue;
            const int way = unit_goal_distance(m, tile, here);
            if (way > radius || (way == radius && match_random(m) & 1))
                continue;
            Tile *t = m->tiles + here;
            if (t->ground == GROUND_SAND || t->ground == GROUND_DUNE || t->ground == GROUND_PARTIAL_DUNE)
                t->ground = GROUND_SPICE;
            else if (here != tile || t->ground != GROUND_SPICE)
                continue;
            if (here == tile)
                t->ground = GROUND_THICK_SPICE;
            t->mark = MARK_NONE;
            join_spice(m, here);
        }
}

int terrain_spice(const Match *m) {
    int layers = 0;
    for (int i = 0; i < m->width * m->height; i++)
        layers += m->tiles[i].ground == GROUND_THICK_SPICE ? 2 : m->tiles[i].ground == GROUND_SPICE;
    return layers;
}

int32_t terrain_bloom(const Match *m, int player, int from) {
    int32_t best = NOWHERE;
    for (int i = 0; i < m->width * m->height; i++)
        if (m->tiles[i].ground == GROUND_BLOOM && tile_seen(m, player, i) &&
            (best == NOWHERE || unit_goal_distance(m, from, i) < unit_goal_distance(m, from, best)))
            best = i;
    return best;
}

// Somewhere on the sand, not beside a building, and where a harvester can come.
// Those that nobody has opened yet count as spice, so there are never many.
void terrain_new_bloom(Match *m) {
    enum { TRIES = 50, LAYERS = 60 }; // of a field on open sand, about
    if (!m->spice)
        return;
    int layers = terrain_spice(m);
    for (int i = 0; i < m->width * m->height; i++)
        layers += m->tiles[i].ground == GROUND_BLOOM ? LAYERS : 0;
    if (layers >= m->spice)
        return;
    const int region = search_largest(m);
    for (int tries = 0; tries < TRIES; tries++) {
        const int tile = (int)(match_random(m) % (uint32_t)(m->width * m->height));
        Tile *t = m->tiles + tile;
        bool good = t->ground == GROUND_SAND && t->unit == NOWHERE && search_region(m, UNIT_HARVESTER, tile) == region;
        for (int i = 0; i < m->building_count && good; i++)
            good = !m->buildings[i].id || unit_goal_distance(m, m->buildings[i].tile, tile) > 2 * BLOOM_RADIUS;
        if (!good)
            continue;
        t->ground = GROUND_BLOOM;
        t->mark = MARK_NONE;
        for (int i = 0; i < m->unit_count; i++) // whose way may lead over it
            m->units[i].path_known = false;
        return;
    }
}
