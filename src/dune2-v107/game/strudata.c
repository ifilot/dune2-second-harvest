/* The structure types: the table that says what each of the 19 kinds of
 * structure costs, needs, makes and looks like, with the footprints
 * (layouts) and the animations its rows refer to, and the routine that
 * finds a type by its name.
 *
 * Resident segment 05AE (directory row 3), 000B..0057, the near data
 * DS:2916..2C9E, that is the footprint tables and then the strings of the
 * table, and the far data segments 2B18..2B3D. That code and data come
 * from one source file is a conclusion: they moved together from v1.0 to
 * v1.07, and as one file they give the bytes of both. The names are
 * assigned, not historical.
 *
 * Main data
 *   layout_...        six tables with one entry for each layout
 *   ..._script        what the ground images of a structure do while it
 *                     is in one state; run by stamp.c
 *   structure_types   the type table (StructureType, structur.h)
 *
 * v1.07: the picture numbers (icon) are other ones for the same pictures,
 * 5 higher, and a silo stores 1000, in v1.0 1005 like the refinery.
 *
 * Build: bcc -ml.
 * EXACT: the animations are declared with [], so that each gets a far
 * segment of its own. The type table is declared with its size: the
 * compiler then appends it to the segment of the last animation, which
 * is why it starts at 2B3D:000A. */

#include <string.h>
#include "dune2.h"
#include "g_struct.h"

/* ---- footprint tables, indexed by layout -------------------------- */

/* The distance to a tile x to the right and y down, in tile numbers. */
#define T(x, y) ((y) * MAP_SIDE + (x))

/* clang-format off */

/* [DS:2916] The tiles a footprint covers, from its anchor, the top left
 * tile. layout_tile_counts says how many there are; the rest is 0. */
int layout_tile_offsets[LAYOUTS][9] = {
    {0},
    {0, T(1,0)},
    {0, T(0,1)},
    {0, T(1,0), T(0,1), T(1,1)},
    {0, T(1,0), T(0,1), T(1,1), T(0,2), T(1,2)},
    {0, T(1,0), T(2,0), T(0,1), T(1,1), T(2,1)},
    {0, T(1,0), T(2,0), T(0,1), T(1,1), T(2,1), T(0,2), T(1,2), T(2,2)}
};

/* [DS:2994] The footprint tile on the side of each of the eight
 * directions, clockwise from north. The scripts measure the distance to
 * a structure to such a tile (v1.07: refer.c, in v1.0 scriptfn.c). */
unsigned layout_edges[LAYOUTS][8] = {
    {0},
    {0, T(1,0), T(1,0), T(1,0), T(1,0)},
    {0, 0, 0, T(0,1), T(0,1), T(0,1)},
    {0, T(1,0), T(1,0), T(1,1), T(1,1), T(0,1), T(0,1)},
    {0, T(1,0), T(1,1), T(1,2), T(1,2), T(0,2), T(0,1)},
    {T(1,0), T(2,0), T(2,0), T(2,1), T(1,1), T(0,1)},
    {T(1,0), T(2,0), T(2,1), T(2,2), T(1,2), T(0,2), T(0,1)}
};

/* [DS:2A04] The number of tiles. */
int layout_tile_counts[LAYOUTS] = { 1, 2, 2, 4, 6, 6, 9 };

/* [DS:2A12] The tiles around a footprint, clockwise from the one above
 * the anchor, ended by 0.
 *
 * ORIGINAL: the row of LAYOUT_3X3 is full and has no 0 at its end.
 * exit_tile (structur.c) can read one entry past it, the first word of
 * layout_sizes. */
int layout_neighbors[LAYOUTS][16] = {
    {T(0,-1), T(1,-1), T(1,0), T(1,1), T(0,1), T(-1,1), T(-1,0),
      T(-1,-1)},
    {T(0,-1), T(1,-1), T(2,-1), T(2,0), T(2,1), T(1,1), T(0,1),
      T(-1,1), T(-1,0), T(-1,-1)},
    {T(0,-1), T(1,-1), T(1,0), T(1,1), T(1,2), T(0,2), T(-1,2),
      T(-1,1), T(-1,0), T(-1,-1)},
    {T(0,-1), T(1,-1), T(2,-1), T(2,0), T(2,1), T(2,2), T(1,2),
      T(0,2), T(-1,2), T(-1,1), T(-1,0), T(-1,-1)},
    {T(0,-1), T(1,-1), T(2,-1), T(2,0), T(2,1), T(2,2), T(2,3),
      T(1,3), T(0,3), T(-1,3), T(-1,2), T(-1,1), T(-1,0), T(-1,-1)},
    {T(0,-1), T(1,-1), T(2,-1), T(3,-1), T(3,0), T(3,1), T(3,2),
      T(2,2), T(1,2), T(0,2), T(-1,2), T(-1,1), T(-1,0), T(-1,-1)},
    {T(0,-1), T(1,-1), T(2,-1), T(3,-1), T(3,0), T(3,1), T(3,2),
      T(3,3), T(2,3), T(1,3), T(0,3), T(-1,3), T(-1,2), T(-1,1),
      T(-1,0), T(-1,-1)}
};

/* [DS:2AF2] Width and height in tiles. */
Size layout_sizes[LAYOUTS] = {
    {1,1}, {2,1}, {1,2}, {2,2}, {2,3}, {3,2}, {3,3}
};

/* A distance on the map as a Position: 256 to the tile. */
#define AT(x, y) ((Position)(y) << 16 | (x))

/* [DS:2B0E] The centre of a footprint, from the top left corner of its
 * anchor.
 *
 * DEFECT: LAYOUT_3X2 has x 640, two and a half tiles, where the middle
 * of three tiles is 384. The point lies in the right hand column.
 * reference_position (refer.c), structure_damage and, new in v1.07,
 * structure_target use it. */
Position layout_centers[LAYOUTS] = {
    AT(128,128), AT(256,128), AT(128,256), AT(256,256), AT(256,384),
    AT(640,256), AT(384,384)
};

/* ---- animations --------------------------------------------------- */

/* A command is one word: the operation in the top 4 bits and a signed
 * operand of 12 bits (image_stamp_update, stamp.c). An animation runs
 * from its first word until it ends or another one replaces it. */
#define END        0x1000               /* stop and keep the images */
#define WAIT(n)    (0x3000 | (n))       /* n ticks, plus 0..3 at random */
#define RESTART    0x4000               /* back to the first word */
#define SHOW(n)    (0x6000 | (n))       /* set the ground images to frame
                                         * n of the icon group: one image
                                         * for each tile of the layout */
#define SKIP(n)    (0x7000 | ((n) & 0x0fff))
                                        /* go n words on, counted from
                                         * this word. SKIP(-4) repeats the
                                         * two frames in front of it for
                                         * ever: a RESTART behind it is
                                         * never reached */

/* [2B18:0000] Where a structure was destroyed (structure_retire,
 * structur.c): frame 1, the ruin. */
unsigned far structure_rubble[] = { SHOW(1), WAIT(300), END };

/* [2B19:0000] For a structure whose state is below 0 (structure_stamp,
 * structur.c): frame 0. */
unsigned far structure_idle[] = { SHOW(0), END };

/* [2B1A:0000]..[2B3D:0009] The animations the type table refers to.
 * Each has a segment of its own; its number is given on the right. The
 * digit at the end of a name is the state of the structure (0 idle, 1
 * busy, 2 ready); a name without one serves all three states. */
static unsigned far slab_script[] = {                       /* [2B1A:0000] */
    SHOW(2), WAIT(300), END
};
static unsigned far outpost_script[] = {                    /* [2B1B:0000] */
    SHOW(2), WAIT(30), SHOW(3), WAIT(30), SHOW(4), WAIT(30), SHOW(5),
    WAIT(30), RESTART
};
static unsigned far palace_script[] = {                     /* [2B1D:0000] */
    SHOW(2), WAIT(30), SHOW(3), WAIT(30), RESTART
};
static unsigned far starport_script_0[] = {                 /* [2B1E:0000] */
    SHOW(2), WAIT(30), SHOW(3), WAIT(30), RESTART
};
static unsigned far starport_script_1[] = {                 /* [2B1F:0000] */
    SHOW(2), WAIT(30), SHOW(5), WAIT(30), SHOW(6), WAIT(30), SHOW(7),
    WAIT(30), RESTART
};
static unsigned far starport_script_2[] = {                 /* [2B21:0000] */
    SHOW(8), WAIT(30), SHOW(9), WAIT(30), RESTART
};
static unsigned far hi_tech_script_0[] = {                  /* [2B22:0000] */
    SHOW(2), WAIT(30), SHOW(3), WAIT(30), RESTART
};
static unsigned far hi_tech_script_1[] = {                  /* [2B23:0000] */
    SHOW(7), WAIT(30), SHOW(6), WAIT(30), SHOW(5), WAIT(30), SHOW(4),
    WAIT(30), SKIP(-4), RESTART
};
static unsigned far hi_tech_script_2[] = {                  /* [2B25:0000] */
    SHOW(4), WAIT(30), SHOW(5), WAIT(30), SHOW(6), WAIT(30), SHOW(7),
    WAIT(30), SKIP(-4), RESTART
};
static unsigned far heavy_factory_script_0[] = {            /* [2B27:0000] */
    SHOW(2), WAIT(30), SHOW(3), WAIT(30), RESTART
};
static unsigned far heavy_factory_script_1[] = {            /* [2B28:0000] */
    SHOW(2), WAIT(30), SHOW(3), WAIT(30), RESTART
};
static unsigned far heavy_factory_script_2[] = {            /* [2B29:0000] */
    SHOW(4), WAIT(30), SHOW(5), WAIT(30), SHOW(6), WAIT(30), SHOW(7),
    WAIT(30), SKIP(-4), RESTART
};
static unsigned far light_factory_script_0[] = {            /* [2B2B:0000] */
    SHOW(2), WAIT(30), SHOW(3), WAIT(30), RESTART
};
static unsigned far light_factory_script_1[] = {            /* [2B2C:0000] */
    SHOW(2), WAIT(30), SHOW(3), WAIT(30), RESTART
};
static unsigned far light_factory_script_2[] = {            /* [2B2D:0000] */
    SHOW(2), WAIT(30), SHOW(5), WAIT(30), SHOW(3), WAIT(30), SHOW(4),
    WAIT(30), SHOW(2), WAIT(30), SHOW(5), WAIT(30), SHOW(4), WAIT(30),
    SKIP(-4)
};
static unsigned far refinery_script_0[] = {                 /* [2B2F:0000] */
    SHOW(2), WAIT(30), SHOW(3), WAIT(30), RESTART
};
static unsigned far refinery_script_1[] = {                 /* [2B30:0000] */
    SHOW(2), WAIT(30), SHOW(5), WAIT(30), SHOW(6), WAIT(30), SHOW(7),
    WAIT(30), RESTART
};
static unsigned far refinery_script_2[] = {                 /* [2B32:0000] */
    SHOW(8), WAIT(30), SHOW(9), WAIT(30), RESTART
};
static unsigned far ix_script[] = {                         /* [2B33:0000] */
    SHOW(2), WAIT(30), SHOW(3), WAIT(30), RESTART
};
static unsigned far wor_script[] = {                        /* [2B34:0000] */
    SHOW(2), WAIT(30), SHOW(3), WAIT(30), RESTART
};
static unsigned far construction_yard_script[] = {          /* [2B35:0000] */
    SHOW(2), WAIT(30), SHOW(3), WAIT(30), RESTART
};
static unsigned far repair_script_0[] = {                   /* [2B36:0000] */
    SHOW(8), WAIT(60), SHOW(9), WAIT(60), SHOW(6), WAIT(60), SHOW(5),
    WAIT(60), SHOW(2), WAIT(60), SHOW(3), WAIT(60), SKIP(-4), RESTART
};
static unsigned far repair_script_1[] = {                   /* [2B38:0000] */
    SHOW(2), WAIT(60), SHOW(3), WAIT(60), RESTART
};
static unsigned far repair_script_2[] = {                   /* [2B39:0000] */
    SHOW(2), WAIT(60), SHOW(5), WAIT(60), SHOW(6), WAIT(60), SHOW(9),
    WAIT(60), SHOW(8), WAIT(60), SKIP(-4), RESTART
};
static unsigned far windtrap_script[] = {                   /* [2B3B:0000] */
    SHOW(2), WAIT(30), SHOW(3), WAIT(30), RESTART
};
static unsigned far silo_script[] = {                       /* [2B3C:0000] */
    SHOW(2), WAIT(30), SHOW(3), WAIT(30), RESTART
};
static unsigned far barracks_script[] = {                   /* [2B3D:0000] */
    SHOW(2), WAIT(30), SHOW(3), WAIT(30), RESTART
};

/* ---- structure types ---------------------------------------------- */

#define U(type) (1UL << (type))         /* a unit type in `enters` */

/* What the construction yard requires: all of the types 0 to 15. It is
 * never on offer; its campaign, 99, rules it out as well. */
#define NEVER_BUILDABLE 0xffffUL

#define H(house) (1 << (house))         /* a house in `houses` */
#define HOUSES_ALL 0x3f                 /* all six */

/* [2B3D:000A] The structure types, by their number (STRUCTURE_...).
 *
 * The lines of a row hold, in the order of the members:
 *   label text, name, name text, WSA file,
 *   flags,
 *   spawn chance, hit points, sight, icon,
 *   cost, build time, campaign,
 *   requires,
 *   sort rank, upgrade level, actions (not used here), available,
 *   hint text, build priority, target priority,
 *   houses,
 *   enters: the unit types let in,
 *   storage, power, layout, icon group,
 *   animation for the states idle, busy and ready,
 *   products: unit types,
 *   upgrade campaigns: the campaign from which upgrade 1, 2 and 3 can
 *     be bought, 0 none
 * `available` is written at run time (structur.c); `name` is
 * what structure_type_by_name looks for.
 *
 * The slabs and the wall become plain tiles when they are placed
 * (structure_place), so slab_script is never run. */
StructureType far structure_types[STRUCTURE_TYPES] = {
    /* 0: STRUCTURE_SLAB */
    { STR_CONCRETE, "Concrete", STR_SMALL_CONCRETE_SLAB, "slab.wsa",
      TYPE_0004 | TYPE_NOT_ON_SLAB,
      0, 20, 1, 65,
      5, 16, 1,
      0,
      2, 0, { 0, 0, 0, 0 }, 0,
      HINT_CONCRETE, 0, 5,
      HOUSES_ALL,
      0UL,
      0, 0, LAYOUT_1X1, 8,
      { slab_script, slab_script, slab_script },
      { -1, -1, -1, -1, -1, -1, -1, -1 },
      { 0, 0, 0 } },
    /* 1: STRUCTURE_SLAB4 */
    { STR_CONCRETE_4, "Concrete4", STR_LARGE_CONCRETE_SLAB, "4slab.wsa",
      TYPE_0004 | TYPE_NOT_ON_SLAB,
      0, 20, 1, 83,
      20, 16, 4,
      0,
      4, 1, { 0, 0, 0, 0 }, 0,
      HINT_CONCRETE, 0, 10,
      HOUSES_ALL,
      0UL,
      0, 0, LAYOUT_2X2, 8,
      { slab_script, slab_script, slab_script },
      { -1, -1, -1, -1, -1, -1, -1, -1 },
      { 0, 0, 0 } },
    /* 2: STRUCTURE_PALACE */
    { STR_PALACE, "Palace", STR_HOUSE_PALACE, "palace.wsa",
      0,
      128, 1000, 5, 66,
      999, 130, 8,
      NEEDS(STRUCTURE_STARPORT),
      5, 0, { 0, 0, 0, 0 }, 0,
      HINT_PALACE, 0, 400,
      HOUSES_ALL,
      0UL,
      0, 80, LAYOUT_3X3, 11,
      { palace_script, palace_script, palace_script },
      { -1, -1, -1, -1, -1, -1, -1, -1 },
      { 0, 0, 0 } },
    /* 3: STRUCTURE_LIGHT_FACTORY */
    { STR_LIGHT_FCTRY, "Light Fctry", STR_LIGHT_VEHICLE_FACTORY,
      "liteftry.wsa",
      TYPE_FACTORY | TYPE_CAPTURABLE,
      64, 350, 3, 67,
      400, 96, 3,
      NEEDS(STRUCTURE_WINDTRAP) | NEEDS(STRUCTURE_REFINERY),
      14, 0, { 0, 0, 0, 0 }, 0,
      HINT_LIGHT_FACTORY, 0, 200,
      HOUSES_ALL,
      0UL,
      0, 20, LAYOUT_2X2, 12,
      { light_factory_script_0, light_factory_script_1,
        light_factory_script_2 },
      { UNIT_TRIKE, UNIT_QUAD, -1, -1, -1, -1, -1, -1 },
      { 3, 0, 0 } },
    /* 4: STRUCTURE_HEAVY_FACTORY */
    { STR_HEAVY_FCTRY, "Heavy Fctry", STR_HEAVY_VEHICLE_FACTORY, "hvyftry.wsa",
      TYPE_FACTORY | TYPE_CAPTURABLE,
      64, 200, 3, 68,
      600, 144, 4,
      NEEDS(STRUCTURE_LIGHT_FACTORY) | NEEDS(STRUCTURE_WINDTRAP) |
      NEEDS(STRUCTURE_OUTPOST),
      28, 0, { 0, 0, 0, 0 }, 0,
      HINT_HEAVY_FACTORY, 0, 600,
      HOUSES_ALL,
      0UL,
      0, 35, LAYOUT_3X2, 13,
      { heavy_factory_script_0, heavy_factory_script_1,
        heavy_factory_script_2 },
      { UNIT_SIEGE_TANK, UNIT_LAUNCHER, UNIT_HARVESTER, UNIT_TANK,
        UNIT_DEVASTATOR, UNIT_DEVIATOR, UNIT_MCV, UNIT_SONIC_TANK },
      { 4, 5, 6 } },
    /* 5: STRUCTURE_HI_TECH */
    { STR_HI_TECH, "Hi-Tech", STR_HI_TECH_FACTORY, "hitcftry.wsa",
      TYPE_FACTORY | TYPE_CAPTURABLE,
      64, 400, 3, 69,
      500, 120, 5,
      NEEDS(STRUCTURE_LIGHT_FACTORY) | NEEDS(STRUCTURE_WINDTRAP) |
      NEEDS(STRUCTURE_OUTPOST),
      30, 0, { 0, 0, 0, 0 }, 0,
      HINT_HI_TECH_FACTORY, 0, 200,
      HOUSES_ALL,
      0UL,
      0, 35, LAYOUT_3X2, 14,
      { hi_tech_script_0, hi_tech_script_1, hi_tech_script_2 },
      { UNIT_CARRYALL, UNIT_THOPTER, -1, -1, -1, -1, -1, -1 },
      { 7, 0, 0 } },
    /* 6: STRUCTURE_IX */
    { STR_IX, "IX", STR_HOUSE_OF_IX, "ix.wsa",
      0,
      192, 400, 3, 70,
      500, 120, 7,
      NEEDS(STRUCTURE_WINDTRAP) | NEEDS(STRUCTURE_STARPORT) |
      NEEDS(STRUCTURE_REFINERY),
      34, 0, { 0, 0, 0, 0 }, 0,
      HINT_HOUSE_IX, 0, 100,
      HOUSES_ALL,
      0UL,
      0, 40, LAYOUT_2X2, 15,
      { ix_script, ix_script, ix_script },
      { -1, -1, -1, -1, -1, -1, -1, -1 },
      { 0, 0, 0 } },
    /* 7: STRUCTURE_WOR */
    { STR_WOR, "WOR", STR_WOR_TROOPER_FACILITY, "wor.wsa",
      TYPE_FACTORY,
      128, 400, 3, 71,
      400, 104, 5,
      NEEDS(STRUCTURE_WINDTRAP) | NEEDS(STRUCTURE_BARRACKS) |
      NEEDS(STRUCTURE_OUTPOST),
      20, 0, { 0, 0, 0, 0 }, 0,
      HINT_WOR, 0, 175,
      HOUSES_ALL & ~H(HOUSE_ATREIDES),
      0UL,
      0, 20, LAYOUT_2X2, 16,
      { wor_script, wor_script, wor_script },
      { UNIT_TROOPER, UNIT_TROOPERS, -1, -1, -1, -1, -1, -1 },
      { 6, 0, 0 } },
    /* 8: STRUCTURE_CONSTRUCTION_YARD */
    { STR_CONST_YARD, "Const Yard", STR_CONSTRUCTION_YARD, "construc.wsa",
      TYPE_FACTORY | TYPE_NOT_ON_SLAB | TYPE_CAPTURABLE,
      64, 400, 3, 72,
      400, 80, 99,
      NEVER_BUILDABLE,
      0, 0, { 0, 0, 0, 0 }, 0,
      HINT_CONSTRUCTION_FACILITY, 0, 300,
      HOUSES_ALL,
      0UL,
      0, 0, LAYOUT_2X2, 17,
      { construction_yard_script, construction_yard_script,
        construction_yard_script },
      { -1, -1, -1, -1, -1, -1, -1, -1 },
      { 4, 6, 0 } },
    /* 9: STRUCTURE_WINDTRAP */
    { STR_WINDTRAP, "Windtrap", STR_WINDTRAP_POWER_CENTER, "windtrap.wsa",
      TYPE_CAPTURABLE,
      64, 200, 2, 73,
      300, 48, 1,
      0,
      6, 0, { 0, 0, 0, 0 }, 0,
      HINT_WINDTRAP, 0, 300,
      HOUSES_ALL,
      0UL,
      0, -100, LAYOUT_2X2, 19,
      { windtrap_script, windtrap_script, windtrap_script },
      { -1, -1, -1, -1, -1, -1, -1, -1 },
      { 0, 0, 0 } },
    /* 10: STRUCTURE_BARRACKS */
    { STR_BARRACKS, "Barracks", STR_INFANTRY_BARRACKS, "barrac.wsa",
      TYPE_FACTORY,
      128, 300, 2, 74,
      300, 72, 2,
      NEEDS(STRUCTURE_WINDTRAP) | NEEDS(STRUCTURE_OUTPOST),
      18, 0, { 0, 0, 0, 0 }, 0,
      HINT_BARRACKS, 0, 100,
      HOUSES_ALL & ~H(HOUSE_HARKONNEN),
      0UL,
      0, 10, LAYOUT_2X2, 18,
      { barracks_script, barracks_script, barracks_script },
      { UNIT_SOLDIER, UNIT_INFANTRY, -1, -1, -1, -1, -1, -1 },
      { 2, 0, 0 } },
    /* 11: STRUCTURE_STARPORT */
    { STR_STARPORT, "Starport", STR_STARPORT_FACILITY, "starport.wsa",
      TYPE_FACTORY | TYPE_SHOWS_PARTNER | TYPE_CAPTURABLE,
      128, 500, 6, 75,
      500, 120, 6,
      NEEDS(STRUCTURE_WINDTRAP) | NEEDS(STRUCTURE_REFINERY),
      32, 0, { 0, 0, 0, 0 }, 0,
      HINT_STARTPORT, 0, 250,
      HOUSES_ALL,
      0UL,
      0, 50, LAYOUT_3X3, 20,
      { starport_script_0, starport_script_1, starport_script_2 },
      { -1, -1, -1, -1, -1, -1, -1, -1 },
      { 0, 0, 0 } },
    /* 12: STRUCTURE_REFINERY */
    { STR_REFINERY, "Refinery", STR_SPICE_REFINERY, "refinery.wsa",
      TYPE_SHOWS_PARTNER | TYPE_CAPTURABLE,
      128, 450, 4, 76,
      400, 80, 1,
      NEEDS(STRUCTURE_WINDTRAP),
      8, 0, { 0, 0, 0, 0 }, 0,
      HINT_SPICE_REFINERY, 0, 300,
      HOUSES_ALL,
      U(UNIT_HARVESTER),
      1005, 30, LAYOUT_3X2, 21,
      { refinery_script_0, refinery_script_1, refinery_script_2 },
      { -1, -1, -1, -1, -1, -1, -1, -1 },
      { 0, 0, 0 } },
    /* 13: STRUCTURE_REPAIR */
    { STR_REPAIR_2, "Repair", STR_REPAIR_FACILITY, "repair.wsa",
      TYPE_CAPTURABLE,
      128, 200, 3, 77,
      700, 80, 5,
      NEEDS(STRUCTURE_LIGHT_FACTORY) | NEEDS(STRUCTURE_WINDTRAP) |
      NEEDS(STRUCTURE_OUTPOST),
      24, 0, { 0, 0, 0, 0 }, 0,
      HINT_REPAIR_FACILITY, 0, 600,
      HOUSES_ALL,
      U(UNIT_LAUNCHER) | U(UNIT_DEVIATOR) | U(UNIT_TANK) | U(UNIT_SIEGE_TANK) |
      U(UNIT_DEVASTATOR) | U(UNIT_SONIC_TANK) | U(UNIT_TRIKE) |
      U(UNIT_RAIDER_TRIKE) | U(UNIT_QUAD) | U(UNIT_HARVESTER),
      0, 20, LAYOUT_3X2, 22,
      { repair_script_0, repair_script_1, repair_script_2 },
      { -1, -1, -1, -1, -1, -1, -1, -1 },
      { 0, 0, 0 } },
    /* 14: STRUCTURE_WALL */
    { STR_WALL, "Wall", STR_BASE_DEFENSE_WALL, "wall.wsa",
      TYPE_0004,
      0, 50, 1, 78,
      50, 40, 4,
      NEEDS(STRUCTURE_WINDTRAP) | NEEDS(STRUCTURE_OUTPOST),
      16, 0, { 0, 0, 0, 0 }, 0,
      HINT_WALL, 0, 30,
      HOUSES_ALL,
      0UL,
      0, 0, LAYOUT_1X1, 6,
      { 0, 0, 0 },
      { -1, -1, -1, -1, -1, -1, -1, -1 },
      { 0, 0, 0 } },
    /* 15: STRUCTURE_TURRET */
    { STR_TURRET, "Turret", STR_CANNON_TURRET, "turret.wsa",
      TYPE_CAPTURABLE,
      64, 200, 2, 79,
      125, 64, 5,
      NEEDS(STRUCTURE_WINDTRAP) | NEEDS(STRUCTURE_OUTPOST),
      22, 0, { 0, 0, 0, 0 }, 0,
      HINT_GUN_TURRET, 75, 150,
      HOUSES_ALL,
      0UL,
      0, 10, LAYOUT_1X1, ICON_GROUP_TURRET,
      { 0, 0, 0 },
      { -1, -1, -1, -1, -1, -1, -1, -1 },
      { 0, 0, 0 } },
    /* 16: STRUCTURE_ROCKET_TURRET */
    { STR_R_TURRET, "R-Turret", STR_ROCKET_TURRET, "rturret.wsa",
      TYPE_CAPTURABLE,
      64, 200, 5, 80,
      250, 96, 0,
      NEEDS(STRUCTURE_WINDTRAP) | NEEDS(STRUCTURE_OUTPOST),
      26, 2, { 0, 0, 0, 0 }, 0,
      HINT_ROCKET_TURRET, 100, 75,
      HOUSES_ALL,
      0UL,
      0, 25, LAYOUT_1X1, ICON_GROUP_ROCKET_TURRET,
      { 0, 0, 0 },
      { -1, -1, -1, -1, -1, -1, -1, -1 },
      { 0, 0, 0 } },
    /* 17: STRUCTURE_SILO */
    { STR_SPICE_SILO, "Spice Silo", STR_SPICE_STORAGE_SILO, "storage.wsa",
      TYPE_CAPTURABLE,
      0, 150, 2, 81,
      150, 48, 2,
      NEEDS(STRUCTURE_WINDTRAP) | NEEDS(STRUCTURE_REFINERY),
      12, 0, { 0, 0, 0, 0 }, 0,
      HINT_SPICE_SILO, 0, 150,
      HOUSES_ALL,
      0UL,
      1000, 5, LAYOUT_2X2, 25,
      { silo_script, silo_script, silo_script },
      { -1, -1, -1, -1, -1, -1, -1, -1 },
      { 0, 0, 0 } },
    /* 18: STRUCTURE_OUTPOST */
    { STR_OUTPOST, "Outpost", STR_RADAR_OUTPOST, "headqrts.wsa",
      0,
      128, 500, 10, 82,
      400, 80, 2,
      NEEDS(STRUCTURE_WINDTRAP),
      10, 0, { 0, 0, 0, 0 }, 0,
      HINT_OUTPOST, 0, 275,
      HOUSES_ALL,
      0UL,
      0, 30, LAYOUT_2X2, 26,
      { outpost_script, outpost_script, outpost_script },
      { -1, -1, -1, -1, -1, -1, -1, -1 },
      { 0, 0, 0 } }
};

/* clang-format on */

/* [05AE:000B] The number of the structure type with a name, compared
 * without regard to case. The scenario loader (scenload.c) and the reader
 * of PROFILE.INI (gameinit.c) use it.
 *
 *   returns  STRUCTURE_...; -1 for a null or an unknown name */
int far structure_type_by_name(char far *name)
{
    int type;

    if (name) {
        for (type = 0; type < STRUCTURE_TYPES; type++)
            if (!stricmp(structure_types[type].name, name)) return type;
    }
    return -1;
}
