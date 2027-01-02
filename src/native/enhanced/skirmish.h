// A match from its start to its end: every player begins with a construction
// yard and a few units, and has lost when no building is left.
#pragma once
#include "computer.h"

// One of the players; the first one is the player at the screen.
typedef struct {
    House house;           // or HOUSES: the next one in the order that the first begins
    Difficulty difficulty; // of the computer that plays for it
    int team;              // who has the same number fights together
} Side;

enum { MAP_PLACES = 4 };
typedef struct {
    uint32_t seed;
    int side;
    House house;   // of the first player; the others get those that follow
    int players;   // at least 2
    bool watched;  // the computer plays for the first one too
    Difficulty difficulty; // of all the computers
    // A map that is laid out in place of a landscape of the seed, which then only says who
    // begins where; side is that of the map.
    const uint8_t *land;     // as in MatchSetup, or NULL
    const int32_t *places;   // MAP_PLACES of them around the middle, for that many players at most
    const Side *sides; // for each of the players, in place of house and difficulty; or NULL: everybody alone
    int32_t credits;
    uint32_t peace;
    bool fades; // Match.fades
    bool worms; // there are sandworms
} SkirmishSetup;

typedef enum { MATCH_ON, MATCH_WON, MATCH_LOST } Result;

typedef struct {
    Match *match;
    Computer *computers;
    int computer_count;
    int32_t start; // of the first player
} Skirmish;

enum { START_CREDITS = 2500, START_PEACE = 60 * TICKS };

// NULL in match when that map is not possible, or when all are in one team.
Skirmish skirmish_new(const SkirmishSetup *setup);
void skirmish_free(Skirmish *s);
void skirmish_tick(Skirmish *s);
bool player_alive(const Match *m, int player);
Result skirmish_result(const Skirmish *s, int player);

// How a match went, as it stood when it was decided.
typedef struct {
    uint32_t tick; // 0: it is not decided
    int count;
    struct {
        House house;
        int32_t score;
        Tally tally;
    } lines[PLAYERS_MOST]; // one for each player, in their order
} Results;
Results skirmish_results(const Match *m);
