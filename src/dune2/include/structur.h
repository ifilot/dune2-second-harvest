/* Structures: the record (88 bytes; the pool has 80, in
 * v1.07 82) and the type table (19 rows of 96 bytes at 2B3D:000A). */
#ifndef DUNE2_STRUCTUR_H
#define DUNE2_STRUCTUR_H

#include "object.h"

/* Structure types: the index into the type table. */
enum { STRUCTURE_SLAB, STRUCTURE_SLAB4, STRUCTURE_PALACE,
    STRUCTURE_LIGHT_FACTORY, STRUCTURE_HEAVY_FACTORY, STRUCTURE_HI_TECH,
    STRUCTURE_IX, STRUCTURE_WOR, STRUCTURE_CONSTRUCTION_YARD,
    STRUCTURE_WINDTRAP, STRUCTURE_BARRACKS, STRUCTURE_STARPORT,
    STRUCTURE_REFINERY, STRUCTURE_REPAIR, STRUCTURE_WALL,
    STRUCTURE_TURRET, STRUCTURE_ROCKET_TURRET, STRUCTURE_SILO,
    STRUCTURE_OUTPOST,
    STRUCTURE_TYPES};

/* The bit of a structure type in a mask: ObjectType.requires,
 * House.structures. */
#define NEEDS(type) (1UL << (type))

/* StructureType.flags, besides the TYPE_ flags of object.h. */
#define TYPE_FACTORY        0x0002
#define TYPE_0004           0x0004  /* slabs and wall, which become
                                     * plain tiles; no reader */
#define TYPE_NOT_ON_SLAB    0x0008  /* needs ground with Landscape.slab */
#define TYPE_SHOWS_PARTNER  0x0010  /* busy while it has a partner, that
                                     * is VAR_LINK, not the member link
                                     * (link.c) */
#define TYPE_CAPTURABLE     0x0080  /* foot units of another house may
                                     * enter, to capture it */

/* A structure, 88 bytes. */
typedef struct Structure {
    OBJECT_MEMBERS;                 /* +00 link: the product in work or the
                                     * first unit inside, -1 none */
    int creator;                    /* +47 first owner */
    int image_offset;               /* +49 turrets: direction 0..7 */
    unsigned char unused_4b;        /* +4B no reader in the program */
    int product;                    /* +4C type selected or in work */
    char upgrade_level;             /* +4E upgrades done, 0..3 */
    char upgrade_left;              /* +4F counts from 100 down while an
                                     * upgrade runs; 0: none to be had */
    unsigned countdown;             /* +50 work left, 8.8; of a palace the
                                     * time to its next action, in units
                                     * of 60 ticks */
    unsigned cost_rest;             /* +52 part of a credit of the price
                                     * not taken yet, of 256 */
    int state;                      /* +54 STRUCTURE_STATE_... */
    int hitpoints_max;              /* +56 limit set by power */
} Structure;

/* Structure.flags, besides the OBJECT_ flags of object.h. */
#define STRUCTURE_FLAG_DECAYS       0x0400  /* set when a structure is
                                             * placed, cleared for those
                                             * of the scenario: loses
                                             * strength above half */
#define STRUCTURE_FLAG_REPAIRING    0x2000  /* repair in progress */
#define STRUCTURE_FLAG_ON_HOLD      0x4000  /* production waits: stopped by
                                             * the player, by a repair or
                                             * an upgrade, or for want of
                                             * credits */

/* Structure.events. */
#define STRUCTURE_EVENT_UPGRADING   0x0002  /* an upgrade is in progress */

/* Structure.state: the index of StructureType.animation. It is -1 from
 * creation until the first state is set (0 in the editor). */
enum {
    STRUCTURE_STATE_IDLE, STRUCTURE_STATE_BUSY, STRUCTURE_STATE_READY
};

/* StructureType.layout: the footprint, and the first index of the
 * layout tables (layout_tile_offsets and the others). The name gives
 * columns by rows. */
enum {
    LAYOUT_1X1, LAYOUT_2X1, LAYOUT_1X2, LAYOUT_2X2, LAYOUT_2X3,
    LAYOUT_3X2, LAYOUT_3X3,
    LAYOUTS
};

/* The command argument of structure_request below 0; from 0 up it is
 * the type to build. */
#define REQUEST_WINDOW  (-1)        /* open the factory window */
#define REQUEST_FIRST   (-2)        /* take the first type on offer */
#define REQUEST_UPGRADE (-3)        /* start an upgrade; no caller */

/* A structure type, 96 bytes. */
typedef struct StructureType {
    OBJECT_TYPE_MEMBERS;            /* +00 */
    unsigned long enters;           /* +32 unit types of its own house let
                                     * in, a mask */
    unsigned storage;               /* +36 spice capacity */
    int power;                      /* +38 negative: produces */
    int layout;                     /* +3A footprint */
    int icon_group;                 /* +3C in ICON.MAP */
    unsigned far *animation[3];     /* +3E by structure state */
    int products[8];                /* +4A unit types, -1 none */
    int upgrade_campaign[3];        /* +5A for upgrade 1, 2 and 3, counted
                                     * from 1; 0 none */
} StructureType;

#endif
