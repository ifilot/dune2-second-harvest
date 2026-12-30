/* The table of unit types: what each of the 27 kinds of unit is, from
 * its names and price to its speed and weapon; and the routine that finds
 * a type by its name.
 *
 * Resident segment 0CA3 (directory row 12), 0007..0053, and the far
 * segment 2BB5, [2BB5:0000] to [2BB5:097D]: 27 records of 90 bytes
 * (UnitType, unit.h). The names and picture names are string literals,
 * [DS:2F60] to [DS:3106]. That the routine and the table come from one
 * source file is a conclusion: they moved together from v1.0 to v1.07,
 * and as one file they give the bytes of both. The names are assigned.
 *
 * Main data: unit_types, indexed by UNIT_CARRYALL ... UNIT_FRIGATE and
 * read by most of the game. PROFILE.INI changes some members at start-up
 * and the factories and the starport write available.
 *
 * The columns, in the order of the lines of a record:
 *   short name (label_text), name in the files, long name (name_text),
 *     picture
 *   TYPE_... flags
 *   spawn chance, hit points, sight, icon
 *   cost, build time, campaign (not read for units)
 *   structures required, a mask of NEEDS(...)
 *   sort rank in the build list, upgrade level required
 *   the four ACTION_... orders offered
 *   available, hint text, build priority, target priority
 *   houses that may have the type
 *   first and last pool slot
 *   TRAIT_... bits
 *   area size on the map, CATEGORY_..., MOVEMENT_...
 *   frame time, speed, turn rate, unused_43 (no reader)
 *   image, turret image
 *   action of a computer house, DISPLAY_..., first wreck image
 *   fire delay in steps of 6 ticks, range in tiles, damage
 *   explosion, unit type of the shot, fire sound
 *
 * In the rows of the rockets and the sonic blast the range is the time of
 * flight in steps of 3 ticks, counted down by unit_update_all. The damage
 * of a shot comes from the unit or structure that fires it; of the damage
 * in the rows of the shots only that of the sonic blast is read (see
 * unit_move). The explosion is that of a shot where it ends, or of the
 * sandworm's attack, not that of a unit that dies.
 *
 * v1.07: the picture numbers are other ones for the same pictures: an
 * icon is 5 higher, an image 1 higher. New are the flags
 * TYPE_MAY_BE_TARGET, in every row but those of the shots, and
 * TYPE_TARGETS_AIRCRAFT, in the rows of the troopers and the launcher;
 * unit_priority (unit.c) reads them. Every other change has a comment at
 * its place.
 * The pool slots of saboteur and sandworm changed because the map painter
 * (mapview.c) now draws the units from slot 20 up as ground units; v1.0
 * began at 22 and never drew a saboteur.
 *
 * Build: bcc -ml -y -i64 -d.
 * EXACT: without -d the picture names that stand twice would be stored
 * twice. */

#include <string.h>
#include "dune2.h"
#include "g_units.h"

/* ObjectType.houses, one bit per house. */
#define MAY_HARKONNEN (1 << HOUSE_HARKONNEN)
#define MAY_ATREIDES (1 << HOUSE_ATREIDES)
#define MAY_ORDOS (1 << HOUSE_ORDOS)
#define MAY_FREMEN (1 << HOUSE_FREMEN)
#define MAY_SARDAUKAR (1 << HOUSE_SARDAUKAR)
#define MAY_MERCENARY (1 << HOUSE_MERCENARY)
#define ALL_HOUSES 0x3f

#define NO_TURRET_IMAGE (-1)
#define NO_ACTION (-1)
#define NO_PROJECTILE (-1)
#define NO_FIRE_SOUND (-1)

/* clang-format off */
UnitType far unit_types[UNIT_TYPES] = {     /* [2BB5:0000] */
    /* UNIT_CARRYALL */
    {STR_CARRYALL, "Carryall", STR_ALL_PURPOSE_CARRYALL, "carryall.wsa",
     TYPE_SHADOW | TYPE_FULL_SCRIPT_RATE | TYPE_MAY_BE_TARGET,
     0, 100, 0, 89,                      /* spawn, hit points, sight, icon */
     800, 64, 0,                         /* cost, build time, campaign */
     0,                                  /* required structures */
     16, 0,                              /* sort rank, upgrade level */
     {ACTION_STOP, ACTION_STOP, ACTION_STOP, ACTION_STOP},
     0, 0, 20, 16,                       /* available, hint, priorities */
     ALL_HOUSES,
     0, 10,                              /* first and last pool slot */
     TRAIT_STAYS_ON_MAP | TRAIT_NO_DEVIATION | TRAIT_NORMAL_UNIT,
     32, CATEGORY_TRANSPORT, MOVEMENT_AIR,  /* area size, category, movement */
     0, 200, 3, 0,                       /* frame time, speed, turn rate */
     283, NO_TURRET_IMAGE,               /* image, turret image */
     ACTION_STOP, DISPLAY_DIRECTIONS, 0,  /* computer, display, wreck */
     0, 0, 0,                            /* fire delay, range, damage */
     EXPLOSION_NONE, NO_PROJECTILE, EFFECT_FIRE_ROCKET},
    /* UNIT_THOPTER */
    {STR_THOPTER, "'Thopter", STR_ORNITHIPTER, "orni.wsa",
     TYPE_SHADOW | TYPE_FULL_SCRIPT_RATE | TYPE_MAY_BE_TARGET,
     0, 25, 5, 97, /* v1.07: hit points were 10 */
                                         /* spawn, hit points, sight, icon */
     600, 96, 0,                         /* cost, build time, campaign */
     NEEDS(STRUCTURE_IX),                /* required structures */
     28, 1,                              /* sort rank, upgrade level */
     {ACTION_STOP, ACTION_STOP, ACTION_STOP, ACTION_STOP},
     0, 0, 75, 30,                       /* available, hint, priorities */
     MAY_ATREIDES | MAY_ORDOS | MAY_FREMEN | MAY_SARDAUKAR | MAY_MERCENARY,
     0, 10,                              /* first and last pool slot */
     TRAIT_BLOWS_UP | TRAIT_STAYS_ON_MAP | TRAIT_UNUSED_0200 |
     TRAIT_FIRES_TWICE | TRAIT_NORMAL_UNIT,
     /* area size, category, movement */
     24, CATEGORY_AIR_COMBAT, MOVEMENT_AIR,
     7, 150, 2, 0,                       /* frame time, speed, turn rate */
     289, NO_TURRET_IMAGE,               /* image, turret image */
     ACTION_STOP, DISPLAY_WINGS, 0,      /* computer, display, wreck */
     50, 50, 50,                         /* fire delay, range, damage */
     EXPLOSION_HIT_LIGHT, UNIT_MINIROCKET, EFFECT_FIRE_ROCKET},
    /* UNIT_INFANTRY */
    {STR_INFANTRY, "Infantry", STR_LIGHT_INFANTRY_SQUAD, "infantry.wsa",
     TYPE_SELECT_CYCLE | TYPE_MAY_BE_TARGET,
     0, 50, 1, 93,                       /* spawn, hit points, sight, icon */
     100, 32, 0,                         /* cost, build time, campaign */
     0,                                  /* required structures */
     4, 1,                               /* sort rank, upgrade level */
     {ACTION_ATTACK, ACTION_MOVE, ACTION_RETREAT, ACTION_GUARD},
     0, 0, 20, 20,                       /* available, hint, priorities */
     MAY_ATREIDES | MAY_ORDOS | MAY_FREMEN | MAY_SARDAUKAR | MAY_MERCENARY,
     22, 101,                            /* first and last pool slot */
     TRAIT_ON_GROUND | TRAIT_UNUSED_0200 | TRAIT_FIRES_TWICE |
     TRAIT_NORMAL_UNIT,
     16, CATEGORY_FOOT, MOVEMENT_FOOT,   /* area size, category, movement */
     15, 5, 3, 0,                        /* frame time, speed, turn rate */
     329, NO_TURRET_IMAGE,               /* image, turret image */
     ACTION_HUNT, DISPLAY_STEPS_4, 0,    /* computer, display, wreck */
     45, 2, 3,                           /* fire delay, range, damage */
     EXPLOSION_HIT_LIGHT, UNIT_BULLET, EFFECT_FIRE_GUN},
    /* UNIT_TROOPERS */
    {STR_TROOPERS, "Troopers", STR_HEAVY_TROOPER_SQUAD, "hyinfy.wsa",
     TYPE_SELECT_CYCLE | TYPE_TARGETS_AIRCRAFT | TYPE_MAY_BE_TARGET,
     0, 110, 1, 103,                     /* spawn, hit points, sight, icon */
     200, 56, 0,                         /* cost, build time, campaign */
     0,                                  /* required structures */
     8, 1,                               /* sort rank, upgrade level */
     {ACTION_ATTACK, ACTION_MOVE, ACTION_RETREAT, ACTION_GUARD},
     0, 0, 50, 50,                       /* available, hint, priorities */
     MAY_HARKONNEN | MAY_ORDOS | MAY_FREMEN | MAY_SARDAUKAR | MAY_MERCENARY,
     22, 101,                            /* first and last pool slot */
     TRAIT_ON_GROUND | TRAIT_UNUSED_0200 | TRAIT_FIRES_TWICE |
     TRAIT_NORMAL_UNIT,
     16, CATEGORY_FOOT, MOVEMENT_FOOT,   /* area size, category, movement */
     15, 10, 3, 0,                       /* frame time, speed, turn rate */
     341, NO_TURRET_IMAGE,               /* image, turret image */
     ACTION_HUNT, DISPLAY_STEPS_4, 0,    /* computer, display, wreck */
     50, 5, 5,                           /* fire delay, range, damage */
     EXPLOSION_HIT_LIGHT, UNIT_BULLET, EFFECT_FIRE_GUN_MULTI},
    /* UNIT_SOLDIER */
    {STR_SOLDIER, "Soldier", STR_INFANTRY_SOLDIER, "infantry.wsa",
     TYPE_SELECT_CYCLE | TYPE_MAY_BE_TARGET,
     0, 20, 1, 102,                      /* spawn, hit points, sight, icon */
     60, 32, 0,                          /* cost, build time, campaign */
     0,                                  /* required structures */
     2, 0,                               /* sort rank, upgrade level */
     {ACTION_ATTACK, ACTION_MOVE, ACTION_RETREAT, ACTION_GUARD},
     0, 0, 10, 10,                       /* available, hint, priorities */
     MAY_ATREIDES | MAY_ORDOS | MAY_FREMEN | MAY_SARDAUKAR | MAY_MERCENARY,
     22, 101,                            /* first and last pool slot */
     TRAIT_WOBBLES | TRAIT_ON_GROUND | TRAIT_UNUSED_0200 | TRAIT_NORMAL_UNIT,
     16, CATEGORY_FOOT, MOVEMENT_FOOT,   /* area size, category, movement */
     12, 8, 3, 0,                        /* frame time, speed, turn rate */
     311, NO_TURRET_IMAGE,               /* image, turret image */
     ACTION_HUNT, DISPLAY_STEPS_3, 0,    /* computer, display, wreck */
     45, 2, 3,                           /* fire delay, range, damage */
     EXPLOSION_HIT_LIGHT, UNIT_BULLET, EFFECT_FIRE_GUN},
    /* UNIT_TROOPER */
    {STR_TROOPER, "Trooper", STR_HEAVY_TROOPER, "hyinfy.wsa",
     TYPE_SELECT_CYCLE | TYPE_TARGETS_AIRCRAFT | TYPE_MAY_BE_TARGET,
     0, 45, 1, 88,                       /* spawn, hit points, sight, icon */
     100, 56, 0,                         /* cost, build time, campaign */
     0,                                  /* required structures */
     6, 0,                               /* sort rank, upgrade level */
     {ACTION_ATTACK, ACTION_MOVE, ACTION_RETREAT, ACTION_GUARD},
     0, 0, 20, 30,                       /* available, hint, priorities */
     MAY_HARKONNEN | MAY_ORDOS | MAY_FREMEN | MAY_SARDAUKAR | MAY_MERCENARY,
     22, 101,                            /* first and last pool slot */
     TRAIT_WOBBLES | TRAIT_ON_GROUND | TRAIT_UNUSED_0200 | TRAIT_NORMAL_UNIT,
     16, CATEGORY_FOOT, MOVEMENT_FOOT,   /* area size, category, movement */
     12, 15, 3, 0,                       /* frame time, speed, turn rate */
     320, NO_TURRET_IMAGE,               /* image, turret image */
     ACTION_HUNT, DISPLAY_STEPS_3, 0,    /* computer, display, wreck */
     50, 5, 5,                           /* fire delay, range, damage */
     EXPLOSION_HIT_LIGHT, UNIT_BULLET, EFFECT_FIRE_GUN_MULTI},
    /* UNIT_SABOTEUR */
    {STR_SABOTEUR, "Saboteur", STR_SABOTEUR, "saboture.wsa",
     TYPE_SELECT_CYCLE | TYPE_FULL_SCRIPT_RATE | TYPE_MAY_BE_TARGET,
     0, 10, 1, 96,                       /* spawn, hit points, sight, icon */
     120, 48, 0,                         /* cost, build time, campaign */
     0,                                  /* required structures */
     0, 0,                               /* sort rank, upgrade level */
     {ACTION_SABOTAGE, ACTION_MOVE, ACTION_RETREAT, ACTION_GUARD},
     0, 0, 0, 700,                       /* available, hint, priorities */
     MAY_ORDOS,
     20, 21, /* v1.07: were 16, 18: 2, not 3 */
                                         /* first and last pool slot */
     TRAIT_ON_GROUND | TRAIT_UNUSED_0200 | TRAIT_NORMAL_UNIT,
     8, CATEGORY_FOOT, MOVEMENT_FOOT,    /* area size, category, movement */
     7, 40, 3, 0,                        /* frame time, speed, turn rate */
     301, NO_TURRET_IMAGE,               /* image, turret image */
     ACTION_SABOTAGE, DISPLAY_STEPS_3, 0,  /* computer, display, wreck */
     45, 2, 2,                           /* fire delay, range, damage */
     EXPLOSION_HIT_LIGHT, UNIT_BULLET, EFFECT_FIRE_GUN},
    /* UNIT_LAUNCHER */
    {STR_LAUNCHER, "Launcher", STR_ROCKET_LAUNCHER, "rtank.wsa",
     TYPE_MAY_CALL_CARRIER | TYPE_SELECT_CYCLE | TYPE_TARGETS_AIRCRAFT |
     TYPE_MAY_BE_TARGET,
     64, 100, 5, 85,                     /* spawn, hit points, sight, icon */
     450, 72, 0,                         /* cost, build time, campaign */
     0,                                  /* required structures */
     26, 2,                              /* sort rank, upgrade level */
     {ACTION_ATTACK, ACTION_MOVE, ACTION_RETREAT, ACTION_GUARD},
     0, 0, 100, 150,                     /* available, hint, priorities */
     MAY_HARKONNEN | MAY_ATREIDES | MAY_FREMEN | MAY_SARDAUKAR |
     MAY_MERCENARY,
     22, 101,                            /* first and last pool slot */
     TRAIT_BLOWS_UP | TRAIT_CRUSHES | TRAIT_ON_GROUND | TRAIT_FIRES_TWICE |
     TRAIT_NORMAL_UNIT,
     /* area size, category, movement */
     16, CATEGORY_LAUNCHER_CLASS, MOVEMENT_TRACKED,
     0, 30, 1, 0,                        /* frame time, speed, turn rate */
     111, 146,                           /* image, turret image */
     ACTION_HUNT, DISPLAY_DIRECTIONS, 162,  /* computer, display, wreck */
     120, 9, 75,                         /* fire delay, range, damage */
     EXPLOSION_SMALL_FAST, UNIT_ROCKET, NO_FIRE_SOUND},
    /* UNIT_DEVIATOR */
    {STR_DEVIATOR, "Deviator", STR_DEVIATOR_LAUNCHER, "ordrtank.wsa",
     TYPE_MAY_CALL_CARRIER | TYPE_SELECT_CYCLE | TYPE_MAY_BE_TARGET,
     64, 120, 5, 98,                     /* spawn, hit points, sight, icon */
     750, 80, 0,                         /* cost, build time, campaign */
     NEEDS(STRUCTURE_IX),                /* required structures */
     30, 0,                              /* sort rank, upgrade level */
     {ACTION_ATTACK, ACTION_MOVE, ACTION_RETREAT, ACTION_GUARD},
     0, 0, 50, 175,                      /* available, hint, priorities */
     MAY_ORDOS,
     22, 101,                            /* first and last pool slot */
     TRAIT_BLOWS_UP | TRAIT_CRUSHES | TRAIT_ON_GROUND | TRAIT_NORMAL_UNIT,
     /* area size, category, movement */
     16, CATEGORY_LAUNCHER_CLASS, MOVEMENT_TRACKED,
     0, 30, 1, 0,                        /* frame time, speed, turn rate */
     111, 146,                           /* image, turret image */
     ACTION_HUNT, DISPLAY_DIRECTIONS, 162,  /* computer, display, wreck */
     /* DEFECT: vm_fire doubles the fire delay, and 360 does not fit the
      * byte Unit.fire_delay. At normal game speed 104 is left of it, and
      * the deviator shoots much sooner than the row says. */
     180, 7, 0,                          /* fire delay, range, damage */
     EXPLOSION_SMALL_FAST, UNIT_GROCKET, NO_FIRE_SOUND},
    /* UNIT_TANK */
    {STR_TANK, "Tank", STR_COMBAT_TANK, "ltank.wsa",
     TYPE_TURRET | TYPE_MAY_CALL_CARRIER | TYPE_SELECT_CYCLE |
     TYPE_MAY_BE_TARGET,
     64, 200, 3, 90,                     /* spawn, hit points, sight, icon */
     300, 64, 0,                         /* cost, build time, campaign */
     0,                                  /* required structures */
     22, 0,                              /* sort rank, upgrade level */
     {ACTION_ATTACK, ACTION_MOVE, ACTION_RETREAT, ACTION_GUARD},
     0, 0, 80, 100,                      /* available, hint, priorities */
     ALL_HOUSES,
     22, 101,                            /* first and last pool slot */
     TRAIT_BLOWS_UP | TRAIT_CRUSHES | TRAIT_ON_GROUND | TRAIT_NORMAL_UNIT,
     16, CATEGORY_TANK, MOVEMENT_TRACKED,  /* area size, category, movement */
     0, 25, 1, 0,                        /* frame time, speed, turn rate */
     111, 116,                           /* image, turret image */
     ACTION_HUNT, DISPLAY_DIRECTIONS, 162,  /* computer, display, wreck */
     80, 4, 25,                          /* fire delay, range, damage */
     EXPLOSION_HIT_HEAVY, UNIT_BULLET, EFFECT_FIRE_CANNON},
    /* UNIT_SIEGE_TANK */
    {STR_SIEGE_TANK, "Siege Tank", STR_HEAVY_SIEGE_TANK, "htank.wsa",
     TYPE_TURRET | TYPE_MAY_CALL_CARRIER | TYPE_SELECT_CYCLE |
     TYPE_MAY_BE_TARGET,
     64, 300, 4, 84,                     /* spawn, hit points, sight, icon */
     600, 96, 0,                         /* cost, build time, campaign */
     0,                                  /* required structures */
     24, 3,                              /* sort rank, upgrade level */
     {ACTION_ATTACK, ACTION_MOVE, ACTION_RETREAT, ACTION_GUARD},
     0, 0, 130, 150,                     /* available, hint, priorities */
     ALL_HOUSES,
     22, 101,                            /* first and last pool slot */
     TRAIT_BLOWS_UP | TRAIT_CRUSHES | TRAIT_ON_GROUND | TRAIT_FIRES_TWICE |
     TRAIT_NORMAL_UNIT,
     24, CATEGORY_TANK, MOVEMENT_TRACKED,  /* area size, category, movement */
     0, 20, 1, 0,                        /* frame time, speed, turn rate */
     121, 126,                           /* image, turret image */
     ACTION_HUNT, DISPLAY_DIRECTIONS, 162,  /* computer, display, wreck */
     90, 5, 30,                          /* fire delay, range, damage */
     EXPLOSION_HIT_HEAVY, UNIT_BULLET, EFFECT_FIRE_CANNON},
    /* UNIT_DEVASTATOR */
    {STR_DEVASTATOR, "Devastator", STR_DEVASTATOR_TANK, "harktank.wsa",
     TYPE_MAY_CALL_CARRIER | TYPE_SELECT_CYCLE | TYPE_MAY_BE_TARGET,
     64, 400, 4, 87,                     /* spawn, hit points, sight, icon */
     800, 104, 0,                        /* cost, build time, campaign */
     NEEDS(STRUCTURE_IX),                /* required structures */
     32, 0,                              /* sort rank, upgrade level */
     {ACTION_ATTACK, ACTION_MOVE, ACTION_DESTRUCT, ACTION_GUARD},
     0, 0, 175, 180,                     /* available, hint, priorities */
     MAY_HARKONNEN | MAY_FREMEN | MAY_SARDAUKAR | MAY_MERCENARY,
     22, 101,                            /* first and last pool slot */
     TRAIT_UNUSED_0001 | TRAIT_BLOWS_UP | TRAIT_CRUSHES | TRAIT_ON_GROUND |
     TRAIT_FIRES_TWICE | TRAIT_NORMAL_UNIT,
     24, CATEGORY_TANK, MOVEMENT_TRACKED,  /* area size, category, movement */
     0, 10, 1, 0,                        /* frame time, speed, turn rate */
     131, 136,                           /* image, turret image */
     ACTION_HUNT, DISPLAY_DIRECTIONS, 165,  /* computer, display, wreck */
     100, 5, 40,                         /* fire delay, range, damage */
     EXPLOSION_HIT_HEAVY, UNIT_BULLET, EFFECT_FIRE_CANNON},
    /* UNIT_SONIC_TANK */
    {STR_SONIC_TANK, "Sonic Tank", STR_SONIC_WAVE_TANK, "stank.wsa",
     TYPE_MAY_CALL_CARRIER | TYPE_SELECT_CYCLE | TYPE_MAY_BE_TARGET,
     64, 110, 4, 91,                     /* spawn, hit points, sight, icon */
     600, 104, 0,                        /* cost, build time, campaign */
     NEEDS(STRUCTURE_IX),                /* required structures */
     34, 0,                              /* sort rank, upgrade level */
     {ACTION_ATTACK, ACTION_MOVE, ACTION_RETREAT, ACTION_GUARD},
     0, 0, 80, 110,                      /* available, hint, priorities */
     MAY_ATREIDES | MAY_FREMEN | MAY_SARDAUKAR | MAY_MERCENARY,
     22, 101,                            /* first and last pool slot */
     TRAIT_BLOWS_UP | TRAIT_SONIC_PROOF | TRAIT_CRUSHES | TRAIT_ON_GROUND |
     TRAIT_NORMAL_UNIT,
     /* area size, category, movement */
     16, CATEGORY_LAUNCHER_CLASS, MOVEMENT_TRACKED,
     0, 30, 1, 0,                        /* frame time, speed, turn rate */
     111, 141,                           /* image, turret image */
     ACTION_HUNT, DISPLAY_DIRECTIONS, 162,  /* computer, display, wreck */
     80, 8, 60, /* v1.07: range was 9, damage 65 */
                                         /* fire delay, range, damage */
     EXPLOSION_NONE, UNIT_SONIC_BLAST,
     EFFECT_FIRE_SONIC},
    /* UNIT_TRIKE */
    {STR_TRIKE, "Trike", STR_LIGHT_ATTACK_TRIKE, "trike.wsa",
     TYPE_MAY_CALL_CARRIER | TYPE_SELECT_CYCLE | TYPE_MAY_BE_TARGET,
     64, 100, 2, 92,                     /* spawn, hit points, sight, icon */
     150, 40, 0,                         /* cost, build time, campaign */
     0,                                  /* required structures */
     10, 0,                              /* sort rank, upgrade level */
     {ACTION_ATTACK, ACTION_MOVE, ACTION_RETREAT, ACTION_GUARD},
     0, 0, 50, 50,                       /* available, hint, priorities */
     MAY_ATREIDES | MAY_FREMEN | MAY_SARDAUKAR | MAY_MERCENARY,
     22, 101,                            /* first and last pool slot */
     TRAIT_BLOWS_UP | TRAIT_WOBBLES | TRAIT_CRUSHES | TRAIT_ON_GROUND |
     TRAIT_UNUSED_0100 | TRAIT_FIRES_TWICE | TRAIT_NORMAL_UNIT,
     /* area size, category, movement */
     16, CATEGORY_LIGHT_VEHICLE, MOVEMENT_WHEELED,
     0, 45, 2, 0,                        /* frame time, speed, turn rate */
     243, NO_TURRET_IMAGE,               /* image, turret image */
     ACTION_HUNT, DISPLAY_DIRECTIONS, 0,  /* computer, display, wreck */
     50, 3, 5,                           /* fire delay, range, damage */
     EXPLOSION_HIT_LIGHT, UNIT_BULLET, EFFECT_FIRE_GUN_MULTI},
    /* UNIT_RAIDER_TRIKE */
    {STR_RAIDER_TRIKE, "Raider Trike", STR_FAST_RAIDER_TRIKE, "otrike.wsa",
     TYPE_MAY_CALL_CARRIER | TYPE_SELECT_CYCLE | TYPE_MAY_BE_TARGET,
     64, 80, 2, 99,                      /* spawn, hit points, sight, icon */
     150, 40, 0,                         /* cost, build time, campaign */
     0,                                  /* required structures */
     12, 0,                              /* sort rank, upgrade level */
     {ACTION_ATTACK, ACTION_MOVE, ACTION_RETREAT, ACTION_GUARD},
     0, 0, 55, 60,                       /* available, hint, priorities */
     MAY_ORDOS | MAY_FREMEN | MAY_SARDAUKAR | MAY_MERCENARY,
     22, 101,                            /* first and last pool slot */
     TRAIT_BLOWS_UP | TRAIT_WOBBLES | TRAIT_CRUSHES | TRAIT_ON_GROUND |
     TRAIT_UNUSED_0100 | TRAIT_FIRES_TWICE | TRAIT_NORMAL_UNIT,
     /* area size, category, movement */
     16, CATEGORY_LIGHT_VEHICLE, MOVEMENT_WHEELED,
     0, 60, 2, 0,                        /* frame time, speed, turn rate */
     243, NO_TURRET_IMAGE,               /* image, turret image */
     ACTION_HUNT, DISPLAY_DIRECTIONS, 0,  /* computer, display, wreck */
     50, 3, 5,                           /* fire delay, range, damage */
     EXPLOSION_HIT_LIGHT, UNIT_BULLET, EFFECT_FIRE_GUN_MULTI},
    /* UNIT_QUAD */
    {STR_QUAD, "Quad", STR_HEAVY_ATTACK_QUAD, "quad.wsa",
     TYPE_MAY_CALL_CARRIER | TYPE_SELECT_CYCLE | TYPE_MAY_BE_TARGET,
     64, 130, 2, 86,                     /* spawn, hit points, sight, icon */
     200, 48, 0,                         /* cost, build time, campaign */
     0,                                  /* required structures */
     14, 1,                              /* sort rank, upgrade level */
     {ACTION_ATTACK, ACTION_MOVE, ACTION_RETREAT, ACTION_GUARD},
     0, 0, 60, 60,                       /* available, hint, priorities */
     ALL_HOUSES,
     22, 101,                            /* first and last pool slot */
     TRAIT_BLOWS_UP | TRAIT_WOBBLES | TRAIT_CRUSHES | TRAIT_ON_GROUND |
     TRAIT_UNUSED_0100 | TRAIT_FIRES_TWICE | TRAIT_NORMAL_UNIT,
     /* area size, category, movement */
     16, CATEGORY_LIGHT_VEHICLE, MOVEMENT_WHEELED,
     0, 40, 2, 0,                        /* frame time, speed, turn rate */
     238, NO_TURRET_IMAGE,               /* image, turret image */
     ACTION_HUNT, DISPLAY_DIRECTIONS, 0,  /* computer, display, wreck */
     50, 3, 7,                           /* fire delay, range, damage */
     EXPLOSION_HIT_LIGHT, UNIT_BULLET, EFFECT_FIRE_GUN_MULTI},
    /* UNIT_HARVESTER */
    {STR_HARVESTER, "Harvester", STR_SPICE_HARVESTER, "harvest.wsa",
     TYPE_MAY_CALL_CARRIER | TYPE_SELECT_CYCLE | TYPE_FULL_SCRIPT_RATE |
     TYPE_MAY_BE_TARGET,
     128, 150, 2, 100,                   /* spawn, hit points, sight, icon */
     300, 64, 0,                         /* cost, build time, campaign */
     0,                                  /* required structures */
     18, 0,                              /* sort rank, upgrade level */
     {ACTION_HARVEST, ACTION_MOVE, ACTION_RETURN, ACTION_STOP},
     0, 0, 10, 150,                      /* available, hint, priorities */
     ALL_HOUSES,
     22, 101,                            /* first and last pool slot */
     TRAIT_BLOWS_UP | TRAIT_CRUSHES | TRAIT_ON_GROUND | TRAIT_NORMAL_UNIT,
     /* area size, category, movement */
     24, CATEGORY_OTHER, MOVEMENT_HARVESTER,
     0, 20, 1, 0,                        /* frame time, speed, turn rate */
     248, NO_TURRET_IMAGE,               /* image, turret image */
     ACTION_HARVEST, DISPLAY_DIRECTIONS, 165,  /* computer, display, wreck */
     /* v1.07: the last was 0, the pointer of the mouse */
     0, 0, 0,                            /* fire delay, range, damage */
     EXPLOSION_NONE, NO_PROJECTILE, 0},
    /* UNIT_MCV */
    {STR_MCV, "MCV", STR_MOBILE_CONST_VEHICLE, "mcv.wsa",
     TYPE_MAY_CALL_CARRIER | TYPE_SELECT_CYCLE | TYPE_MAY_BE_TARGET,
     64, 150, 2, 101,                    /* spawn, hit points, sight, icon */
     900, 80, 0,                         /* cost, build time, campaign */
     0,                                  /* required structures */
     20, 1,                              /* sort rank, upgrade level */
     {ACTION_DEPLOY, ACTION_MOVE, ACTION_RETREAT, ACTION_STOP},
     0, 0, 10, 150,                      /* available, hint, priorities */
     ALL_HOUSES,
     22, 101,                            /* first and last pool slot */
     TRAIT_BLOWS_UP | TRAIT_CRUSHES | TRAIT_ON_GROUND | TRAIT_NORMAL_UNIT,
     24, CATEGORY_OTHER, MOVEMENT_TRACKED,  /* area size, category, movement */
     0, 20, 1, 0,                        /* frame time, speed, turn rate */
     253, NO_TURRET_IMAGE,               /* image, turret image */
     ACTION_HUNT, DISPLAY_DIRECTIONS, 0,  /* computer, display, wreck */
     0, 0, 0,                            /* fire delay, range, damage */
     EXPLOSION_NONE, NO_PROJECTILE, 0},
    /* UNIT_DEATH_HAND */
    {0, "Death Hand", 0, "gold-bb.wsa",
     TYPE_NO_LOSS_MESSAGE | TYPE_FULL_SCRIPT_RATE,
     0, 70, 0, 0,                        /* spawn, hit points, sight, icon */
     0, 0, 0,                            /* cost, build time, campaign */
     0,                                  /* required structures */
     0, 0,                               /* sort rank, upgrade level */
     {ACTION_STOP, ACTION_STOP, ACTION_STOP, ACTION_STOP},
     0, 0, 0, 0,                         /* available, hint, priorities */
     MAY_HARKONNEN,
     12, 15,                             /* first and last pool slot */
     TRAIT_EXPLODES | TRAIT_NO_DEVIATION,
     /* area size, category, movement */
     32, CATEGORY_PROJECTILE, MOVEMENT_AIR,
     0, 250, 2, 0,                       /* frame time, speed, turn rate */
     278, NO_TURRET_IMAGE,               /* image, turret image */
     NO_ACTION, DISPLAY_DIRECTIONS_16, 0,  /* computer, display, wreck */
     0, 15, 100,                         /* fire delay, range, damage */
     EXPLOSION_BARRAGE, NO_PROJECTILE, EFFECT_FIRE_ROCKET},
    /* UNIT_ROCKET */
    {0, "Rocket", 0, 0,
     TYPE_NO_LOSS_MESSAGE | TYPE_FULL_SCRIPT_RATE,
     0, 70, 0, 0,                        /* spawn, hit points, sight, icon */
     0, 0, 0,                            /* cost, build time, campaign */
     0,                                  /* required structures */
     0, 0,                               /* sort rank, upgrade level */
     {ACTION_STOP, ACTION_STOP, ACTION_STOP, ACTION_STOP},
     0, 0, 0, 0,                         /* available, hint, priorities */
     ALL_HOUSES,
     12, 15,                             /* first and last pool slot */
     TRAIT_EXPLODES | TRAIT_SAND_IMPACT | TRAIT_NO_DEVIATION | TRAIT_FLICKERS |
     TRAIT_SCATTERS,
     /* area size, category, movement */
     16, CATEGORY_PROJECTILE, MOVEMENT_AIR,
     7, 200, 2, 0,                       /* frame time, speed, turn rate */
     258, NO_TURRET_IMAGE,               /* image, turret image */
     NO_ACTION, DISPLAY_DIRECTIONS_16, 0,  /* computer, display, wreck */
     0, 8, 75,                           /* fire delay, range, damage */
     EXPLOSION_SMALL_FAST, NO_PROJECTILE, EFFECT_FIRE_ROCKET},
    /* UNIT_AROCKET */
    {0, "ARocket", 0, 0,
     TYPE_NO_LOSS_MESSAGE | TYPE_FULL_SCRIPT_RATE,
     0, 70, 0, 0,                        /* spawn, hit points, sight, icon */
     0, 0, 0,                            /* cost, build time, campaign */
     0,                                  /* required structures */
     0, 0,                               /* sort rank, upgrade level */
     {ACTION_STOP, ACTION_STOP, ACTION_STOP, ACTION_STOP},
     0, 0, 0, 0,                         /* available, hint, priorities */
     ALL_HOUSES,
     12, 15,                             /* first and last pool slot */
     TRAIT_EXPLODES | TRAIT_SAND_IMPACT | TRAIT_NO_DEVIATION | TRAIT_FLICKERS,
     /* area size, category, movement */
     16, CATEGORY_PROJECTILE, MOVEMENT_AIR,
     7, 160, 8, 0, /* v1.07: speed was 200 */
                                         /* frame time, speed, turn rate */
     258, NO_TURRET_IMAGE,               /* image, turret image */
     NO_ACTION, DISPLAY_DIRECTIONS_16, 0,  /* computer, display, wreck */
     0, 60, 75,                          /* fire delay, range, damage */
     EXPLOSION_SMALL_FAST, NO_PROJECTILE, EFFECT_FIRE_ROCKET},
    /* UNIT_GROCKET */
    {0, "GRocket", 0, 0,
     TYPE_NO_LOSS_MESSAGE | TYPE_FULL_SCRIPT_RATE,
     0, 70, 0, 0,                        /* spawn, hit points, sight, icon */
     0, 0, 0,                            /* cost, build time, campaign */
     0,                                  /* required structures */
     0, 0,                               /* sort rank, upgrade level */
     {ACTION_STOP, ACTION_STOP, ACTION_STOP, ACTION_STOP},
     0, 0, 0, 0,                         /* available, hint, priorities */
     ALL_HOUSES,
     12, 15,                             /* first and last pool slot */
     TRAIT_EXPLODES | TRAIT_NO_DEVIATION | TRAIT_FLICKERS | TRAIT_SCATTERS,
     /* area size, category, movement */
     16, CATEGORY_PROJECTILE, MOVEMENT_AIR,
     7, 200, 2, 0,                       /* frame time, speed, turn rate */
     258, NO_TURRET_IMAGE,               /* image, turret image */
     NO_ACTION, DISPLAY_DIRECTIONS_16, 0,  /* computer, display, wreck */
     0, 7, 75,                           /* fire delay, range, damage */
     EXPLOSION_GAS, NO_PROJECTILE, EFFECT_FIRE_ROCKET},
    /* UNIT_MINIROCKET */
    {0, "MiniRocket", 0, 0,
     TYPE_NO_LOSS_MESSAGE | TYPE_FULL_SCRIPT_RATE,
     0, 70, 0, 0,                        /* spawn, hit points, sight, icon */
     0, 0, 0,                            /* cost, build time, campaign */
     0,                                  /* required structures */
     0, 0,                               /* sort rank, upgrade level */
     {ACTION_STOP, ACTION_STOP, ACTION_STOP, ACTION_STOP},
     0, 0, 0, 0,                         /* available, hint, priorities */
     ALL_HOUSES,
     12, 15,                             /* first and last pool slot */
     TRAIT_EXPLODES | TRAIT_NO_DEVIATION | TRAIT_FLICKERS,
     8, CATEGORY_PROJECTILE, MOVEMENT_AIR,  /* area size, category, movement */
     7, 180, 5, 0,                       /* frame time, speed, turn rate */
     268, NO_TURRET_IMAGE,               /* image, turret image */
     NO_ACTION, DISPLAY_DIRECTIONS_16, 0,  /* computer, display, wreck */
     0, 3, 0,                            /* fire delay, range, damage */
     EXPLOSION_MINIROCKET, NO_PROJECTILE, EFFECT_FIRE_MINIROCKET},
    /* UNIT_BULLET */
    {0, "Bullet", 0, 0,
     TYPE_NO_LOSS_MESSAGE | TYPE_FULL_SCRIPT_RATE,
     0, 1, 0, 0,                         /* spawn, hit points, sight, icon */
     0, 0, 0,                            /* cost, build time, campaign */
     0,                                  /* required structures */
     0, 0,                               /* sort rank, upgrade level */
     {ACTION_STOP, ACTION_STOP, ACTION_STOP, ACTION_STOP},
     0, 0, 0, 0,                         /* available, hint, priorities */
     ALL_HOUSES,
     12, 15,                             /* first and last pool slot */
     TRAIT_EXPLODES | TRAIT_BLOWS_UP | TRAIT_NO_DEVIATION,
     8, CATEGORY_PROJECTILE, MOVEMENT_AIR,  /* area size, category, movement */
     0, 250, 0, 0,                       /* frame time, speed, turn rate */
     174, NO_TURRET_IMAGE,               /* image, turret image */
     NO_ACTION, DISPLAY_STILL, 0,        /* computer, display, wreck */
     0, 0, 0,                            /* fire delay, range, damage */
     EXPLOSION_HIT_LIGHT, NO_PROJECTILE, NO_FIRE_SOUND},
    /* UNIT_SONIC_BLAST */
    {0, "Sonic Blast", 0, 0,
     TYPE_BLUR | TYPE_NO_LOSS_MESSAGE | TYPE_FULL_SCRIPT_RATE,
     0, 1, 0, 0,                         /* spawn, hit points, sight, icon */
     0, 0, 0,                            /* cost, build time, campaign */
     0,                                  /* required structures */
     0, 0,                               /* sort rank, upgrade level */
     {ACTION_STOP, ACTION_STOP, ACTION_STOP, ACTION_STOP},
     0, 0, 0, 0,                         /* available, hint, priorities */
     ALL_HOUSES,
     12, 15,                             /* first and last pool slot */
     TRAIT_NO_DEVIATION,
     /* area size, category, movement */
     32, CATEGORY_PROJECTILE, MOVEMENT_AIR,
     7, 200, 0, 0,                       /* frame time, speed, turn rate */
     160, NO_TURRET_IMAGE,               /* image, turret image */
     NO_ACTION, DISPLAY_STILL, 0,        /* computer, display, wreck */
     0, 10, 25,                          /* fire delay, range, damage */
     EXPLOSION_NONE, NO_PROJECTILE, NO_FIRE_SOUND},
    /* UNIT_SANDWORM */
    {STR_SANDWORM, "Sandworm", STR_SANDWORM_2, 0,
     TYPE_BLUR | TYPE_NO_LOSS_MESSAGE | TYPE_SELECT_CYCLE |
     TYPE_FULL_SCRIPT_RATE | TYPE_MAY_BE_TARGET,
     0, 1000, 0, 105,                    /* spawn, hit points, sight, icon */
     0, 0, 0,                            /* cost, build time, campaign */
     0,                                  /* required structures */
     0, 0,                               /* sort rank, upgrade level */
     {ACTION_ATTACK, ACTION_ATTACK, ACTION_ATTACK, ACTION_ATTACK},
     0, 0, 0, 0,                         /* available, hint, priorities */
     MAY_FREMEN,
     16, 17, /* v1.07: were 19, 21: 2, not 3 */
                                         /* first and last pool slot */
     TRAIT_ON_GROUND | TRAIT_NO_DEVIATION,
     24, CATEGORY_OTHER, MOVEMENT_SLITHER,  /* area size, category, movement */
     0, 35, 3, 0,                        /* frame time, speed, turn rate */
     161, NO_TURRET_IMAGE,               /* image, turret image */
     NO_ACTION, DISPLAY_DIRECTIONS, 0,   /* computer, display, wreck */
     20, 0, 300,                         /* fire delay, range, damage */
     EXPLOSION_SWALLOW, UNIT_SANDWORM, EFFECT_WORM_SWALLOW},
    /* UNIT_FRIGATE */
    {0, "Frigate", 0, 0,
     TYPE_SHADOW | TYPE_NO_LOSS_MESSAGE | TYPE_FULL_SCRIPT_RATE |
     TYPE_MAY_BE_TARGET,
     0, 100, 0, 0, /* v1.07: hit points were 500 */
                                         /* spawn, hit points, sight, icon */
     0, 0, 0,                            /* cost, build time, campaign */
     0,                                  /* required structures */
     0, 0,                               /* sort rank, upgrade level */
     {ACTION_STOP, ACTION_STOP, ACTION_STOP, ACTION_STOP},
     0, 0, 0, 0,                         /* available, hint, priorities */
     ALL_HOUSES,
     11, 11,                             /* first and last pool slot */
     TRAIT_NO_DEVIATION,
     32, CATEGORY_TRANSPORT, MOVEMENT_AIR,  /* area size, category, movement */
     0, 130, 2, 0,                       /* frame time, speed, turn rate */
     298, NO_TURRET_IMAGE,               /* image, turret image */
     NO_ACTION, DISPLAY_DIRECTIONS, 0,   /* computer, display, wreck */
     0, 0, 0,                            /* fire delay, range, damage */
     EXPLOSION_NONE, NO_PROJECTILE, NO_FIRE_SOUND}
};
/* clang-format on */

/* [0CA3:0007] The type (UNIT_...) whose row in unit_types has this name;
 * capital and small letters are the same. Returns -1 when no name fits or
 * the pointer is null. */
int far scenario_unit(const char far *name)
{
    int index;

    if (name) {
        for (index = 0; index < UNIT_TYPES; index++)
            if (!stricmp(unit_types[index].name, name)) return index;
    }
    return -1;
}
