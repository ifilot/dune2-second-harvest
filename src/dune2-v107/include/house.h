/* Houses: the record (66 bytes, pool of 6) and the type table (6 rows
 * of 30 bytes at DS:3394). */
#ifndef DUNE2_HOUSE_H
#define DUNE2_HOUSE_H

#include "types.h"

enum {
    HOUSE_HARKONNEN, HOUSE_ATREIDES, HOUSE_ORDOS, HOUSE_FREMEN,
    HOUSE_SARDAUKAR, HOUSE_MERCENARY,
    HOUSE_TYPES
};

/* The length of House.rebuild. */
#define REBUILD_SLOTS 5

/* A house in play, 66 bytes. */
typedef struct House {
    int index;                      /* +00 */
    unsigned harvesters;            /* +02 harvesters still owed */
    unsigned flags;                 /* +04 HOUSE_FLAG_... */
    unsigned unit_count;            /* +06 */
    unsigned unit_maximum;          /* +08 */
    unsigned enemies;               /* +0A units of enemies it has seen */
    unsigned allies;                /* +0C and of itself and its allies */
    unsigned long structures;       /* +0E structure types it has on the
                                     * map, a mask */
    unsigned credits;               /* +12 */
    unsigned storage;               /* +14 spice capacity */
    int power_available;            /* +16 */
    int power_required;             /* +18 */
    int windtraps;                  /* +1A how many it has */
    unsigned quota;                 /* +1C credits to reach */
    Position location;              /* +1E of the palace, else of the
                                     * first structure */
    unsigned char unused_22[2];     /* +22 no reader in the program */
    unsigned attack_unit;           /* +24 countdowns of the warnings, in
                                     * units of 900 ticks */
    unsigned attack_worm;           /* +26 */
    unsigned attack_structure;      /* +28 */
    int delivery_delay;             /* +2A until the starport delivery, in
                                     * units of 180 ticks; v1.07: signed */
    int delivery_head;              /* +2C first unit of the delivery, -1
                                     * none */
    struct {
        int type;
        int tile;
    } rebuild[REBUILD_SLOTS];       /* +2E structures lost, to build again;
                                     * type 0: the entry is free */
} House;

/* House.flags. */
#define HOUSE_FLAG_USED     0x0001  /* the pool slot is in use */
#define HOUSE_FLAG_HUMAN    0x0002  /* the house of the player */
#define HOUSE_FLAG_ALERTED  0x0004  /* house_alert has run: a computer
                                     * house reacts once */
#define HOUSE_FLAG_CONTACT  0x0008  /* a ground unit of an enemy has
                                     * been seen; set on both houses */
#define HOUSE_FLAG_RADAR    0x0010  /* the radar screen is on: an
                                     * outpost and enough power */

/* HouseType.palace_action: what the palace of the house does. */
enum { PALACE_MISSILE = 1, PALACE_FREMEN, PALACE_SABOTEUR };

/* A house type, 30 bytes. */
typedef struct HouseType {
    char far *name;                 /* +00 */
    int susceptibility;             /* +04 of 256: chance that a deviation
                                     * takes hold and that infantry cut
                                     * down by half retreats; also what
                                     * one hit takes off a deviation */
    int wear;                       /* +06 chance of wear on tracked units */
    int decay;                      /* +08 what a decaying structure loses at
                                     * a time, less 1 (struscr.c) */
    int color;                      /* +0A radar color */
    int palace_delay;               /* +0C between palace actions, in units
                                     * of 60 ticks */
    int delivery_time;              /* +0E of a starport delivery, in units of
                                     * 180 ticks */
    int voice_letter;               /* +10 replaces a letter of voice files */
    int palace_action;              /* +12 PALACE_... */
    int win;                        /* +14 MUSIC_ numbers: mission won, */
    int loss;                       /* +16 lost, */
    int brief;                      /* +18 briefing */
    char far *voice_file;           /* +1A */
} HouseType;

#endif
