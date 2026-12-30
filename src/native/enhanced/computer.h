// The computer opponent: it looks at the match once a second and gives the same
// orders as the player, with match_order. It pays the same prices and gets
// nothing for free, at every difficulty: that is only how well it plays. It knows no more
// of the map than the player would: what its units and buildings have seen.
#pragma once
#include "match.h"

typedef enum { EASY, NORMAL, HARD, DIFFICULTIES } Difficulty;

enum { SCOUTS_MOST = 6 };

typedef struct {
    int player;
    Difficulty difficulty;
    uint32_t random;   // of its own, so that a match can be repeated
    int32_t home;      // a tile in its base
    int32_t enemy;     // a tile of the nearest building of an enemy that it knows of, or NOWHERE
    UnitId scouts[SCOUTS_MOST]; // who looks for one, or 0
    int32_t rally;     // where its units wait
    int waves;         // attacks so far
    uint32_t rested;   // the tick from which it has had nobody out
    UnitId *strike;    // the units that are out to attack
    int strike_count, strike_room;
    int32_t stage;     // where they come together before they go in, or NOWHERE
    uint32_t left;     // the tick at which they went off
    uint32_t blocked[BUILDING_TYPES]; // there is no place for it: not before this tick again
} Computer;

void computer_open(Computer *c, int player, Difficulty difficulty, int32_t home, uint32_t seed);
void computer_close(Computer *c);
void computer_tick(Computer *c, Match *m); // before each match_tick
