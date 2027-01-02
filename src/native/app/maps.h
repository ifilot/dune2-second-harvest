// The maps of Enhanced that somebody has laid out, beside those that come from a
// number. They are texts in src/native/maps, and built into the program.
#pragma once
#include <stdint.h>

enum { MAP_COUNT = 8, MAP_STARTS = 4 };
typedef enum { LAND_SAND, LAND_DUNE, LAND_ROCK, LAND_MOUNTAIN, LAND_SPICE, LAND_THICK_SPICE, LANDS } Land;
typedef struct {
    const char *id, *name, *about; // id: the name of its file, in second-harvest.cfg
    int side;                      // in tiles
    int32_t starts[MAP_STARTS];    // tiles, around the middle
    const uint8_t *land;           // two tiles in a byte, the first in its lower half
} MapInfo;
extern const MapInfo maps[];
Land map_land(const MapInfo *map, int tile);
int map_find(const char *id); // its place in maps, or -1
