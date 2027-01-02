#include "skirmish.h"
#include <stdlib.h>

static const UnitType first_units[] = {UNIT_TANK, UNIT_QUAD, UNIT_QUAD};

// The nearest place for the yard that vehicles can get away from.
static int32_t yard_place(Match *m, int player, int32_t start, int region) {
    int32_t best = NOWHERE;
    int least = 0;
    for (int tile = 0; tile < m->width * m->height; tile++) {
        const int way = unit_goal_distance(m, start, tile);
        if ((best == NOWHERE || way < least) && search_region(m, UNIT_TANK, tile) == region &&
            building_site(m, BUILDING_CONSTRUCTION_YARD, player, tile % m->width, tile / m->width) != NO_SITE)
            best = tile, least = way;
    }
    return best;
}

static bool begin(Match *m, int player, int32_t start, int region) {
    const int32_t yard = yard_place(m, player, start, region);
    if (yard == NOWHERE || !match_build(m, BUILDING_CONSTRUCTION_YARD, player, yard % m->width, yard / m->width))
        return false;
    for (size_t i = 0; i < sizeof first_units / sizeof *first_units; i++) {
        int32_t best = NOWHERE;
        int least = 0;
        for (int tile = 0; tile < m->width * m->height; tile++) {
            const int x = tile % m->width - yard % m->width, y = tile / m->width - yard / m->width;
            const int way = unit_goal_distance(m, yard, tile);
            // With a way between them and the yard.
            if (x >= -1 && y >= -1 && x <= 2 && y <= 2)
                continue;
            if ((best == NOWHERE || way < least) && m->tiles[tile].unit == NOWHERE &&
                search_region(m, UNIT_TANK, tile) == region)
                best = tile, least = way;
        }
        if (best == NOWHERE || !match_place(m, first_units[i], player, best % m->width, best / m->width, 128))
            return false;
    }
    return true;
}

// Out of as many places as there are players, or more. Those of a team get some that are
// near each other; where everybody is alone they are taken in their order.
static void take_places(int32_t *places, int place_count, const Side *sides, int32_t *starts, int count, int width) {
    for (int i = 0; i < count; i++)
        starts[i] = NOWHERE;
    for (int i = 0; i < count; i++)
        for (int k = i; k < count; k++) { // first itself, then its allies
            if (starts[k] != NOWHERE || (sides ? sides[k].team != sides[i].team : k != i))
                continue;
            int best = NOWHERE, least = 0;
            for (int at = 0; at < place_count; at++) {
                if (places[at] == NOWHERE)
                    continue;
                const int x = places[at] % width - starts[i] % width, y = places[at] / width - starts[i] / width;
                const int way = k == i ? at : x * x + y * y;
                if (best == NOWHERE || way < least)
                    best = at, least = way;
            }
            starts[k] = places[best];
            places[best] = NOWHERE;
        }
}

Skirmish skirmish_new(const SkirmishSetup *setup) {
    static const House order[] = {HOUSE_HARKONNEN, HOUSE_ATREIDES, HOUSE_ORDOS};
    enum { PLAYABLE = sizeof order / sizeof *order };
    Skirmish s = {0};
    const int players = setup->players;
    if (players < 2 || (setup->land && players > MAP_PLACES))
        return s;
    bool alone = true;
    for (int i = 1; setup->sides && i < players; i++)
        alone &= setup->sides[i].team == setup->sides[0].team;
    if (setup->sides && alone)
        return s;
    House *houses = match_room(NULL, players, sizeof *houses);
    int32_t *starts = match_room(NULL, players, sizeof *starts);
    int *teams = match_room(NULL, players, sizeof *teams);
    int first = 0;
    while (first < PLAYABLE - 1 && order[first] != (setup->sides ? setup->sides[0].house : setup->house)) first++;
    for (int i = 0; i < players; i++) {
        houses[i] = setup->sides && setup->sides[i].house != HOUSES ? setup->sides[i].house : order[(first + i) % PLAYABLE];
        teams[i] = setup->sides ? setup->sides[i].team : i;
    }
    if (setup->side >= MAP_LEAST) {
        int32_t *places = match_room(NULL, players + MAP_PLACES, sizeof *places);
        if (setup->land) // the first two across from each other, and not always the same ones
            for (int i = 0; i < MAP_PLACES; i++)
                places[i] = setup->places[(setup->seed + (uint32_t)i * 2 + (uint32_t)i / 2) % MAP_PLACES];
        else
            terrain_starts(setup->side, setup->side, players, setup->seed, places);
        take_places(places, setup->land ? MAP_PLACES : players, setup->sides, starts, players, setup->side);
        free(places);
    }
    s.match = match_new(&(MatchSetup){.width = setup->side,
                                      .height = setup->side,
                                      .seed = setup->seed,
                                      .houses = houses,
                                      .teams = teams,
                                      .land = setup->land,
                                      .player_count = players,
                                      .credits = setup->credits,
                                      .starts = starts,
                                      .peace = setup->peace,
                                      .new_spice = true});
    if (s.match) {
        const int region = search_largest(s.match);
        bool good = true;
        for (int i = 0; i < players && good; i++)
            good = begin(s.match, i, starts[i], region);
        s.start = starts[0];
        s.match->fog = true; // the places of the bases had to be found first
        s.match->fades = setup->fades;
        match_watch(s.match);
        if (setup->worms)
            worms_begin(s.match);
        s.computers = match_room(NULL, players, sizeof *s.computers);
        for (int i = setup->watched ? 0 : 1; i < players; i++)
            computer_open(s.computers + s.computer_count++, i, setup->sides ? setup->sides[i].difficulty : setup->difficulty, starts[i], setup->seed);
        if (!good)
            skirmish_free(&s);
    }
    free(houses);
    free(teams);
    free(starts);
    return s;
}

void skirmish_free(Skirmish *s) {
    for (int i = 0; i < s->computer_count; i++)
        computer_close(s->computers + i);
    free(s->computers);
    match_free(s->match);
    *s = (Skirmish){0};
}

static bool team_alive(const Match *m, int player) {
    for (int i = 0; i < m->player_count; i++)
        if (m->players[player].allies >> i & 1 && player_alive(m, i))
            return true;
    return false;
}

void skirmish_tick(Skirmish *s) {
    for (int i = 0; i < s->computer_count; i++)
        computer_tick(s->computers + i, s->match);
    match_tick(s->match);
    Match *m = s->match;
    for (int i = 0; m->tick % TICKS == 0 && i < m->player_count; i++) {
        const bool beaten = !player_alive(m, i) && team_alive(m, i);
        if (beaten && !m->players[i].beaten)
            player_notice(m, i, NOTICE_BEATEN);
        m->players[i].beaten = beaten; // an MCV can still make a new base
    }
}

bool player_alive(const Match *m, int player) {
    for (int i = 0; i < m->building_count; i++)
        if (m->buildings[i].id && m->buildings[i].player == player)
            return true;
    return false;
}

Result skirmish_result(const Skirmish *s, int player) {
    if (!team_alive(s->match, player))
        return MATCH_LOST;
    for (int i = 0; i < s->match->player_count; i++)
        if (match_enemies(s->match, player, i) && player_alive(s->match, i))
            return MATCH_ON;
    return MATCH_WON;
}

// As in Classic: what was destroyed and lost, what there is, and for who has won
// the minutes below 45.
static int32_t score_of(const Match *m, int player) {
    enum { SOON = 45, MINUTE = 60 * TICKS };
    const Player *p = m->players + player;
    int32_t score = p->tally.worth > 0 ? p->tally.worth : 0;
    bool won = team_alive(m, player);
    for (int i = 0; i < m->player_count; i++)
        won &= !match_enemies(m, player, i) || !player_alive(m, i);
    for (int i = 0; i < m->building_count; i++)
        if (m->buildings[i].id && m->buildings[i].player == player)
            score += building_rules[m->buildings[i].type].cost / 100;
    const int minutes = (int)(m->tick / MINUTE) + 1;
    return score + p->credits / 100 + (won && minutes < SOON ? SOON - minutes : 0);
}

Results skirmish_results(const Match *m) {
    Results results = {.tick = m->tick, .count = m->player_count};
    for (int i = 0; i < m->player_count; i++) {
        results.lines[i].house = m->players[i].house;
        results.lines[i].score = score_of(m, i);
        results.lines[i].tally = m->players[i].tally;
    }
    return results;
}
