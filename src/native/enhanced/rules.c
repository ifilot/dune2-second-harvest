#include "rules.h"

#define H(house) (1u << HOUSE_##house)
#define ALL (H(HARKONNEN) | H(ATREIDES) | H(ORDOS))
#define B(building) (1u << BUILDING_##building)

const GroundRule ground_rules[GROUND_KINDS] = {
    //                     foot trac harv wheel air   rough  build  spice
    {"sand",             {112, 112, 112, 160, 255}, false, false, true},
    {"partial rock",     {160, 112, 112, 64, 255}, true, false, false},
    {"dune",             {112, 160, 160, 160, 255}, false, false, true},
    {"partial dune",     {112, 160, 160, 160, 255}, false, false, true},
    {"rock",             {112, 160, 160, 112, 255}, true, true, false},
    {"mostly rock",      {160, 160, 160, 160, 255}, true, true, false},
    {"mountain",         {64, 0, 0, 0, 255}, true, false, false},
    {"partial mountain", {64, 0, 0, 0, 255}, true, false, false},
    {"spice",            {112, 160, 160, 160, 255}, false, false, true},
    {"thick spice",      {112, 160, 160, 160, 255}, true, false, true},
    {"slab",             {255, 255, 255, 255, 255}, false, true, false},
    {"wall",             {0, 0, 0, 0, 255}, false, false, false},
    {"building",         {0, 0, 0, 0, 255}, false, false, false},
    {"spice bloom",      {112, 112, 112, 160, 255}, false, false, false}};

const ShotRule shot_rules[SHOT_TYPES] = {
    //                    step turn flight scatters blast
    [SHOT_BULLET] =        {240, 0, 0, false, BLAST_HIT},
    [SHOT_ROCKET] =        {192, 2, 8, true, BLAST_SMALL_FAST},
    [SHOT_TURRET_ROCKET] = {160, 8, 60, false, BLAST_SMALL_FAST},
    [SHOT_GAS_ROCKET] =    {192, 2, 7, true, BLAST_GAS},
    [SHOT_MINIROCKET] =    {176, 5, 3, false, BLAST_SMALL},
    [SHOT_SONIC] =         {192, 0, 10, false, BLAST_HIT},
    [SHOT_DEATH_HAND] =    {240, 2, 1000, false, BLAST_BARRAGE}};

const UnitRule unit_rules[UNIT_TYPES] = {
    //              points sight cost time  movement       speed turn level needs houses
    // priority survivor {shot range damage reload} turret twice
    {"Infantry",      50, 1, 100, 32, MOVE_FOOT, 5, 3, 1, 0, ALL & ~H(HARKONNEN),
     40, 0, {SHOT_BULLET, 2, 3, 270}, false, true},
    {"Troopers",     110, 1, 200, 56, MOVE_FOOT, 10, 3, 1, 0, ALL & ~H(ATREIDES),
     100, 0, {SHOT_BULLET, 5, 5, 300}, false, true},
    {"Soldier",       20, 1, 60, 32, MOVE_FOOT, 8, 3, 0, 0, ALL & ~H(HARKONNEN),
     20, 0, {SHOT_BULLET, 2, 3, 270}, false, false},
    {"Trooper",       45, 1, 100, 56, MOVE_FOOT, 15, 3, 0, 0, ALL & ~H(ATREIDES),
     50, 0, {SHOT_BULLET, 5, 5, 300}, false, false},
    {"Launcher",     100, 5, 450, 72, MOVE_TRACKED, 30, 1, 2, 0, ALL & ~H(ORDOS),
     250, 64, {SHOT_ROCKET, 9, 75, 720}, false, true},
    {"Deviator",     120, 5, 750, 80, MOVE_TRACKED, 30, 1, 0, B(IX), H(ORDOS),
     225, 64, {SHOT_GAS_ROCKET, 7, 0, 312}, false, false},
    {"Tank",         200, 3, 300, 64, MOVE_TRACKED, 25, 1, 0, 0, ALL,
     180, 64, {SHOT_BULLET, 4, 25, 480}, true, false},
    {"Siege Tank",   300, 4, 600, 96, MOVE_TRACKED, 20, 1, 3, 0, ALL,
     280, 64, {SHOT_BULLET, 5, 30, 540}, true, true},
    {"Devastator",   400, 4, 800, 104, MOVE_TRACKED, 10, 1, 0, B(IX), H(HARKONNEN),
     355, 64, {SHOT_BULLET, 5, 40, 600}, false, true},
    {"Sonic Tank",   110, 4, 600, 104, MOVE_TRACKED, 30, 1, 0, B(IX), H(ATREIDES),
     190, 64, {SHOT_SONIC, 8, 60, 480}, false, false},
    {"Trike",        100, 2, 150, 40, MOVE_WHEELED, 45, 2, 0, 0, H(ATREIDES),
     100, 64, {SHOT_BULLET, 3, 5, 300}, false, true},
    {"Raider Trike",  80, 2, 150, 40, MOVE_WHEELED, 60, 2, 0, 0, H(ORDOS),
     115, 64, {SHOT_BULLET, 3, 5, 300}, false, true},
    {"Quad",         130, 2, 200, 48, MOVE_WHEELED, 40, 2, 1, 0, ALL,
     120, 64, {SHOT_BULLET, 3, 7, 300}, false, true},
    {"Harvester",    150, 2, 300, 64, MOVE_HARVESTER, 20, 1, 0, 0, ALL,
     160, 128, {0}, false, false},
    {"MCV",          150, 2, 900, 80, MOVE_TRACKED, 20, 1, 1, 0, ALL,
     160, 64, {0}, false, false},
    {"Saboteur",      10, 1, 120, 48, MOVE_FOOT, 40, 3, 0, 0, H(ORDOS),
     700, 0, {0}, false, false},
    {"Carryall",     100, 0, 800, 64, MOVE_AIR, 200, 3, 0, 0, ALL,
     36, 0, {0}, false, false},
    {"Ornithopter",   25, 5, 600, 96, MOVE_AIR, 150, 2, 1, B(IX), ALL & ~H(HARKONNEN),
     105, 0, {SHOT_MINIROCKET, 50, 50, 300}, false, true}};

const BuildingRule building_rules[BUILDING_TYPES] = {
    // points sight cost time, level levels, storage power, width height, needs, houses, products, priority, survivor, weapon
    {"Concrete", 20, 1, 5, 16, 0, 0, 0, 0, 1, 1,
     0, ALL,
     {NO_PRODUCT}, 5, 0, {0}},
    {"Concrete 2x2", 20, 1, 20, 16, 1, 0, 0, 0, 2, 2,
     0, ALL,
     {NO_PRODUCT}, 10, 0, {0}},
    {"Palace", 1000, 5, 999, 130, 0, 0, 0, 80, 3, 3,
     B(STARPORT), ALL,
     {NO_PRODUCT}, 400, 128, {0}},
    {"Light Factory", 350, 3, 400, 96, 0, 1, 0, 20, 2, 2,
     B(WINDTRAP) | B(REFINERY), ALL,
     {UNIT_TRIKE, UNIT_RAIDER_TRIKE, UNIT_QUAD, NO_PRODUCT}, 200, 64, {0}},
    {"Heavy Factory", 200, 3, 600, 144, 0, 3, 0, 35, 3, 2,
     B(LIGHT_FACTORY) | B(WINDTRAP) | B(OUTPOST), ALL,
     {UNIT_TANK, UNIT_SIEGE_TANK, UNIT_LAUNCHER, UNIT_HARVESTER, UNIT_MCV, UNIT_SONIC_TANK, UNIT_DEVASTATOR, UNIT_DEVIATOR, NO_PRODUCT}, 600, 64, {0}},
    {"Hi-Tech", 400, 3, 500, 120, 0, 1, 0, 35, 3, 2,
     B(LIGHT_FACTORY) | B(WINDTRAP) | B(OUTPOST), ALL,
     {UNIT_CARRYALL, UNIT_THOPTER, NO_PRODUCT}, 200, 64, {0}},
    {"IX", 400, 3, 500, 120, 0, 0, 0, 40, 2, 2,
     B(WINDTRAP) | B(STARPORT) | B(REFINERY), ALL,
     {NO_PRODUCT}, 100, 192, {0}},
    {"WOR", 400, 3, 400, 104, 0, 1, 0, 20, 2, 2,
     B(WINDTRAP) | B(BARRACKS) | B(OUTPOST), ALL & ~H(ATREIDES),
     {UNIT_TROOPER, UNIT_TROOPERS, NO_PRODUCT}, 175, 128, {0}},
    {"Construction Yard", 400, 3, 400, 80, 0, 2, 0, 0, 2, 2,
     0, 0,
     {NO_PRODUCT}, 300, 64, {0}},
    {"Windtrap", 200, 2, 300, 48, 0, 0, 0, -100, 2, 2,
     0, ALL,
     {NO_PRODUCT}, 300, 64, {0}},
    {"Barracks", 300, 2, 300, 72, 0, 1, 0, 10, 2, 2,
     B(WINDTRAP) | B(OUTPOST), ALL & ~H(HARKONNEN),
     {UNIT_SOLDIER, UNIT_INFANTRY, NO_PRODUCT}, 100, 128, {0}},
    {"Starport", 500, 6, 500, 120, 0, 0, 0, 50, 3, 3,
     B(WINDTRAP) | B(REFINERY), ALL,
     // For every house: it buys them.
     {UNIT_TRIKE, UNIT_QUAD, UNIT_TANK, UNIT_SIEGE_TANK, UNIT_LAUNCHER, UNIT_HARVESTER, UNIT_MCV,
      UNIT_CARRYALL, UNIT_THOPTER, NO_PRODUCT}, 250, 128, {0}},
    {"Refinery", 450, 4, 400, 80, 0, 0, 1005, 30, 3, 2,
     B(WINDTRAP), ALL,
     {NO_PRODUCT}, 300, 128, {0}},
    {"Repair Facility", 200, 3, 700, 80, 0, 0, 0, 20, 3, 2,
     B(LIGHT_FACTORY) | B(WINDTRAP) | B(OUTPOST), ALL,
     {NO_PRODUCT}, 600, 128, {0}},
    {"Wall", 50, 1, 50, 40, 0, 0, 0, 0, 1, 1,
     B(WINDTRAP) | B(OUTPOST), ALL,
     {NO_PRODUCT}, 30, 0, {0}},
    {"Turret", 200, 2, 125, 64, 0, 0, 0, 10, 1, 1,
     B(WINDTRAP) | B(OUTPOST), ALL,
     {NO_PRODUCT}, 225, 64,
     {SHOT_BULLET, 5, 20, 120}},
    {"Rocket Turret", 200, 5, 250, 96, 2, 0, 0, 25, 1, 1,
     B(WINDTRAP) | B(OUTPOST), ALL,
     {NO_PRODUCT}, 175, 64,
     {SHOT_TURRET_ROCKET, 8, 30, 160}},
    {"Silo", 150, 2, 150, 48, 0, 0, 1000, 5, 2, 2,
     B(WINDTRAP) | B(REFINERY), ALL,
     {NO_PRODUCT}, 150, 0, {0}},
    {"Outpost", 500, 10, 400, 80, 0, 0, 0, 30, 2, 2,
     B(WINDTRAP), ALL,
     {NO_PRODUCT}, 275, 128, {0}}};

bool unit_flies(UnitType type) { return unit_rules[type].movement == MOVE_AIR; }

int unit_level(UnitType type, House house) {
    // Ordos has no launcher, which is what the second level is for.
    return unit_rules[type].level - (type == UNIT_SIEGE_TANK && house == HOUSE_ORDOS);
}

// A house does not need what it cannot build: Harkonnen has no barracks.
uint32_t building_needs(BuildingType type, House house) {
    uint32_t needs = building_rules[type].needs;
    for (int i = 0; i < BUILDING_TYPES; i++)
        if (!(building_rules[i].houses & 1u << house))
            needs &= ~(1u << i);
    return needs;
}

int building_levels(BuildingType type, House house) {
    if (type == BUILDING_HI_TECH && house == HOUSE_HARKONNEN)
        return 0; // it has no thopters
    return building_rules[type].levels - (type == BUILDING_HEAVY_FACTORY && house == HOUSE_ORDOS);
}

// Harkonnen has no trike, so without it a light factory would make nothing.
int building_first_level(BuildingType type, House house) {
    return type == BUILDING_LIGHT_FACTORY && house == HOUSE_HARKONNEN;
}

bool building_can_be_captured(BuildingType type) {
    return !((B(SLAB) | B(SLAB4) | B(WALL) | B(PALACE) | B(IX) | B(BARRACKS) | B(WOR) | B(OUTPOST)) >> type & 1);
}

PalaceWeapon palace_weapon(House house) {
    return house == HOUSE_HARKONNEN ? PALACE_MISSILE : house == HOUSE_ATREIDES ? PALACE_FREMEN : PALACE_SABOTEUR;
}

int palace_time(House house) { return house == HOUSE_HARKONNEN ? 600 : 300; }
