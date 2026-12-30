/* Teams of computer units: the record (83 bytes, pool of 16). */
#ifndef DUNE2_TEAM_H
#define DUNE2_TEAM_H

#include "types.h"
#include "script.h"

#define TEAM_POOL 16

/* Team.action and Team.initial_action, in the order of the words of
 * team_action_names (Normal, Staging, Flee, Kamikaze, Guard). */
enum {
    TEAM_ACTION_NORMAL, TEAM_ACTION_STAGING, TEAM_ACTION_FLEE,
    TEAM_ACTION_KAMIKAZE, TEAM_ACTION_GUARD,
    TEAM_ACTIONS
};

typedef struct Team {
    int index;                      /* +00 */
    int used;                       /* +02 */
    int members;                    /* +04 */
    int minimum;                    /* +06 with no more members it
                                     * may lose them to other teams */
    int maximum;                    /* +08 */
    int kind;                       /* +0A movement class of its units */
    int action;                     /* +0C */
    int initial_action;             /* +0E */
    int owner;                      /* +10 house */
    unsigned char unused_12[2];     /* +12 no reader in the program */
    Position center;                /* +14 */
    unsigned staging_tile;          /* +18 where it gathers, 0: none */
    Reference target;               /* +1A */
    unsigned delay;                 /* +1C passes of team_update_all to
                                     * wait before the next script step */
    Script script;                  /* +1E */
} Team;

#endif
