// Something to try the rules and the window with, until there are bases and
// opponents: a map with units of three houses, and a base for each if wanted. The
// player has one of them, the others are sent to a place somewhere now and then.
#pragma once
#include "match.h"

enum { DEMO_HOUSES = 3, DEMO_PLAYER = 1 }; // Atreides, by the numbers of the game

typedef struct {
    Match *match;
    int start[DEMO_HOUSES]; // the tile that the units of a house stand around
    int base[DEMO_HOUSES];  // that of its base, or the same
    uint32_t random;        // for the others; the match has its own
} Demo;

// NULL in match when a map of that size is not possible.
Demo demo_new(uint32_t seed, int side, bool bases);
void demo_tick(Demo *d); // with that of the match
