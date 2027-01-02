// The maps that are laid out (app/maps.h): every one has room for two to four bases that
// reach each other, as much spice for each, and computers that play on it. Needs nothing
// of the game. With the name of a
// map and a number of matches: who wins there, by the place where they began.
#include "app/maps.h"
#include "skirmish.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(test)                                                                                \
    do {                                                                                           \
        if (!(test)) {                                                                             \
            fprintf(stderr, "Failed at %d, %s: %s\n", __LINE__, map->id, #test);                    \
            return false;                                                                          \
        }                                                                                          \
    } while (0)

enum { MINUTE = 60 * TICKS };
static const uint8_t grounds[LANDS] = {GROUND_SAND, GROUND_DUNE, GROUND_ROCK, GROUND_MOUNTAIN, GROUND_SPICE, GROUND_THICK_SPICE};

static uint8_t *land_of(const MapInfo *map) {
    uint8_t *land = match_room(NULL, (size_t)map->side * map->side, 1);
    for (int i = 0; i < map->side * map->side; i++)
        land[i] = grounds[map_land(map, i)];
    return land;
}

static Skirmish start(const MapInfo *map, const uint8_t *land, uint32_t seed, int players, const Side *sides) {
    return skirmish_new(&(SkirmishSetup){.seed = seed, .side = map->side, .land = land, .places = map->starts, .players = players,
                                         .house = (House)(seed / 4 % 3), .difficulty = NORMAL, .sides = sides, .watched = true,
                                         .credits = START_CREDITS, .peace = START_PEACE, .worms = true});
}

static int32_t yard_of(const Match *m, int player) {
    for (int i = 0; i < m->building_count; i++)
        if (m->buildings[i].id && m->buildings[i].player == player && m->buildings[i].type == BUILDING_CONSTRUCTION_YARD)
            return m->buildings[i].tile;
    return NOWHERE;
}

static bool lies(const MapInfo *map) {
    enum { REACH = 24 };
    uint8_t *land = land_of(map);
    for (uint32_t seed = 0; seed < 4; seed++)
        for (int players = 2; players <= MAP_STARTS; players++) {
            Skirmish s = start(map, land, seed, players, NULL);
            CHECK(s.match && s.match->width == map->side && s.start == map->starts[seed]);
            int most = 0, least = 1 << 30;
            for (int i = 0; i < players; i++) {
                const int32_t yard = yard_of(s.match, i);
                CHECK(yard != NOWHERE);
                int place = 0; // it stands at one of the places
                while (place < MAP_STARTS && unit_goal_distance(s.match, yard, map->starts[place]) > 3) place++;
                CHECK(place < MAP_STARTS);
                int spice = 0, rock = 0;
                for (int tile = 0; tile < map->side * map->side; tile++) {
                    const int way = unit_goal_distance(s.match, map->starts[place], tile);
                    const int ground = s.match->tiles[tile].ground;
                    spice += way <= REACH && has_spice(s.match, tile);
                    rock += way <= 14 && (ground == GROUND_ROCK || ground == GROUND_MOSTLY_ROCK || ground == GROUND_PARTIAL_ROCK);
                }
                CHECK(rock > 250 && spice > 60);
                most = spice > most ? spice : most;
                least = spice < least ? spice : least;
            }
            CHECK(4 * most <= 5 * least);
            skirmish_free(&s);
        }
    // An ally starts at one of the two places that are the nearest, and on the Divide on the same side of it.
    const Side two[4] = {{HOUSES, NORMAL, 1}, {HOUSES, NORMAL, 2}, {HOUSES, NORMAL, 2}, {HOUSES, NORMAL, 1}};
    for (uint32_t seed = 0; seed < 4; seed++) {
        Skirmish s = start(map, land, seed, 4, two);
        const int32_t a = yard_of(s.match, 0), b = yard_of(s.match, 3);
        CHECK(unit_goal_distance(s.match, a, b) <= unit_goal_distance(s.match, a, yard_of(s.match, 1)) + 3 ||
              unit_goal_distance(s.match, a, b) <= unit_goal_distance(s.match, a, yard_of(s.match, 2)) + 3);
        CHECK(strcmp(map->id, "divide") || (a / map->side < map->side / 2) == (b / map->side < map->side / 2));
        skirmish_free(&s);
    }
    // All four build, harvest and fight.
    Skirmish s = start(map, land, 5, 4, NULL);
    for (int i = 0; i < 20 * MINUTE; i++) skirmish_tick(&s);
    int lost = 0, spice = 0;
    for (int i = 0; i < 4; i++) {
        const Tally *t = &s.match->players[i].tally;
        CHECK(t->spice > 0); // one of a hundred has bad luck: worms, or it is beaten early
        spice += t->spice;
        lost += t->units_lost;
    }
    printf("%-14s %3d: the four harvest %d, %d, %d, %d in 20 minutes and lose %d units\n", map->id, map->side,
           (int)s.match->players[0].tally.spice, (int)s.match->players[1].tally.spice, (int)s.match->players[2].tally.spice,
           (int)s.match->players[3].tally.spice, lost);
    CHECK(lost > 0 && spice > 8000);
    skirmish_free(&s);
    free(land);
    return true;
}

// Two computers that are equal, for an hour and a half at most.
static void wins(const MapInfo *map, int count) {
    uint8_t *land = land_of(map);
    int won[MAP_STARTS] = {0}, open = 0;
    long minutes = 0;
    for (int seed = 0; seed < count; seed++) {
        Skirmish s = start(map, land, (uint32_t)seed, 2, NULL);
        while (s.match->tick < 90 * MINUTE && skirmish_result(&s, 0) == MATCH_ON)
            for (int i = 0; i < TICKS; i++) skirmish_tick(&s);
        const Result result = skirmish_result(&s, 0);
        minutes += s.match->tick / MINUTE;
        if (result == MATCH_ON)
            open++;
        else
            won[(seed + (result == MATCH_LOST ? 2 : 0)) % MAP_STARTS]++;
        skirmish_free(&s);
    }
    printf("%-14s won from the places %d, %d, %d, %d; %d not decided; %ld minutes each\n", map->id, won[0], won[1], won[2], won[3], open,
           minutes / count);
    free(land);
}

int main(int argc, char **argv) {
    bool good = true;
    for (int i = 0; i < MAP_COUNT; i++) {
        if (argc == 3 && !strcmp(maps[i].id, argv[1]))
            wins(maps + i, atoi(argv[2]));
        else if (argc == 1)
            good &= lies(maps + i) && map_find(maps[i].id) == i;
    }
    good &= map_find("nowhere") == -1;
    if (argc == 1)
        puts(good ? "PASS" : "FAIL");
    return !good;
}
