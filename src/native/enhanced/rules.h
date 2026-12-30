// The values of Enhanced: what the kinds of ground, the units and the houses
// are like. They start as those of Classic 1.0.7+; tests/native/enhanced
// compares them with it. A value that is changed on purpose goes on the list in
// ENHANCED.md and into that test.
#pragma once
#include <stdbool.h>
#include <stdint.h>

enum { TICKS = 60 };   // in a second, at normal speed
enum { TILE = 256 };   // the side of a tile, in the units of a place
enum { CIRCLE = 256 }; // a full turn; 0 is north, 64 is east

typedef enum {
    GROUND_SAND,
    GROUND_PARTIAL_ROCK,
    GROUND_DUNE,
    GROUND_PARTIAL_DUNE,
    GROUND_ROCK,
    GROUND_MOSTLY_ROCK,
    GROUND_MOUNTAIN,
    GROUND_PARTIAL_MOUNTAIN,
    GROUND_SPICE,
    GROUND_THICK_SPICE,
    GROUND_SLAB, // from here on not of the landscape but put on it
    GROUND_WALL,
    GROUND_BUILDING,
    GROUND_BLOOM, // a mound with spice below it
    GROUND_KINDS
} Ground;

typedef enum { MOVE_FOOT, MOVE_TRACKED, MOVE_HARVESTER, MOVE_WHEELED, MOVE_AIR, MOVEMENTS } Movement;

typedef struct {
    const char *name;
    uint8_t speed[MOVEMENTS]; // of 256; 0: closed
    bool rough;               // units shake on it
    bool buildable, spice;    // takes a building; can have spice
} GroundRule;
extern const GroundRule ground_rules[GROUND_KINDS];

typedef enum { HOUSE_HARKONNEN, HOUSE_ATREIDES, HOUSE_ORDOS, HOUSES } House;

typedef enum {
    UNIT_INFANTRY,
    UNIT_TROOPERS,
    UNIT_SOLDIER,
    UNIT_TROOPER,
    UNIT_LAUNCHER,
    UNIT_DEVIATOR,
    UNIT_TANK,
    UNIT_SIEGE_TANK,
    UNIT_DEVASTATOR,
    UNIT_SONIC_TANK,
    UNIT_TRIKE,
    UNIT_RAIDER_TRIKE,
    UNIT_QUAD,
    UNIT_HARVESTER,
    UNIT_MCV,
    UNIT_SABOTEUR, // of a palace
    UNIT_CARRYALL, // from here on they fly (air.c)
    UNIT_THOPTER,
    UNIT_TYPES
} UnitType;

// What is seen of a hit or an end. A shot adds 0 to 3 to its first kind by its
// strength.
typedef enum {
    BLAST_HIT,
    BLAST_HIT_HEAVY,
    BLAST_SMALL,
    BLAST_SMALL_FAST,
    BLAST_GAS,
    BLAST_SAND,
    BLAST_LARGE,
    BLAST_VEHICLE,
    BLAST_VEHICLE_SMOKE,
    BLAST_WHEELED,
    BLAST_BARRAGE,
    BLAST_COLLAPSE,
    BLAST_BUILDING_SMOKE,
    BLAST_AIRCRAFT,
    BLAST_SWALLOW, // a sandworm comes up
    // These do nothing, they are only to be seen.
    BLAST_WRECK,
    BLAST_FALLEN, // the wreck of an aircraft
    BLAST_BODY,
    BLAST_CRUSHED,
    BLAST_RUBBLE,
    BLAST_KINDS
} BlastKind;

// A sandworm (worm.c): its hit points, half of which it takes before it goes; its speed,
// and that of its ground, both of 256; and how many units it swallows.
enum { WORM_POINTS = 1000, WORM_SPEED = 35, WORM_GROUND = 192, WORM_PREY = 3 };

typedef enum {
    SHOT_NONE,
    SHOT_BULLET,
    SHOT_ROCKET,
    SHOT_TURRET_ROCKET,
    SHOT_GAS_ROCKET,
    SHOT_MINIROCKET,
    SHOT_SONIC,
    SHOT_DEATH_HAND, // of a palace
    SHOT_TYPES
} ShotType;

// Shots move in rounds of 3 ticks.
typedef struct {
    int step;      // of a round, in 1/256 tile
    int turn_rate; // of 64, every 4 ticks
    int flight;    // rounds in which it steers; or, for sound, flies
    bool scatters;
    BlastKind blast;
} ShotRule;
extern const ShotRule shot_rules[SHOT_TYPES];

typedef struct {
    ShotType shot;
    int range;  // in tiles
    int damage;
    int reload; // in ticks
} Weapon;

typedef struct {
    const char *name;
    int hitpoints, sight, cost, build_time;
    Movement movement;
    int speed;     // of 256, on ground of full speed
    int turn_rate; // of 64, in each round of turning
    int level;       // of the factory that makes it
    uint32_t needs;  // buildings, a bit for each
    uint32_t houses; // that can make it, a bit for each
    int priority;    // as a target
    int survivor;    // of 256: that a soldier comes out of its wreck
    Weapon weapon;
    bool turret; // that turns by itself
    bool twice;  // two shots, as long as it has more than half of its hit points
} UnitRule;
extern const UnitRule unit_rules[UNIT_TYPES];
bool unit_flies(UnitType type);

typedef enum {
    BUILDING_SLAB, // this one, the next and the wall become part of the ground
    BUILDING_SLAB4,
    BUILDING_PALACE,
    BUILDING_LIGHT_FACTORY,
    BUILDING_HEAVY_FACTORY,
    BUILDING_HI_TECH,
    BUILDING_IX,
    BUILDING_WOR,
    BUILDING_CONSTRUCTION_YARD,
    BUILDING_WINDTRAP,
    BUILDING_BARRACKS,
    BUILDING_STARPORT,
    BUILDING_REFINERY,
    BUILDING_REPAIR,
    BUILDING_WALL,
    BUILDING_TURRET,
    BUILDING_ROCKET_TURRET,
    BUILDING_SILO,
    BUILDING_OUTPOST,
    BUILDING_TYPES
} BuildingType;

enum { PRODUCTS = 10, NO_PRODUCT = -1 };

typedef struct {
    const char *name;
    int hitpoints, sight, cost, build_time;
    int level;   // of the construction yard that makes it
    int levels;  // that it can be upgraded by
    int storage; // of credits
    int power;   // that it uses; below 0: that it makes
    int width, height;
    uint32_t needs, houses;
    int products[PRODUCTS]; // units; ended by NO_PRODUCT
    int priority, survivor; // like those of the units; the last for each tile
    Weapon weapon;
} BuildingRule;
extern const BuildingRule building_rules[BUILDING_TYPES];

// What differs from house to house.
int unit_level(UnitType type, House house);
uint32_t building_needs(BuildingType type, House house);
int building_levels(BuildingType type, House house);
int building_first_level(BuildingType type, House house);
bool building_can_be_captured(BuildingType type);

// What a palace does, and the seconds until it can do that again.
typedef enum { PALACE_MISSILE, PALACE_FREMEN, PALACE_SABOTEUR } PalaceWeapon;
PalaceWeapon palace_weapon(House house);
int palace_time(House house);
