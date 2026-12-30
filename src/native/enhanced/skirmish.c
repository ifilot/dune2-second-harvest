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

Skirmish skirmish_new(const SkirmishSetup *setup) {
    static const House order[] = {HOUSE_HARKONNEN, HOUSE_ATREIDES, HOUSE_ORDOS};
    enum { PLAYABLE = sizeof order / sizeof *order };
    Skirmish s = {0};
    const int players = setup->players;
    if (players < 2)
        return s;
    House *houses = match_room(NULL, players, sizeof *houses);
    int32_t *starts = match_room(NULL, players, sizeof *starts);
    int first = 0;
    while (first < PLAYABLE - 1 && order[first] != setup->house) first++;
    for (int i = 0; i < players; i++)
        houses[i] = order[(first + i) % PLAYABLE];
    if (setup->side >= MAP_LEAST)
        terrain_starts(setup->side, setup->side, players, setup->seed, starts);
    s.match = match_new(&(MatchSetup){.width = setup->side,
                                      .height = setup->side,
                                      .seed = setup->seed,
                                      .houses = houses,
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
            computer_open(s.computers + s.computer_count++, i, setup->difficulty, starts[i], setup->seed);
        if (!good)
            skirmish_free(&s);
    }
    free(houses);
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

void skirmish_tick(Skirmish *s) {
    for (int i = 0; i < s->computer_count; i++)
        computer_tick(s->computers + i, s->match);
    match_tick(s->match);
}

bool player_alive(const Match *m, int player) {
    for (int i = 0; i < m->building_count; i++)
        if (m->buildings[i].id && m->buildings[i].player == player)
            return true;
    return false;
}

Result skirmish_result(const Skirmish *s, int player) {
    if (!player_alive(s->match, player))
        return MATCH_LOST;
    for (int i = 0; i < s->match->player_count; i++)
        if (i != player && player_alive(s->match, i))
            return MATCH_ON;
    return MATCH_WON;
}

// As in Classic: what was destroyed and lost, what there is, and for who has won
// the minutes below 45.
static int32_t score_of(const Match *m, int player) {
    enum { SOON = 45, MINUTE = 60 * TICKS };
    const Player *p = m->players + player;
    int32_t score = p->tally.worth > 0 ? p->tally.worth : 0;
    bool alone = player_alive(m, player);
    for (int i = 0; i < m->player_count; i++)
        alone &= i == player || !player_alive(m, i);
    for (int i = 0; i < m->building_count; i++)
        if (m->buildings[i].id && m->buildings[i].player == player)
            score += building_rules[m->buildings[i].type].cost / 100;
    const int minutes = (int)(m->tick / MINUTE) + 1;
    return score + p->credits / 100 + (alone && minutes < SOON ? SOON - minutes : 0);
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
