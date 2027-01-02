// The rules of Enhanced without a screen: the same orders give the same match,
// two units never have one tile, and a group gets where it is sent, on maps of
// several sizes. Needs nothing of the game.
#include "demo.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(test)                                                                                \
    do {                                                                                           \
        if (!(test)) {                                                                             \
            fprintf(stderr, "Failed at %d: %s\n", __LINE__, #test);                                \
            return false;                                                                          \
        }                                                                                          \
    } while (0)

// Every unit has the tile it is on and the one it drives onto, nobody else has
// a tile, and the ground is open to it.
static bool consistent(const Match *m) {
    int owned = 0, needed = 0;
    for (int i = 0; i < m->width * m->height; i++)
        owned += m->tiles[i].unit != NOWHERE;
    for (int i = 0; i < m->unit_count; i++) {
        const Unit *u = m->units + i;
        if (!u->id || unit_inside(u) || unit_flies(u->type))
            continue;
        const int there = m->tiles[u->tile].unit;
        CHECK(can_enter(m, u->type, u->tile));
        // Somebody on foot can have a tank coming over him, that has the tile.
        CHECK(there == i || (there != NOWHERE && m->units[there].crushes == u->id));
        needed += there == i;
        if (u->work == WORK_ENTER) // onto the tile of a refinery
            continue;
        if (u->next != NOWHERE) {
            const int to = m->tiles[u->next].unit;
            CHECK((to == i || m->units[to].crushes == u->id) && can_enter(m, u->type, u->next));
            CHECK(unit_goal_distance(m, u->tile, u->next) == 1);
            needed += to == i;
        } else
            CHECK(u->x == u->tile % m->width * TILE + TILE / 2 &&
                  u->y == u->tile / m->width * TILE + TILE / 2);
    }
    CHECK(owned == needed);
    return true;
}

static int mine(const Match *m, int player, UnitId *ids) {
    int count = 0;
    for (int i = 0; i < m->unit_count; i++)
        if (m->units[i].id && m->units[i].player == player)
            ids[count++] = m->units[i].id;
    return count;
}

static void move(Match *m, int player, int tile, const UnitId *ids, int count) {
    match_order(m, &(Order){.kind = ORDER_MOVE, .player = player, .tile = tile, .units = ids, .count = count});
}

// The same map, orders and number of ticks; other turns one order around.
static bool repeated(int side) {
    Demo a = demo_new(99, side, true), b = demo_new(99, side, true), c = demo_new(99, side, true);
    UnitId ids[64], turned[64];
    const int count = mine(a.match, DEMO_PLAYER, ids);
    CHECK(count > 10 && match_sum(a.match) == match_sum(b.match));
    for (int i = 0; i < count; i++)
        turned[i] = ids[count - 1 - i];
    bool other = false;
    for (int i = 0; i < 12000; i++) {
        if (i % 700 == 50) {
            const int tile = (i * 7919 + 13) % (side * side);
            move(a.match, DEMO_PLAYER, tile, ids, count);
            move(b.match, DEMO_PLAYER, tile, turned, count); // how they were chosen is nothing
            move(c.match, DEMO_PLAYER, tile, ids, i > 3000 ? count - 1 : count);
        }
        demo_tick(&a);
        demo_tick(&b);
        demo_tick(&c);
        if (i % 60 == 0) {
            CHECK(match_sum(a.match) == match_sum(b.match) && consistent(a.match));
            other |= match_sum(a.match) != match_sum(c.match);
            CHECK(!other || i > 3000);
        }
    }
    CHECK(other); // one unit less in an order is noticed
    match_free(a.match);
    match_free(b.match);
    match_free(c.match);
    return true;
}

// All houses at once to the middle of the map and then to the places of each
// other: everybody ends near the goal and stands still.
static bool crossed(uint32_t seed, int side) {
    Demo d = demo_new(seed, side, false);
    Match *m = d.match;
    UnitId ids[DEMO_HOUSES][64];
    int count[DEMO_HOUSES], ticks = 0, resting = 0, far = 0, all = 0;
    CHECK(m != NULL);
    m->peace = UINT32_MAX;
    for (int h = 0; h < DEMO_HOUSES; h++) {
        count[h] = mine(m, h, ids[h]);
        all += count[h];
        move(m, h, d.start[(h + 1) % DEMO_HOUSES], ids[h], count[h]);
    }
    for (; ticks < 80 * side * 10 && resting < all; ticks++) {
        match_tick(m);
        if (ticks % 30 && ticks > 600)
            continue;
        CHECK(consistent(m));
        resting = 0;
        for (int i = 0; i < m->unit_count; i++)
            // Where the goal is on spice a harvester stays at work.
            resting += m->units[i].work || (m->units[i].goal == NOWHERE && m->units[i].next == NOWHERE);
    }
    for (int h = 0; h < DEMO_HOUSES; h++)
        for (int i = 0; i < count[h]; i++) {
            const Unit *u = match_unit(m, ids[h][i]);
            const int way = u->work ? 0 : unit_goal_distance(m, u->tile, d.start[(h + 1) % DEMO_HOUSES]);
            far = way > far ? way : far;
        }
    printf("map %u, %d by %d: %d units of three houses change places in %d ticks, "
           "%d resting, at most %d tiles from the goal\n", (unsigned)seed, side, side, all, ticks, resting, far);
    CHECK(resting == all && far <= 12);
    match_free(m);
    return true;
}

// Sums of landscapes that are, tile for tile, those that v1.07 makes from the
// same number.
static bool landscapes(void) {
    static const struct {
        uint32_t seed, sum;
    } known[] = {
#include "landscapes.inc"
    };
    for (size_t i = 0; i < sizeof known / sizeof *known; i++) {
        Match *m = match_new(&(MatchSetup){.width = 64, .height = 64, .seed = known[i].seed});
        uint32_t sum = 2166136261u;
        for (int t = 0; t < 64 * 64; t++)
            sum = (sum ^ m->tiles[t].image) * 16777619u;
        if (sum != known[i].sum)
            fprintf(stderr, "map %u: {%u, 0x%08x},\n", (unsigned)known[i].seed, (unsigned)known[i].seed, (unsigned)sum);
        CHECK(sum == known[i].sum);
        match_free(m);
    }
    CHECK(!match_new(&(MatchSetup){.width = 30, .height = 64, .seed = 1}) && !match_new(&(MatchSetup){.width = 64, .height = 66, .seed = 1}));
    return true;
}

// Without an argument the quick ones; with the number of a landscape the
// crossings there, on three sizes.
int main(int argc, char **argv) {
    bool good = true;
    if (argc < 2)
        good = landscapes() && repeated(64) && repeated(128);
    for (int side = 64; argc > 1 && side <= 256; side *= 2)
        good &= crossed((uint32_t)strtoul(argv[1], NULL, 10), side);
    puts(good ? "PASS" : "FAIL");
    return !good;
}
