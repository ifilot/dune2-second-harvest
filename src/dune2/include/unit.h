/* Units: the record (128 bytes, pool of 102) and the type table (27
 * rows of 90 bytes at 2BB5:0000). */
#ifndef DUNE2_UNIT_H
#define DUNE2_UNIT_H

#include "object.h"

#define UNIT_POOL 102

/* Unit types: the index into the type table. */
enum {
    UNIT_CARRYALL, UNIT_THOPTER, UNIT_INFANTRY, UNIT_TROOPERS,
    UNIT_SOLDIER, UNIT_TROOPER, UNIT_SABOTEUR, UNIT_LAUNCHER,
    UNIT_DEVIATOR, UNIT_TANK, UNIT_SIEGE_TANK, UNIT_DEVASTATOR,
    UNIT_SONIC_TANK, UNIT_TRIKE, UNIT_RAIDER_TRIKE, UNIT_QUAD,
    UNIT_HARVESTER, UNIT_MCV, UNIT_DEATH_HAND, UNIT_ROCKET,
    UNIT_AROCKET, UNIT_GROCKET, UNIT_MINIROCKET, UNIT_BULLET,
    UNIT_SONIC_BLAST, UNIT_SANDWORM, UNIT_FRIGATE,
    UNIT_TYPES
};

/* Unit actions (the action table at 2D09:006E). */
enum {
    ACTION_ATTACK, ACTION_MOVE, ACTION_RETREAT, ACTION_GUARD,
    ACTION_AREA_GUARD, ACTION_HARVEST, ACTION_RETURN, ACTION_STOP,
    ACTION_AMBUSH, ACTION_SABOTAGE, ACTION_DIE, ACTION_HUNT,
    ACTION_DEPLOY, ACTION_DESTRUCT,
    ACTION_TYPES
};

/* The entry of ObjectType.actions that a unit of the player starts
 * with; a unit of a computer house starts with computer_action. */
#define ACTION_SLOT_DEFAULT 3

/* UnitType.movement: index into the speed table of a kind of ground. */
enum {
    MOVEMENT_FOOT, MOVEMENT_TRACKED, MOVEMENT_HARVESTER,
    MOVEMENT_WHEELED, MOVEMENT_AIR, MOVEMENT_SLITHER,
    MOVEMENT_TYPES
};

/* UnitType.category; only PROJECTILE and TRANSPORT are tested. */
enum {
    CATEGORY_FOOT, CATEGORY_LIGHT_VEHICLE, CATEGORY_TANK,
    CATEGORY_LAUNCHER_CLASS, CATEGORY_AIR_COMBAT, CATEGORY_TRANSPORT,
    CATEGORY_PROJECTILE, CATEGORY_OTHER
};

/* UnitType.display: how the map painter picks the image. */
enum {
    DISPLAY_STILL, DISPLAY_DIRECTIONS, DISPLAY_DIRECTIONS_16,
    DISPLAY_STEPS_3, DISPLAY_STEPS_4, DISPLAY_WINGS
};

/* The length of Unit.route. */
#define ROUTE_STEPS 14

/* One facing of a unit: the body, and the turret if it has one. 256 to
 * the full turn, 0 is up (north), 64 right. */
typedef struct Facing {
    char speed;                     /* +0 signed step for each turning
                                     * round (4 ticks), 0 at rest */
    unsigned char target;           /* +1 the facing it turns to */
    unsigned char current;          /* +2 */
} Facing;

/* A unit, 128 bytes. */
typedef struct Unit {
    OBJECT_MEMBERS;                 /* +00 */
    unsigned char unused_47[2];     /* +47 no reader in the program */
    Position destination;           /* +49 end of the step under way, 0
                                     * none; of a shot where it goes */
    Reference origin;               /* +4D home, or who fired */
    char action;                    /* +4F ACTION_... */
    char queued;                    /* +50 action to set at rest, -1 none */
    unsigned char fire_delay;       /* +51 movement rounds (3 ticks) to
                                     * the next shot; of a shot the time
                                     * of flight left */
    int remaining;                  /* +52 distance to the destination */
    Reference target_attack;        /* +54 what to shoot at */
    Reference target_move;          /* +56 where to go */
    char load;                      /* +58 spice, 0..100; attacks left
                                     * (worm) */
    char deviation;                 /* +59 counter of foreign control, 1
                                     * less every 60 ticks; 0 none */
    Position trail[2];              /* +5A where the last step ended, and
                                     * the one before it */
    Facing facing[2];               /* +62 body, +65 turret */
    unsigned char fraction;         /* +68 steps in 256 movement rounds */
    unsigned char phase;            /* +69 sum of the fractions; a step is
                                     * made when it overflows */
    unsigned char speed;            /* +6A length of a step, 1/16 tile */
    unsigned char pace;             /* +6B the requested speed */
    char wobble;                    /* +6C index of a shake offset */
    char frame;                     /* +6D step of the animation; below 0
                                     * a wreck image */
    unsigned char blink;            /* +6E blinking rounds left (3 ticks) */
    char team;                      /* +6F team index + 1, 0 none */
    int frame_delay;                /* +70 animation rounds (5 ticks) to
                                     * the next frame */
    char route[ROUTE_STEPS];        /* +72 directions 0..7, -1 at the end */
} Unit;

/* Unit.flags, besides the OBJECT_ flags of object.h. */
#define UNIT_FLAG_SMOKING       0x0008  /* drawn with smoke: a vehicle
                                         * below half strength, for a
                                         * while after each hit */
#define UNIT_FLAG_SECOND_SHOT   0x0010  /* a TRAIT_FIRES_TWICE unit has
                                         * fired once: the next shot
                                         * follows after a short delay */
#define UNIT_FLAG_FLICKER       0x0020  /* toggled on every step of an
                                         * aircraft; TRAIT_FLICKERS
                                         * types then draw 5 images on */
#define UNIT_FLAG_LARGE         0x0040  /* a still shot draws its next
                                         * image; Unit_Mark covers the
                                         * wide area and gives up the
                                         * tile of the destination */
#define UNIT_FLAG_WOBBLING      0x0080  /* on ground that shakes units */
#define UNIT_FLAG_LOADED        0x0100  /* a carrier with a unit in
                                         * its link, or a harvester that
                                         * has taken spice */
#define UNIT_FLAG_NOT_BUILT     0x0200  /* placed by the scenario or
                                         * sent in from the map edge.
                                         * Moves at three quarters of
                                         * its speed (vm_speed). Teams
                                         * pass it over; a computer unit
                                         * on guard hunts when hit; a
                                         * carryall flies off when it has
                                         * nothing left to do. The
                                         * cargo of unit_deliver does not
                                         * get it */
#define UNIT_FLAG_WEARS         0x0400  /* loses a hit point now and
                                         * then on arrival */
#define UNIT_FLAG_BLINK         0x0800  /* copy of bit 0 of Unit.blink:
                                         * the painter draws the unit
                                         * through a remap table */
#define UNIT_FLAG_REDRAW        0x1000  /* set by Unit_Mark, cleared by
                                         * the map painter when it has
                                         * drawn the unit */

/* UnitType.explosion and the argument of vm_explode. Values 0..19
 * index explosion_streams (explosn.c). For ordinary impacts unit_move
 * adds a damage term and keeps only the low two bits. */
enum {
    EXPLOSION_NONE = -1,
    EXPLOSION_HIT_LIGHT = 0,
    EXPLOSION_HIT_HEAVY = 1,
    EXPLOSION_SMALL = 2,
    EXPLOSION_SMALL_FAST = 3,
    EXPLOSION_LARGE = 4,
    EXPLOSION_LARGE_DELAYED = 5,
    EXPLOSION_VEHICLE_SECOND = 6,
    EXPLOSION_GAS = 7,
    EXPLOSION_SAND = 8,
    EXPLOSION_VEHICLE_SMOKE = 9,
    EXPLOSION_WHEELED = 10,
    EXPLOSION_BARRAGE = 11,
    EXPLOSION_UNUSED_12 = 12,
    EXPLOSION_SWALLOW = 13,
    EXPLOSION_COLLAPSE = 14,
    EXPLOSION_STRUCTURE_SMOKE = 15,
    EXPLOSION_THOPTER = 16,
    EXPLOSION_CARRYALL = 17,
    EXPLOSION_MINIROCKET = 18,
    EXPLOSION_BLOOM = 19,
    EXPLOSION_TYPES
};
#define EXPLOSION_IMPACT_MASK 3

/* A unit type, 90 bytes. */
typedef struct UnitType {
    OBJECT_TYPE_MEMBERS;            /* +00 */
    int first_slot, last_slot;      /* +32 pool slots of the type */
    unsigned traits;                /* +36 TRAIT_... */
    int area_size;                  /* +38 size of the area the unit marks
                                     * on the map, in 1/16 tile (map.c) */
    int category;                   /* +3A CATEGORY_... */
    int movement;                   /* +3C MOVEMENT_... */
    int frame_time;                 /* +3E ticks between two images of a
                                     * unit on foot, in steps of 5 */
    int speed;                      /* +40 full speed, see unit_speed */
    unsigned char turn_rate;        /* +42 a quarter of Facing.speed */
    unsigned char unused_43;        /* +43 0 in all rows, no reader */
    int image;                      /* +44 sprite number of the first */
    int turret_image;               /* +46 the same, -1 none */
    int computer_action;            /* +48 first action, computer house */
    int display;                    /* +4A DISPLAY_... */
    int wreck_image;                /* +4C first of three pictures of the
                                     * blowing up, for a frame below 0 */
    int fire_delay;                 /* +4E between two shots, in 6 ticks */
    int range;                      /* +50 in tiles; in the row of a shot
                                     * its time of flight, in 3 ticks */
    int damage;                     /* +52 of its shot; the row of a shot
                                     * is not read for this, only that of
                                     * the sonic blast (unit_move) */
    int explosion;                  /* +54 of a shot where it ends, or of
                                     * the sandworm's attack; -1 none */
    int projectile;                 /* +56 unit type of the shot, -1 none */
    int fire_sound;                 /* +58 EFFECT_ number, -1 none */
} UnitType;

/* UnitType.traits. TRAIT_nnnn: no reader in the program; the comment
 * says which types have it. */
#define TRAIT_UNUSED_0001   0x0001  /* the devastator only */
#define TRAIT_EXPLODES          0x0002  /* a shot that ends in an
                                         * explosion */
#define TRAIT_BLOWS_UP          0x0004  /* vehicles, the 'thopter and the
                                         * bullet: the script of a dying
                                         * vehicle asks (vm_query 13)
                                         * whether to end in explosions */
#define TRAIT_SONIC_PROOF       0x0008
#define TRAIT_WOBBLES           0x0010  /* shakes on rough ground */
#define TRAIT_CRUSHES           0x0020  /* runs over units on foot */
#define TRAIT_ON_GROUND         0x0040
#define TRAIT_STAYS_ON_MAP      0x0080  /* turns round at the edge of the
                                         * map; others are removed */
#define TRAIT_UNUSED_0100   0x0100  /* the MOVEMENT_WHEELED types */
#define TRAIT_UNUSED_0200   0x0200  /* the foot types and the
                                         * 'thopter: normal units with a
                                         * frame_time */
#define TRAIT_FIRES_TWICE       0x0400  /* in pairs, above half strength */
#define TRAIT_SAND_IMPACT       0x0800  /* EXPLOSION_SAND on bare sand */
#define TRAIT_NO_DEVIATION      0x1000
#define TRAIT_FLICKERS          0x2000  /* two sets of images by turns */
#define TRAIT_SCATTERS          0x4000  /* a rocket that may miss */
#define TRAIT_NORMAL_UNIT       0x8000  /* every type but the shots, the
                                         * sandworm and the frigate: can
                                         * be hurt, is noticed when seen */

/* A unit action, 12 bytes. */
typedef struct ActionType {
    int text;                       /* +00 text number of its name (STR_) */
    char far *name;                 /* +02 */
    int start;                      /* +06 0 after the current step, 1 at
                                     * once, 2 interrupts the script */
    int mode;                       /* +08 input mode of the order button;
                                     * UI_MODE_TARGET asks for a target */
    int voice;                      /* +0A sample of the answer (VOC_),
                                     * -1 none */
} ActionType;

#endif
