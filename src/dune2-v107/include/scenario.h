/* The scenario record: the 230 bytes at DS:83D7 that a saved game
 * stores as one block. */
#ifndef DUNE2_SCENARIO_H
#define DUNE2_SCENARIO_H

#include "types.h"

/* Where units arrive: Reinforcement.location and the first argument
 * of Calculated_Cell (map.c), in the order of the words a scenario file
 * uses. */
enum {
    LOCATION_NORTH, LOCATION_EAST, LOCATION_SOUTH, LOCATION_WEST,
    LOCATION_AIR,                   /* a random tile of the map */
    LOCATION_VISIBLE,               /* a tile inside the view */
    LOCATION_ENEMY_BASE, LOCATION_HOME_BASE
};

/* The length of Scenario.reinforcements. */
#define REINFORCEMENT_SLOTS 16

/* Scenario.version of this program. */
#define SCENARIO_VERSION 0x290  /* v1.07: v1.0 has 257h */

/* The bits of Scenario.win_flags (what ends a level) and of
 * Scenario.lose_flags (what makes the end a win). Some files also set 0010h
 * in WinFlags; nothing reads it. */
#define SCENARIO_ENEMY_STRUCTURES   0x0001  /* the others have none */
#define SCENARIO_OWN_STRUCTURES     0x0002  /* the player has none (win
                                             * flags) or has some (lose
                                             * flags) */
#define SCENARIO_QUOTA              0x0004  /* the spice quota is met */
#define SCENARIO_TIMEOUT            0x0008  /* the time has run out */

/* scenario_request: what the main loop is asked to do next. */
enum {
    SCENARIO_REQUEST_NONE, SCENARIO_REQUEST_START,
    SCENARIO_REQUEST_NEW_GAME
};

typedef struct Reinforcement {
    int unit_index;                 /* -1: none */
    int location;
    int left;                       /* steps to go; house_update_all
                                     * makes one in 600 ticks */
    int between;                    /* what `left` gets again with
                                     * `repeat` */
    int repeat;
} Reinforcement;

typedef struct Scenario {
    unsigned version;               /* +00 SCENARIO_VERSION */
    int score;                      /* +02 */
    unsigned win_flags;             /* +04 when a mission ends */
    unsigned lose_flags;            /* +06 what makes it a win */
    long seed;                      /* +08 */
    int map_scale;                  /* +0C row of map_bounds, 0..2 */
    unsigned timeout;               /* +0E no reader */
    char brief_picture[14];         /* +10 */
    char win_picture[14];           /* +1E */
    char lose_picture[14];          /* +2C */
    unsigned allied_units_lost;     /* +3A */
    unsigned enemy_units_lost;      /* +3C */
    unsigned allied_structures_lost;    /* +3E */
    unsigned enemy_structures_lost;     /* +40 */
    unsigned allied_spice;          /* +42 */
    unsigned enemy_spice;           /* +44 */
    Reinforcement reinforcements[REINFORCEMENT_SLOTS];  /* +46 */
} Scenario;

#endif
