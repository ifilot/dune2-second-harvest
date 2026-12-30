/* The map: 64 by 64 tiles of 4 bytes, kinds of ground, explosions. */
#ifndef DUNE2_MAP_H
#define DUNE2_MAP_H

#include "types.h"

#define MAP_SIDE   64
#define MAP_TILES  4096
#define TILE_SET   512              /* one bit for each tile */

/* The size of the map view in tiles. */
#define VIEW_COLUMNS 15
#define VIEW_ROWS    10

/* One coordinate of a Position at the far edge of the map: 64 tiles of
 * 256. */
#define MAP_EDGE 0x4000

/* A map tile, 4 bytes. */
typedef struct Tile {
    unsigned ground:9;              /* +00 image of the ground */
    unsigned overlay:7;             /* image on top of it, 0 none: a
                                     * crater, another mark, a dead unit,
                                     * tracks, a destroyed wall or the
                                     * edge of the fog; fog_image on a
                                     * tile that is not uncovered */
    unsigned char flags;            /* +02 house, then TILE_... */
    unsigned char index;            /* +03 unit or structure number + 1 */
} Tile;

/* Tile.flags. */
#define TILE_HOUSE      0x07        /* number of the house the tile
                                     * belongs to */
#define TILE_UNVEILED   0x08        /* uncovered for the player; set by
                                     * Map_Cell */
#define TILE_UNIT       0x10        /* a unit stands on it: index has
                                     * its number + 1 */
#define TILE_STRUCTURE  0x20        /* part of a structure: index has
                                     * its number + 1 */
#define TILE_ANIMATION  0x40        /* an image stamp of stamp.c runs
                                     * on it */
#define TILE_EXPLOSION  0x80        /* an effect of explosn.c runs on
                                     * it */

/* An entry of ground_images: the image number of the bare ground of a
 * tile, without slab, wall or structure. Spice that comes or goes changes
 * it (Spice_Adjust). */
#define GROUND_IMAGE_MASK   0x7fff
#define GROUND_CHANGED      0x8000  /* the ground of the tile is not
                                     * what the map generator made; a
                                     * saved game stores such tiles */

/* Tile.ground of a tile that the scenario editor lists under Field. */
#define GROUND_EDITOR_FIELD 511

/* Groups of image numbers in ICON.MAP: the index of stamp_images. The
 * structure types have groups of their own
 * (StructureType.icon_group). */
enum {
    ICON_GROUP_CRATERS_ROCK = 1,    /* craters: Landscape.crater 2 */
    ICON_GROUP_CRATERS_SAND = 2,    /* Landscape.crater 1 */
    ICON_GROUP_MARKS = 3,           /* wrecks of aircraft */
    ICON_GROUP_DEAD_UNITS = 4,
    ICON_GROUP_TRACKS = 5,
    ICON_GROUP_WALL = 6,            /* destroyed wall, then 74 walls */
    ICON_GROUP_FOG = 7,             /* 16, by the set of sides in fog */
    ICON_GROUP_SLAB = 8,            /* 0: fog_image, 2: the slab */
    ICON_GROUP_LANDSCAPE = 9,       /* the ground */
    ICON_GROUP_BLOOM = 10,
    ICON_GROUP_TURRET = 23,
    ICON_GROUP_ROCKET_TURRET = 24
};

/* Images of ICON_GROUP_LANDSCAPE: the first of the 16 for spice and
 * of the 16 for thick spice, one for each set of neighbours that have
 * spice too. */
enum { SPICE_IMAGES = 49, THICK_SPICE_IMAGES = 65 };

/* Record counts in SLOT_GAME. The structure pool excludes the extra
 * record skipped by initialize_game. */
#define STRUCTURE_POOL  82      /* v1.07: v1.0 has 80 */
#define STAMP_POOL      112     /* v1.07: v1.0 has 110 */
#define EXPLOSION_POOL  32

/* The kinds of ground: what Terrain_Type returns and the index into
 * landscapes. The names are inferred from the table and from the
 * tests of Terrain_Type. */
enum {
    LANDSCAPE_SAND, LANDSCAPE_PARTIAL_ROCK, LANDSCAPE_DUNE,
    LANDSCAPE_PARTIAL_DUNE, LANDSCAPE_ROCK, LANDSCAPE_MOSTLY_ROCK,
    LANDSCAPE_MOUNTAIN, LANDSCAPE_PARTIAL_MOUNTAIN, LANDSCAPE_SPICE,
    LANDSCAPE_THICK_SPICE, LANDSCAPE_SLAB, LANDSCAPE_WALL,
    LANDSCAPE_STRUCTURE, LANDSCAPE_DESTROYED_WALL, LANDSCAPE_BLOOM,
    LANDSCAPE_TYPES
};

/* The first argument of Unit_Mark and of Mark_Area: what happens to
 * the tiles that a unit or an explosion covers. It indexes the three
 * tables of tile handlers in map.c. */
enum { MARK_CLEAR, MARK_ENTER, MARK_REDRAW };

/* A kind of ground, 28 bytes; table at DS:35D6. name_text, icon and
 * hint_text are of the kind of label_text, icon and hint_text of
 * ObjectType (object.h), but nothing in the program reads them. */
typedef struct Landscape {
    int name_text;                  /* +00 text number of its name (STR_) */
    int icon;                       /* +02 image number of its picture */
    unsigned char speed[6];         /* +04 by movement class, 255 is full */
    int wobble;                     /* +0A units shake on it */
    int buildable;                  /* +0C takes a structure or wall */
    int sand;                       /* +0E */
    int slab;                       /* +10 takes a slab: bare rock */
    int takes_spice;                /* +12 not 0: spice can lie here, also
                                     * on sand and dunes. Only that is
                                     * tested; the values are -1, 25
                                     * for spice and 100 for thick spice */
    int crater;                     /* +14 index into effect_group
                                     * (explosn.c): 0 no craters, 1 as on
                                     * sand, 2 as on rock */
    int color, sprite;              /* +16 on the radar: a pixel at map
                                     * scale 0 (-1: the colour of the
                                     * house), else the first of two
                                     * sprites, for the scales 1 and 2 */
    int hint_text;                  /* +1A HINT_..., 0 none */
} Landscape;

/* The part of the map a scenario uses, by map scale. */
typedef struct MapBounds {
    int x, y, width, height;
} MapBounds;

/* A running explosion or other map effect, 20 bytes. */
typedef struct Explosion {
    long deadline;                  /* +00 */
    unsigned index;                 /* +04 */
    unsigned char owner;            /* +06 house; never set, so 0 */
    char dirty;                     /* +07 */
    unsigned char layer;            /* +08 0 or 1; no reader */
    unsigned char cursor;           /* +09 */
    unsigned image;                 /* +0A */
    const unsigned far *stream;     /* +0C its commands */
    Position position;              /* +10 */
} Explosion;

/* A route found by the path search (path.c). */
typedef struct Path {
    int start;                      /* tile */
    int cost;
    int count;                      /* steps and the end mark */
    char far *steps;                /* directions 0..7, -1 at the end */
} Path;

/* An image stamp at work: an animation on the map, 17 bytes. */
typedef struct Stamp {
    long deadline;                  /* +00 tick of the next step */
    int kind;                       /* +04 LAYOUT_... of its tiles */
    char owner;                     /* +06 house */
    unsigned char cursor;           /* +07 place in the stream */
    unsigned char image_kind;       /* +08 ICON_GROUP_... */
    const unsigned far *stream;     /* +09 commands */
    Position position;              /* +0D */
} Stamp;

#endif
