// A match from its start to its end: every player begins with a construction
// yard and a few units, and has lost when no building is left.
#pragma once
#include "computer.h"

typedef struct {
    uint32_t seed;
    int side;
    House house;   // of the first player; the others get those that follow
    int players;   // at least 2
    bool watched;  // the computer plays for the first one too
    Difficulty difficulty; // of all the computers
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

// NULL in match when that map is not possible.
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
