#include "maps.h"
#include "maps.inc"
#include <string.h>

_Static_assert(sizeof maps / sizeof *maps == MAP_COUNT, "another number of maps");

Land map_land(const MapInfo *map, int tile) { return (Land)(map->land[tile / 2] >> (tile % 2 ? 4 : 0) & 15); }

int map_find(const char *id) {
    for (int i = 0; i < MAP_COUNT; i++)
        if (!strcmp(maps[i].id, id))
            return i;
    return -1;
}
