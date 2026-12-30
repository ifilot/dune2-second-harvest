// How long a unit takes from one tile to another, next to Classic 1.0.7: the
// journeys that travel_reference.py measured in the original program. On open
// ground Enhanced has to take as long, tile for tile. Over a landscape it may
// be quicker, because it finds the shortest way, and never much slower.
// With an argument every journey is printed.
#include "match.h"
#include <stdio.h>
#include <stdlib.h>

typedef struct {
    UnitType type;
    int ground, seed, from, to, facing, ticks, steps;
} Journey;
static const Journey journeys[] = {
#include "travel.inc"
};
enum { SIDE = 64, JOURNEYS = sizeof journeys / sizeof *journeys };

static int image_of(Match *m, int ground) {
    for (int i = 0; i < SIDE * SIDE; i++)
        if (m->tiles[i].ground == ground)
            return m->tiles[i].image;
    return 0;
}

// Ticks, 0 when it does not get there.
static int travel(const Journey *j, int *steps) {
    Match *m = match_new(&(MatchSetup){.width = SIDE, .height = SIDE, .seed = j->ground < 0 ? (uint32_t)j->seed : 1});
    if (j->ground >= 0) {
        const uint8_t image = (uint8_t)image_of(m, j->ground);
        for (int i = 0; i < SIDE * SIDE; i++)
            m->tiles[i].image = image, m->tiles[i].ground = (uint8_t)j->ground;
        search_ground_changed(m);
    }
    const UnitId id = match_place(m, j->type, 0, j->from % SIDE, j->from / SIDE, (uint8_t)j->facing);
    match_order(m, &(Order){.kind = ORDER_MOVE, .player = 0, .tile = j->to, .units = &id, .count = 1});
    const Unit *u = match_unit(m, id);
    int ticks = 0, tile = j->from;
    *steps = 0;
    while (u && u->tile != j->to && ++ticks < 40000) {
        match_tick(m);
        *steps += u->tile != tile;
        tile = u->tile;
    }
    const bool there = u && u->tile == j->to;
    match_free(m);
    return there ? ticks : 0;
}

int main(int argc, char **argv) {
    (void)argv;
    int failed = 0, open = 0, wide = 0;
    double least = 9, most = 0, sum = 0;
    for (int i = 0; i < JOURNEYS; i++) {
        const Journey *j = journeys + i;
        int steps;
        const int ticks = travel(j, &steps), off = ticks - j->ticks;
        const double share = (double)ticks / j->ticks;
        bool good;
        if (j->ground >= 0) {
            // As many steps of the same length. Classic counts to where the
            // unit stands in the middle of the last tile, and there it waits
            // for its script, up to 15 ticks, which here belong to the step.
            good = ticks && steps == j->steps && off >= 0 && off < 20;
            open++;
        } else {
            good = ticks && share < 1.05;
            least = share < least ? share : least;
            most = share > most ? share : most;
            sum += share;
            wide++;
        }
        failed += !good;
        if (argc > 1 || !good)
            printf("%-12s ground %2d map %5d  %4d to %4d: %5d ticks for %2d tiles, Classic %5d for %2d%s\n",
                   unit_rules[j->type].name, j->ground, j->seed, j->from, j->to, ticks, steps, j->ticks,
                   j->steps, good ? "" : "  <--");
    }
    printf("%d journeys on open ground, %d over landscapes: %.2f to %.2f of the time of Classic, %.2f on average\n",
           open, wide, least, most, sum / wide);
    printf(failed ? "FAIL: %d\n" : "PASS\n", failed);
    return failed != 0;
}
