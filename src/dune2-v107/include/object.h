/* What units and structures have in common: the head of the record and
 * the head of the type row. The code reaches both kinds through one
 * pointer in many places (scripts, the factory window, links), so the
 * common members are declared once, as a member list that Object, Unit
 * and Structure (ObjectType, UnitType, StructureType) all start with. */
#ifndef DUNE2_OBJECT_H
#define DUNE2_OBJECT_H

#include "types.h"
#include "script.h"

/* Head of a unit or structure record, 71 bytes. */
#define OBJECT_MEMBERS \
    unsigned index;                 /* +00 slot in the pool */ \
    char type;                      /* +02 row of the type table */ \
    char link;                      /* +03 index of the unit held inside */ \
                                    /* or in work (construction yard: of */ \
                                    /* the structure in work), -1 none */ \
    unsigned flags;                 /* +04 OBJECT_... */ \
    unsigned events;                /* +06 */ \
    char owner;                     /* +08 house */ \
    unsigned char seen;             /* +09 one bit for each house */ \
    Position position;              /* +0A */ \
    int hitpoints;                  /* +0E */ \
    unsigned delay;                 /* +10 script rounds (5 ticks) to wait */ \
    Script script                   /* +12 */

typedef struct Object { OBJECT_MEMBERS; } Object;

/* Object.flags */
#define OBJECT_USED         0x0001  /* the slot is in use */
#define OBJECT_ALLOCATED    0x0002  /* still in play: cleared when a
                                     * structure, or a unit of the
                                     * player, starts to die, before the
                                     * slot is free */
#define OBJECT_OFF_MAP      0x0004

/* Object.events, bit 0: set in every unit record and in no structure
 * record, so that a routine given either kind can tell them apart. */
#define OBJECT_EVENT_IS_UNIT 0x0001

/* Head of a unit type or structure type row, 50 bytes. */
#define OBJECT_TYPE_MEMBERS \
    int label_text;                 /* +00 text number of the short name */ \
    char far *name;                 /* +02 as the scenario files write it */ \
    int name_text;                  /* +06 text number of the long name */ \
    char far *picture;              /* +08 WSA file name, or null */ \
    unsigned flags;                 /* +0C TYPE_... */ \
    unsigned spawn_chance;          /* +0E of 256: a soldier survives; */ \
                                    /* for each tile of a structure */ \
    int hitpoints;                  /* +10 */ \
    int sight;                      /* +12 radius uncovered, in tiles */ \
    int icon;                       /* +14 image number */ \
    int cost;                       /* +16 credits */ \
    int build_time;                 /* +18 in work steps of 30 ticks */ \
    int campaign;                   /* +1A campaign from which a */ \
                                    /* structure is offered, from 1; */ \
                                    /* not read for units */ \
    unsigned long requires;         /* +1C mask of the structures needed */ \
    char sort_rank;                 /* +20 order in the build list */ \
    char upgrade_level;             /* +21 level required */ \
    int actions[4];                 /* +22 orders offered; unit types only */ \
    char available;                 /* +2A written at run time */ \
    int hint_text;                  /* +2B hint shown once, 0 none */ \
    int build_priority;             /* +2D a computer house prefers */ \
                                    /* the unit type with the highest */ \
    int target_priority;            /* +2F added to it: worth as a target */ \
    unsigned char houses            /* +31 one bit for each house */

typedef struct ObjectType { OBJECT_TYPE_MEMBERS; } ObjectType;

/* ObjectType.flags of the unit types; those of the structure types are in
 * structur.h. */
#define TYPE_SHADOW             0x0001  /* an aircraft with a shadow */
#define TYPE_BLUR               0x0020  /* drawn as a wavy picture of what
                                         * is behind it */
#define TYPE_TURRET             0x0040  /* the turret turns by itself, and
                                         * the unit can shoot while it
                                         * drives elsewhere */
#define TYPE_MAY_CALL_CARRIER   0x0100
#define TYPE_NO_LOSS_MESSAGE    0x0200  /* no spoken message when it dies */
#define TYPE_SELECT_CYCLE       0x0400  /* selection_cycle stops at it */
#define TYPE_FULL_SCRIPT_RATE   0x0800  /* as many script steps outside the
                                         * view as inside it */
#define TYPE_TARGETS_AIRCRAFT   0x1000  /* v1.07: new, units only: may aim
                                         * at an aircraft */
#define TYPE_MAY_BE_TARGET      0x2000  /* v1.07: new, units only: may be
                                         * chosen as a target */

/* ObjectType.available below 0: the item is shown gray in the factory
 * window and cannot be ordered. */
#define AVAILABLE_GRAY (-1)

/* State of an iteration over a pool: units, structures, teams. */
typedef struct PoolSearch {
    int owner;                      /* house, -1 = any */
    int type;                       /* -1 = any */
    int index;                      /* last position returned */
} PoolSearch;

#endif
