/* Game start-up: the map generator, the sprite files and map icons, the
 * command widgets, the values of PROFILE.INI, the main menu and the start
 * of the first mission.
 *
 * Overlay with the stub segment 32B7 (directory row 193), 0000..228A. One
 * original source file; the names are assigned, not historical.
 *
 * Main data
 *   map_records    the map, 64 by 64 tiles (Tile, map.h). The generator
 *                  uses the first word of a tile, image of the ground and
 *                  overlay, as one number: LAND(tile)
 *   stamp_images   the file ICON.MAP: groups of icon numbers, ICONS(group)
 *   sprites        the pointers to the sprites of the loaded files
 *   resource slots 3 the heights and the text of PROFILE.INI, 5 the map
 *                  icons with what initialize_icons puts behind them,
 *                  7 the sprites, 9 the map and the object pools
 *
 * How the routines relate
 *   initialize_game does the whole start: memory, colours, scripts,
 *   sprites (sprite_files_load), widgets (initialize_widgets, which calls
 *   widget_create), pools, main menu, and mission_start or
 *   mission_start_brief at the end. profile_load is called once from it.
 *   initialize_icons loads the icons and the unit scripts and does nothing
 *   while they are in memory; initialize_icons_discard makes it load them
 *   again. The scenario loader calls map_generate, which spreads the spice
 *   with map_spice_add.
 *
 * Build: bcc -ml -y -d. */
#include <mem.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dune2.h"

/* The public routines of this file.
 * EXACT: in this order and in front of the declaration headers; the entries
 * of the stub segment follow the order of first declaration (dune2.h). */
Widget far *far widget_create(Word id, Word key, int x, int y, int image,
                              int text, int unused_3a);
void far initialize_icons_discard(void);
void far initialize_game(int argc, char far *far *argv);
void far remap_house_fill(int house);
void far sprite_files_load(int set, int slot, void far *far *out);
void far initialize_icons(void);
void far map_generate(long seed);
Word far script_file_load(Text name, ScriptImage far *image,
                          ScriptCallback far *functions, Text storage);
Word far tile_pack_wrapped(int x, int y);
void far map_spice_add(int tile);

#include "g_data.h"
#include "g_flow.h"
#include "g_units.h"
#include "g_struct.h"
#include "g_houses.h"
#include "g_script.h"
#include "g_tiles.h"
#include "g_saves.h"
#include "g_widget.h"
#include "g_menus.h"
#include "g_mentat.h"
#include "g_scenes.h"
#include "g_sounds.h"
#include "e_data.h"
#include "e_video.h"
#include "e_text.h"
#include "e_files.h"
#include "e_memory.h"
#include "e_input.h"
#include "e_time.h"

static void far initialize_facing_table(Byte far *map);
static void far initialize_widgets(void);
static void far profile_load(Text filename);

/* The first word of a tile, image of the ground and overlay, as one
 * number. While the map is generated it holds a height, then a kind of
 * ground (LANDSCAPE_...), then the number of an image. */
#define CELL_LAND(cell) (*(Word far *)(cell))
#define LAND(tile) CELL_LAND(&map_records[tile])

/* ICON.MAP starts with the word offsets of its groups of icon numbers. */
#define ICONS(group) (stamp_images + stamp_images[group])

/* What fog_image is taken from, the overlay of a tile that is not
 * uncovered. The group has 16 icons, 0 to 15, so this is the one behind
 * its end, icon 0 of ICON_GROUP_SLAB. The painter fills such a tile with
 * black and does not draw the icon. */
#define FOG_FULL 16

/* The grid of heights: 16 columns, one for each fourth tile, and 17 rows.
 * The last row is filled, but only 16 are put on the map. */
#define GRID_SIZE 272

/* The points around a centre that map_generate changes together, and the
 * steps of the interpolation of one square of 4 by 4 tiles. */
#define CLUSTER_POINTS 21
#define MIDPOINTS 21

/* The sides of a tile where the neighbour is of the same kind: a sum of
 * these is the number of the image within its kind. */
#define EDGE_NORTH 1
#define EDGE_EAST 2
#define EDGE_SOUTH 4
#define EDGE_WEST 8

/* The first image of each kind in ICON_GROUP_LANDSCAPE; sand has the image 0
 * only, the others have 16 each. */
#define ROCK_IMAGES 1
#define DUNE_IMAGES 17
#define MOUNTAIN_IMAGES 33

/* Bytes of the voice buffer: without a voice driver, with one, and with
 * one while the introduction plays. */
#define VOICE_SIZE_SILENT 12000
#define VOICE_SIZE_GAME 20000
#define VOICE_SIZE_INTRO 28000

/* The initialized data of this file, DS:1A76..1D9F, stands between the
 * routines: these two tables, the word [DS:1BE7], and two tables in front
 * of initialize_game. The strings come last. */

/* clang-format off */
/* [DS:1A76] The points of a cluster in the grid of heights, from its
 * centre: 16 is one row. */
signed char map_height_offsets[CLUSTER_POINTS] = {
    0,-1,1,-16,16,-17,17,-15,15,-2,2,-32,32,-4,4,-64,64,-30,30,-34,34
};

/* [DS:1A8B] The steps of the interpolation in a square of 4 by 4 tiles:
 * two points, from the corner of the square; the tile halfway between
 * them gets the mean height. Two sets, which take the middle of the
 * square from the one or the other diagonal. */
struct { int x1, y1, x2, y2; } map_height_midpoints[2 * MIDPOINTS] = {
    {0,0,4,0}, {4,0,4,4}, {0,0,0,4}, {0,4,4,4}, {0,0,0,2}, {0,2,0,4},
    {0,0,2,0}, {2,0,4,0}, {4,0,4,2}, {4,2,4,4}, {0,4,2,4}, {2,4,4,4},
    {0,0,4,4}, {2,0,2,2}, {0,0,2,2}, {4,0,2,2}, {0,2,2,2}, {2,2,4,2},
    {2,2,0,4}, {2,2,4,4}, {2,2,2,4},
    {0,0,4,0}, {4,0,4,4}, {0,0,0,4}, {0,4,4,4}, {0,0,0,2}, {0,2,0,4},
    {0,0,2,0}, {2,0,4,0}, {4,0,4,2}, {4,2,4,4}, {0,4,2,4}, {2,4,4,4},
    {4,0,0,4}, {2,0,2,2}, {0,0,2,2}, {4,0,2,2}, {0,2,2,2}, {2,2,4,2},
    {2,2,0,4}, {2,2,4,4}, {2,2,2,4}
};
/* clang-format on */

/* [32B7:0000] Generate the map of a scenario from its seed.
 *
 *  1. Fill the grid of heights with random numbers 0..10, add to them in
 *     1 to 16 clusters, and make 1 to 4 clusters low.
 *  2. Put the grid on the map, one height for each fourth tile, and
 *     interpolate the rest.
 *  3. Average every tile with its eight neighbours.
 *  4. Make kinds of ground of the heights, by two random limits.
 *  5. Scatter spice fields.
 *  6. Choose for every tile the image that fits its four neighbours.
 *  7. Store the icons, cover every tile and copy the ground to
 *     ground_images.
 *
 * The seed goes into random_generator_state and is not taken out again:
 * the numbers of random_next in the game that follows go on from here.
 *
 * DEFECT: offset 272 is one past the grid and is changed too.
 * DEFECT: the interpolation of the last row of squares reads tile row
 * 64, which is what follows the map in memory: the unit pool, as
 * initialize_game lays them out. At the right edge it takes column 0 for
 * column 64.
 * ORIGINAL: the search for a spice field goes on until it finds ground
 * that can hold spice; on a map without any it would never end. */
void far map_generate(long seed)
{
    int i;
    int j, center, at, x, y;
    Byte far *heights;

    /* The grid of heights: random numbers, clusters, low clusters. */
    random_generator_state = seed;
    heights = resource_slot(SLOT_BACK);
    for (i = 0; i < GRID_SIZE; i++) {
        heights[i] = random_next() & 15;
        if (heights[i] > 10) heights[i] = 10;
    }
    /* 1 to 16 clusters: 0..15 is added, and the sum taken modulo 16 */
    for (i = random_next() & 15; i >= 0; i--) {
        center = random_next() & 255;
        for (j = 0; j < CLUSTER_POINTS; j++) {
            at = center + map_height_offsets[j];
            at = max(0, at);
            at = min(GRID_SIZE, at);
            heights[at] = (heights[at] + (random_next() & 15)) & 15;
        }
    }
    /* 1 to 4 low clusters: 0..3 */
    for (i = random_next() & 3; i >= 0; i--) {
        center = random_next() & 255;
        for (j = 0; j < CLUSTER_POINTS; j++) {
            at = center + map_height_offsets[j];
            at = max(0, at);
            at = min(GRID_SIZE, at);
            heights[at] = random_next() & 3;
        }
    }

    /* Every fourth tile gets a height. */
    for (y = 0; y < MAP_SIDE; y += 4)
        for (x = 0; x < MAP_SIDE; x += 4)
            LAND(tile_pack(x, y)) = *heights++;

    /* Interpolate the rest. The two sets of steps alternate along a row of
     * squares. */
    {
        int set = 0;
        for (y = 0; y < MAP_SIDE; y += 4) {
            for (x = 0; x < MAP_SIDE; x += 4) {
                set = set == 0 ? 1 : 0; /* EXACT: two statements */
                set *= MIDPOINTS;
                for (i = set; i < set + MIDPOINTS; i++) {
                    Word a, b, middle;

                    a = tile_pack(x + map_height_midpoints[i].x1,
                                  y + map_height_midpoints[i].y1);
                    b = tile_pack(x + map_height_midpoints[i].x2,
                                  y + map_height_midpoints[i].y2);
                    middle = (a + b) / 2;
                    a = tile_pack_wrapped(x + map_height_midpoints[i].x1,
                                          y + map_height_midpoints[i].y1);
                    b = tile_pack_wrapped(x + map_height_midpoints[i].x2,
                                          y + map_height_midpoints[i].y2);
                    if (!(middle & 0xf000)) /* below MAP_TILES */
                        LAND(middle) = (LAND(a) + LAND(b) + 1) / 2;
                }
            }
        }
    }

    /* Average each tile with its eight neighbours; a neighbour off the map
     * counts as the tile itself. above and row keep the old heights of
     * the row before and of this one. */
    {
        Tile far *cell;
        Word here, n, ne, e, se, s, sw, w, nw;
        int k;
        Word above[MAP_SIDE], row[MAP_SIDE];

        memset(row, 0, sizeof row);
        cell = map_records;
        for (y = 0; y < MAP_SIDE; y++) {
            memcpy(above, row, sizeof above);
            for (k = 0; k < MAP_SIDE; k++)
                row[k] = CELL_LAND(cell + k);
            for (x = 0; x < MAP_SIDE; x++) {
                here = row[x];
                n = above[x];
                ne = above[x + 1];
                e = row[x + 1];
                se = CELL_LAND(cell + MAP_SIDE + 1);
                s = CELL_LAND(cell + MAP_SIDE);
                sw = CELL_LAND(cell + MAP_SIDE - 1);
                w = row[x - 1];
                nw = above[x - 1];
                if (y == 0) n = ne = nw = here;
                if (x == 0) nw = w = sw = here;
                if (y == MAP_SIDE - 1) se = s = sw = here;
                if (x == MAP_SIDE - 1) ne = e = se = here;
                CELL_LAND(cell) =
                    (n + ne + e + se + s + sw + w + nw + here) / 9;
                cell++;
            }
        }
    }

    /* Heights to kinds of ground: above level + 4 mountain, from level on
     * rock, up to low dunes, between low and level sand.
     * DEFECT: low is unsigned. The random values are -1, 0, 1 and 2, but
     * -1 counts as the largest number and becomes level - 3: that map
     * gets the most dunes, not the fewest. */
    {
        Word level, low, height, land;
        Tile far *cell;

        level = random_next() & 15;
        level = max(8, level);
        level = min(12, level);
        low = (random_next() & 3) - 1;
        low = min(level - 3, low);
        cell = map_records;
        for (i = 0; i < MAP_TILES; i++) {
            height = CELL_LAND(cell);
            land = LANDSCAPE_SAND;
            if (height > level + 4)
                land = LANDSCAPE_MOUNTAIN;
            else if (height >= level)
                land = LANDSCAPE_ROCK;
            else if (height <= low)
                land = LANDSCAPE_DUNE;
            CELL_LAND(cell) = land;
            cell++;
        }
    }

    /* Spice fields, 0..15 or 32..47: each is 0 to 31 helpings on tiles
     * within 4 tiles of one that can hold spice (the 63 of random_move is
     * in 1/16 tile). */
    {
        int fields;
        int n, field, spots, tile;

        fields = random_next() & 47;
        while (fields) {
            field = tile_pack(random_next() & 63, random_next() & 63);
            if (landscapes[LAND(field)].takes_spice) {
                spots = random_next() & 31;
                for (n = 0; n < spots; n++) {
                    do
                        tile = position_tile(random_move(
                            tile_center(field), random_next() & 63, 1));
                    while (tile >= MAP_TILES || tile < 0);
                    map_spice_add(tile);
                }
                fields--;
            }
        }
    }

    /* Kinds of ground to image numbers. Rock fits to mountain as well, and
     * spice to thick spice, but not the other way round. */
    {
        Tile far *cell;
        int k;
        Word image, here, n, e, s, w;
        Word above[MAP_SIDE], row[MAP_SIDE];

        cell = map_records;
        for (k = 0; k < MAP_SIDE; k++)
            row[k] = CELL_LAND(cell + k);
        for (y = 0; y < MAP_SIDE; y++) {
            memcpy(above, row, sizeof above);
            for (k = 0; k < MAP_SIDE; k++)
                row[k] = CELL_LAND(cell + k);
            for (x = 0; x < MAP_SIDE; x++) {
                here = CELL_LAND(cell);
                n = above[x];
                e = row[x + 1];
                s = CELL_LAND(cell + MAP_SIDE);
                w = row[x - 1];
                if (x == 0) w = here;
                if (y == 0) n = here;
                if (x == MAP_SIDE - 1) e = here;
                if (y == MAP_SIDE - 1) s = here;

                /* the sides where the neighbour fits */
                image = 0;
                if (here == LANDSCAPE_ROCK) {
                    if (n == here || n == LANDSCAPE_MOUNTAIN)
                        image |= EDGE_NORTH;
                    if (e == here || e == LANDSCAPE_MOUNTAIN)
                        image |= EDGE_EAST;
                    if (s == here || s == LANDSCAPE_MOUNTAIN)
                        image |= EDGE_SOUTH;
                    if (w == here || w == LANDSCAPE_MOUNTAIN)
                        image |= EDGE_WEST;
                } else if (here == LANDSCAPE_SPICE) {
                    if (n == here || n == LANDSCAPE_THICK_SPICE)
                        image |= EDGE_NORTH;
                    if (e == here || e == LANDSCAPE_THICK_SPICE)
                        image |= EDGE_EAST;
                    if (s == here || s == LANDSCAPE_THICK_SPICE)
                        image |= EDGE_SOUTH;
                    if (w == here || w == LANDSCAPE_THICK_SPICE)
                        image |= EDGE_WEST;
                } else {
                    if (n == here) image |= EDGE_NORTH;
                    if (e == here) image |= EDGE_EAST;
                    if (s == here) image |= EDGE_SOUTH;
                    if (w == here) image |= EDGE_WEST;
                }

                /* the first image of the kind is added; sand has one only */
                if (here == LANDSCAPE_SAND) image = 0;
                if (here == LANDSCAPE_ROCK) image += ROCK_IMAGES;
                if (here == LANDSCAPE_DUNE) image += DUNE_IMAGES;
                if (here == LANDSCAPE_MOUNTAIN) image += MOUNTAIN_IMAGES;
                if (here == LANDSCAPE_SPICE) image += SPICE_IMAGES;
                if (here == LANDSCAPE_THICK_SPICE) image += THICK_SPICE_IMAGES;
                CELL_LAND(cell) = image;
                cell++;
            }
        }
    }

    /* Image numbers to icons; every tile is covered and belongs to house
     * 0. */
    {
        Word far *images;
        images = ICONS(ICON_GROUP_LANDSCAPE);
        for (i = 0; i < MAP_TILES; i++) {
            map_records[i].ground = images[LAND(i)];
            map_records[i].overlay = fog_image; /* v1.07: same value */
            map_records[i].flags = 0;
            map_records[i].index = 0;
        }
    }
    /* The bare ground, for when something on it goes away. */
    for (i = 0; i < MAP_TILES; i++)
        ground_images[i] = map_records[i].ground;
}

/* [32B7:08AE] Put a helping of spice on a tile while the map is generated.
 * Ground that can hold spice becomes spice. Spice becomes thick spice, and
 * the neighbours of thick spice become spice where they can hold it and
 * are not thick already. A tile with a neighbour that cannot hold spice
 * goes back to thin spice, so thick spice does not border on such ground.
 *
 * ORIGINAL: the neighbours of column 63 to the right are taken from column
 * 0, of the same row or of the next one: tile_pack does not mask x. */
void far map_spice_add(int tile)
{
    int land, dx, dy, spice;
    int near_tile;

    land = LAND(tile);
    switch (land) {
    case LANDSCAPE_SPICE:
        LAND(tile) = LANDSCAPE_THICK_SPICE;
        map_spice_add(tile);
        break;
    case LANDSCAPE_THICK_SPICE:
        for (dy = -1; dy <= 1; dy++) {
            for (dx = -1; dx <= 1; dx++) {
                near_tile = tile_pack(tile_x(tile) + dx, tile_y(tile) + dy);
                if (near_tile >= 0 && near_tile < MAP_TILES) {
                    spice = landscapes[LAND(near_tile)].takes_spice;
                    if (!spice)
                        LAND(tile) = LANDSCAPE_SPICE;
                    else if (LAND(near_tile) != LANDSCAPE_THICK_SPICE)
                        LAND(near_tile) = LANDSCAPE_SPICE;
                }
            }
        }
        break;
    default:
        if (landscapes[land].takes_spice) LAND(tile) = LANDSCAPE_SPICE;
        break;
    }
}

/* [32B7:09CB] The tile number of a place, with x taken modulo 64. */
Word far tile_pack_wrapped(int x, int y)
{
    x &= MAP_SIDE - 1;
    return tile_pack(x, y);
}

/* [32B7:09E5] Fill the table that turns a facing, 256 to the turn, into a
 * direction: rounded to 8 directions in the low four bits and to 16 in the
 * high four. The last half step wraps to direction 0. facing_table is that
 * table; two routines of map.c take it apart. */
static void far initialize_facing_table(Byte far *map)
{
    int i;
    int low, high;

    if (map) {
        for (i = 0; i < 256; i++) {
            low = ((i + 16) & 0xe0) >> 5;
            high = ((i + 8) & 0xf0) >> 4;
            *map++ = (high << 4) | low;
        }
    }
}

/* [32B7:0A33] Load a set of sprite files into a memory slot, one behind the
 * other, and list their sprites.
 *
 *   set   SPRITES_...
 *   slot  the resource slot; every caller gives 7
 *   out   where the pointers go; every caller gives sprites
 *
 * A set is a run of file names, ended by an empty one. A %c in a name is
 * the first letter of the player's house, or of Atreides when none is
 * chosen.
 * v1.07: a name without a point gets the extension of the language. The
 * buttons with words on them are in a file of their own (BTTN, 7 to 11);
 * they were 101 to 104 in SHAPES.SHP. So the sprites 7 to 100 of v1.0 have
 * numbers higher by 5, and all behind 104 higher by 1.
 * Some sprites that carry a colour table of their own are then
 * changed to the colours of the house.
 *
 * ORIGINAL: buffer and size are added as numbers. A carry out of the
 * offset would add 1 to the segment, not 1000h.
 * ORIGINAL: each file is read with a limit of 65000 bytes, whatever the
 * slot still holds. */
void far sprite_files_load(int set, int slot, void far *far *out)
{
    int count;
    long size;
    Text name;
    Text buffer;
    Text file;
    /* clang-format off */
    Text sets[3] = {
        "MOUSE.SHP\0BTTN\0SHAPES.SHP\0UNITS2.SHP\0UNITS1.SHP\0UNITS.SHP\0",
        "MENTAT\0MENSHP%c.SHP\0",
        "MOUSE.SHP\0BTTN\0SHAPES.SHP\0CHOAM\0"
    };
    /* clang-format on */
    int i, house;

    /* Load the files and list their sprites. */
    house = player_house;
    if (house == -1) house = HOUSE_ATREIDES;
    buffer = resource_slot(slot);
    name = sets[set];
    while (*name) {
        file = text_buffer;
        sprintf(file, name, *house_info[house].name);
        if (!strchr(file, '.')) file = language_file_name(file);
        size = resource_read_file(file, buffer, 65000L);
        count = *(int far *)buffer; /* a file starts with its count */
        for (i = 0; i < count; i++)
            *out++ = sprite_select(buffer, i);
        name += strlen(name) + 1;
        buffer = (Text)((long)buffer + (Word)size); /* EXACT: the casts */
    }
    /* The colours of the house: for buttons of the game screen, or for
     * all sprites of the window of the factories. */
    switch (set) {
    case SPRITES_GAME:
        for (i = 7; i <= 11; i++) /* v1.07: BTTN; it was 101 to 104 */
            sprite_colors_remap(sprites[i], remap_house);
        break;
    case SPRITES_FACTORY:
        for (i = 111; i <= 128; i++) /* v1.07: numbers higher by 1 */
            sprite_colors_remap(sprites[i], remap_house);
        break;
    default: break; /* EXACT */
    }
}

/* [32B7:0BA2] Build player_ui_list, the command widgets of the game screen,
 * from their descriptions in widget_descriptors (widgdata.c). A widget
 * without a sprite of its own takes its size from the description. */
static void far initialize_widgets(void)
{
    int i;
    Widget far *widget;

    for (i = 0; widget_descriptors[i].id != -1; i++) {
        widget = widget_create(
            widget_descriptors[i].id, widget_descriptors[i].key,
            widget_descriptors[i].x, widget_descriptors[i].y,
            widget_descriptors[i].image, widget_descriptors[i].text,
            widget_descriptors[i].unused_16);
        if (widget_descriptors[i].image < 0) {
            widget->width = widget_descriptors[i].width;
            widget->height = widget_descriptors[i].height;
        }
        widget->click = widget_descriptors[i].click;
        widget->flags = widget_descriptors[i].flags;
        player_ui_list = ui_list_insert(player_ui_list, widget);
    }
}

/* [DS:1BE7] The icons and the unit scripts are in memory. */
int initialize_icons_loaded = 0;

/* [32B7:0D04] Load into slot 5, one behind the other, the map icons, the
 * list of their groups (stamp_images), the table facing_table and the unit
 * scripts, and note the icons that other files compare tiles with. Does
 * nothing while they are loaded.
 *
 * icon_memory_next and icon_memory_left keep the rest of the slot.
 *
 * ORIGINAL: the first sum of an address and a size is made as numbers, so
 * a carry out of the offset would add 1 to the segment, not 1000h. */
void far initialize_icons(void)
{
    Text buffer;
    long size;

    if (!initialize_icons_loaded) {
        initialize_icons_loaded = 1;
        buffer = resource_slot(SLOT_WORK);
        icon_used = 0; /* v1.07: new */
        icon_load("ICON.ICN", SLOT_WORK, SLOT_WORK);
        icon_memory_next = (Text)((long)buffer + icon_used); /* EXACT */
        icon_memory_left = page_sizes[SLOT_WORK] - icon_used;
        stamp_images = (unsigned far *)icon_memory_next;
        size = resource_read_file("ICON.MAP", stamp_images, icon_memory_left);
        fog_image = ICONS(ICON_GROUP_FOG)[FOG_FULL];
        bloom_image = ICONS(ICON_GROUP_BLOOM)[0];
        slab_image = ICONS(ICON_GROUP_SLAB)[2];
        terrain_image = ICONS(ICON_GROUP_LANDSCAPE)[0];
        wall_image = ICONS(ICON_GROUP_WALL)[0];
        icon_memory_left -= size;
        icon_memory_next += size;
        icon_memory_next = memory_normalize(icon_memory_next);
        facing_table = icon_memory_next;
        icon_memory_left -= 256;
        icon_memory_next += 256;
        initialize_facing_table(facing_table);
        size = script_file_load("UNIT", &unit_script, unit_callbacks,
                                icon_memory_next);
        icon_memory_left -= size;
        icon_memory_next += size;
    }
}

/* [32B7:0EA3] Make the next call of initialize_icons load again, for when
 * something else has been written into slot 5. */
void far initialize_icons_discard(void)
{
    initialize_icons_loaded = 0;
}

/* [32B7:0EAE] Make a widget.
 *
 *   key         the key code that works like a click
 *   image       the number of the sprite of the normal and the selected
 *               state, the next one is for the pressed state; or one of
 *               WIDGET_IMAGE_..., for a widget that is not drawn or is
 *               drawn by a routine
 *   text        its text number, 0 for none
 *   unused_3a  copied to the member of that name
 *   returns     the widget, not in any list yet
 *
 * The size is set only from a sprite; for the other images the caller sets
 * it. A build button with a text takes its key from the first letter of
 * the text. */
Widget far *far widget_create(Word id, Word key, int x, int y, int image,
                              int text, int unused_3a)
{
    Widget far *widget;
    Byte mode;
    void far *normal, far *down;

    /* What all widgets have in common. */
    widget = memory_allocate(sizeof(Widget), MEMORY_CLEAR);
    widget->id = id;
    widget->shortcut = key;
    widget->alternate = key;
    widget->parent = 0;
    widget->selected_ink = 11;
    widget->selected_paper = 12;
    widget->ink = 15;
    widget->paper = 12;
    widget->flags = WIDGET_RIGHT_RELEASE | WIDGET_LEFT_RELEASE |
                    WIDGET_KEEPS_CAPTURE | WIDGET_CLICKS_ONLY |
                    WIDGET_SHOWS_PRESS | WIDGET_0080;
    widget->text = text;
    widget->unused_3a = unused_3a;
    widget->state = 0;
    widget->x = x;
    widget->y = y;

    /* How it is drawn, by the kind of image. */
    switch (image) {
    case WIDGET_IMAGE_NONE:
        mode = WIDGET_DRAW_NONE;
        normal = 0;
        down = 0;
        break;
    case WIDGET_IMAGE_TEXT_BUTTON:
        mode = WIDGET_DRAW_ROUTINE;
        normal = down = ui_text_button_draw;
        break;
    case WIDGET_IMAGE_BUILD_BUTTON:
        mode = WIDGET_DRAW_ROUTINE;
        normal = down = ui_build_draw;
        if (text) {
            if (text_string(text))
                widget->shortcut = ui_shortcut_translate(*text_string(text));
            if (text == STR_CANCEL) widget->alternate = 110; /* Esc */
        }
        break;
    case WIDGET_IMAGE_SELECTION_ICON:
        mode = WIDGET_DRAW_ROUTINE;
        normal = down = ui_selection_icon_draw;
        break;
    default:
        mode = WIDGET_DRAW_SPRITE;
        normal = sprites[image];
        down = sprites[image + 1];
        if (normal) {
            widget->width = sprite_width(normal);
            widget->height = sprite_height(normal);
        }
        break;
    }

    /* The three states. */
    widget->selected = mode;
    widget->pressed = mode;
    widget->normal = mode;
    widget->image[0] = normal; /* EXACT: 2 before 1 */
    widget->image[2] = down;   /* pressed */
    widget->image[1] = normal; /* selected */
    /* shown when selected too; v1.07: number higher by 5 */
    if (image == 25) widget->image[1] = down;
    return widget;
}

/* [32B7:10E2] Fill remap_house, the table that turns the colours 90h..96h,
 * those of house 0, into the colours of the given house; every other
 * colour stays. The colours of a house start 16 behind those of the house
 * before. */
void far remap_house_fill(int house)
{
    int color, low, high;

    for (color = 0; color < 256; color++) {
        remap_house[color] = color;
        high = color / 16;
        low = color % 16;
        if (high == 9 && low <= 6)
            remap_house[color] = (house << 4) + low + 0x90;
    }
}

/* [32B7:1144] Replace values of the unit and structure types by those of an
 * INI file, if the file exists. Each line starts with the name of a type:
 *
 *   [construct]  cost, build time, hit points, sight, campaign, build
 *                priority, target priority, rank in the build list (this
 *                one may be missing); units and structures
 *   [combat]     range, damage, fire delay, speed; units only
 *
 * With debug_mode set all values are also written back into the text in
 * memory; nothing here saves that text to a file.
 *
 * Slot 3 holds the text of the file and, 5000 bytes behind its end so that
 * the text can grow, a work area (line): the list of the names of a section,
 * each ended by 0, or a line to write.
 *
 * DEFECT: a [construct] line is stored even when it has too few numbers.
 * The missing ones keep the values of the line before, or what the stack
 * held on the first line. A [combat] line needs all four. */
static void far profile_load(Text filename)
{
    Text buffer, key;
    /* sight is the range and hitpoints the damage in [combat] */
    int cost, build_time, sight, fire_delay, speed, campaign, sort_rank,
        build_priority, target_priority, hitpoints;
    ObjectType far *object;
    int count;
    Text line;
    char text[122]; /* 120 are used; the length is not proven */
    int n;

    if (!filename) return;
    if (!file_find(filename)) return;
    buffer = resource_slot(SLOT_BACK);
    memset(buffer, 0, 32000);
    resource_read_file(filename, buffer, page_sizes[SLOT_BACK]);
    line = buffer + strlen(buffer) + 5000;

    /* [construct]: the values that units and structures have. */
    key = line;
    *key = 0;
    ini_get("construct", 0, key, key, 2000, buffer);
    while (*key) {
        ini_get("construct", key, text, text, 120, buffer);
        count = sscanf(text, "%d,%d,%d,%d,%d,%d,%d,%d", &cost, &build_time,
                       &hitpoints, &sight, &campaign, &build_priority,
                       &target_priority, &sort_rank);
        /* the type of that name, first among the units */
        object = 0;
        n = scenario_unit(key);
        if (n != -1) object = (ObjectType far *)&unit_types[n];
        if (!object) {
            n = structure_type_by_name(key);
            if (n != -1) object = (ObjectType far *)&structure_types[n];
        }
        if (object) {
            object->cost = cost;
            object->build_time = build_time;
            object->hitpoints = hitpoints;
            object->sight = sight;
            object->campaign = campaign;
            object->build_priority = build_priority;
            object->target_priority = target_priority;
            if (count > 7) object->sort_rank = sort_rank;
        }
        key += strlen(key) + 1;
    }
    /* Write them back: the units, then the structures. */
    if (debug_mode) {
        for (n = 0; n < UNIT_TYPES; n++) {
            ObjectType far *type;
            type = (ObjectType far *)&unit_types[n];
            sprintf(line, "%*s%4d,%4d,%4d,%4d,%4d,%4d,%4d,%4d",
                    15 - strlen(type->name), "", type->cost, type->build_time,
                    type->hitpoints, type->sight, type->campaign,
                    type->build_priority, type->target_priority,
                    type->sort_rank);
            ini_write_string("construct", type->name, line, buffer);
        }
        for (n = 0; n < STRUCTURE_TYPES; n++) {
            ObjectType far *type;
            type = (ObjectType far *)&structure_types[n];
            sprintf(line, "%*s%4d,%4d,%4d,%4d,%4d,%4d,%4d,%4d",
                    15 - strlen(type->name), "", type->cost, type->build_time,
                    type->hitpoints, type->sight, type->campaign,
                    type->build_priority, type->target_priority,
                    type->sort_rank);
            ini_write_string("construct", type->name, line, buffer);
        }
    }

    /* [combat]: the weapon and the speed of units. */
    key = line;
    *key = 0;
    ini_get("combat", 0, key, key, 2000, buffer);
    while (*key) {
        ini_get("combat", key, text, text, 120, buffer);
        ini_trim(text);
        if (sscanf(text, "%d,%d,%d,%d", &sight, &hitpoints, &fire_delay,
                   &speed) >= 4) {
            object = 0; /* EXACT: not used here */
            for (n = 0; n < UNIT_TYPES; n++) {
                if (!stricmp(unit_types[n].name, key)) {
                    unit_types[n].damage = hitpoints;
                    unit_types[n].speed = speed;
                    unit_types[n].fire_delay = fire_delay;
                    unit_types[n].range = sight;
                    break;
                }
            }
        }
        key += strlen(key) + 1;
    }
    if (debug_mode) {
        for (n = 0; n < UNIT_TYPES; n++) {
            UnitType far *type;
            type = &unit_types[n];
            sprintf(line, "%*s%4d,%4d,%4d,%4d", 15 - strlen(type->name), "",
                    type->range, type->damage, type->fire_delay, type->speed);
            ini_write_string("combat", type->name, line, buffer);
        }
    }
}

/* clang-format off */
/* [DS:1BE9] Where Ctrl with a direction key puts the pointer on the game
 * screen: nine points (x, y), clockwise from the top centre of the map
 * view, its middle last. They replace input_jump_points (keyboard.asm). */
int game_jump_points[9][2] = {
    {120, 40}, {240, 40}, {240, 120}, {240, 199}, {120, 199}, {0, 199},
    {0, 120}, {0, 40}, {120, 120}
};

/* The items of the main menu: the numbers of their texts. */
#define PLAY STR_PLAY_A_GAME
#define INTRODUCTION STR_REPLAY_INTRODUCTION
#define QUIT STR_EXIT_GAME
#define LOAD STR_LOAD_A_GAME
#define HALL_OF_FAME STR_HALL_OF_FAME

/* [DS:1C0D] The four forms of the main menu, each ended by 0. Bit 0 of the
 * index: there is a saved game. Bit 1: there is a hall of fame. */
int title_menu_items[4][6] = {
    {PLAY, INTRODUCTION, QUIT},
    {PLAY, INTRODUCTION, LOAD, QUIT},
    {PLAY, INTRODUCTION, QUIT, HALL_OF_FAME},
    {PLAY, INTRODUCTION, LOAD, QUIT, HALL_OF_FAME}
};
/* clang-format on */

/* The screen window of the main menu. */
#define MENU_WINDOW 13

/* [32B7:16A8] Start the game: load everything, run the main menu and enter
 * the first mission or the saved game that was chosen. game_run calls it
 * once and goes on with the game loop when it returns.
 *
 * The first pass of the menu loop plays the introduction and then draws
 * the menu. The empty file ONETIME.DAT, which is made after that, and any
 * saved game allow to skip the introduction (sequence_can_skip).
 *
 * With menu_skip set there is neither introduction, menu nor briefing. The
 * strategic map is shown before the mission only when campaign_level is
 * not 0; it is set to 0 here.
 *
 * ORIGINAL: argc and argv are not used.
 * DEFECT: the first sprites are loaded while no house is chosen, so
 * remap_house has not been filled when sprite_files_load sends the colours
 * of some of them through it. finish_load loads them again.
 * ORIGINAL: item and redraw are set twice, and shown has no effect: it
 * is tested only to set it. */
void far initialize_game(int argc, char far *far *argv)
{
    int loaded, shown, redraw;
    int item, i;

    /* Before any file is loaded: input, clock, campaign, modes. */
    loaded = 0;
    shown = 0;
    item = INTRODUCTION;
    redraw = 1;
    file_set_search_drives(0);
    memcpy(input_jump_points, game_jump_points, sizeof game_jump_points);
    input_flags_remove(0xdee); /* of the low 12 bits 0211h stay */
    clock_ui_enable(1);
    campaign_level = 0;
    scenario_number = 1;
    player_house = -1;
    editor_mode = 0;
    landscapes[LANDSCAPE_SPICE].color = 215;
    landscapes[LANDSCAPE_SPICE].sprite = 53; /* v1.07: was 48 */
    landscapes[LANDSCAPE_THICK_SPICE].color = 216;
    landscapes[LANDSCAPE_THICK_SPICE].sprite = 53;
    ui_mode = UI_MODE_OFF;
    ui_mode_wanted = UI_MODE_OFF;
    window_paging_disable();

    /* Palettes, colour table of the house, and PROFILE.INI. */
    palette_black = memory_allocate(PALETTE_BYTES, MEMORY_CLEAR);
    palette_active = memory_allocate(PALETTE_BYTES, MEMORY_CLEAR);
    remap_house = memory_allocate(256, 0);
    audio_voice_capacity = VOICE_SIZE_SILENT;
    audio_voice_buffer =
        memory_allocate(audio_voice_capacity, MEMORY_ALIGNED);
    profile_load("PROFILE.INI");
    memory_release(audio_voice_buffer);
    audio_voice_buffer = 0;
    resource_read_file("IBM.PAL", graphics_palette, PALETTE_BYTES);
    memory_copy(graphics_palette, palette_active, PALETTE_BYTES);
    page_clear(PAGE_SCREEN);

    /* The BIOS service for a block of colour registers: all 256 from
     * palette_active. */
    /* clang-format off */
    asm {
        push es
        les dx,dword ptr palette_active
        mov cx,256
        xor bx,bx
        mov al,12h
        mov ah,10h
        int 10h
        pop es
    }
    /* clang-format on */
    palette_set(palette_active);
    palette_set(palette_black);

    /* The tables that make a colour darker (towards colour 12) or lighter
     * (towards colour 15) by about a third, 85 of 256. The three colours
     * that palette_animate changes are left alone. */
    remap_dark = memory_allocate(256, 0);
    remap_light = memory_allocate(256, 0);
    remap_generate(palette_active, remap_dark, 12, 85);
    remap_generate(palette_active, remap_light, 15, 85);
    remap_dark[255] = 255;
    remap_dark[223] = 223;
    remap_dark[239] = 239;
    remap_light[255] = 255;
    remap_light[223] = 223;
    remap_light[239] = 239;

    /* Texts, fonts, scripts, sprites, mouse pointer, side panel. */
    sprite_scratch_block =
        memory_allocate(1500, MEMORY_CLEAR | MEMORY_ALIGNED);
    sprite_scratch_set(sprite_scratch_block, 1500);
    message_text = resource_load(language_file_name("MESSAGE"), 0);
    text_font1 = font_load("new6p.fnt");
    text_font2 = font_default;
    /* v1.07: TEAM before BUILD; the order has no effect. */
    script_file_load("TEAM", &team_script, team_callbacks, 0);
    script_file_load("BUILD", &build_script, structure_callbacks, 0);
    if (player_house != -1) remap_house_fill(player_house);
    sprite_files_load(SPRITES_GAME, SLOT_SPRITES, sprites);
    cursor_shape = 0;
    mouse_sprite_update(0, 0, sprites[0]);
    while (mouse_hide_depth > 1)
        mouse_show();
    initialize_widgets();
    /* v1.07: the options are read here, before the menu, not behind it. */
    menu_read_options();

    /* Divide slot 9 between the map, the four pools, the image stamps and
     * the explosions. Nothing reads the number at its start. */
    {
        Text buffer;

        buffer = resource_slot(SLOT_GAME);
        resource_slot_clear(SLOT_GAME);
        *(long far *)buffer = 0x12345678L;
        buffer += 4;
        buffer = memory_normalize(buffer);
        map_records = (Tile far *)buffer;
        buffer += MAP_TILES * sizeof(Tile);
        buffer = memory_normalize(buffer);
        buffer += unit_pool_initialize(buffer);
        buffer = memory_normalize(buffer);
        buffer += team_pool_initialize(buffer);
        buffer = memory_normalize(buffer);
        buffer += house_pool_initialize(buffer);
        buffer = memory_normalize(buffer);
        buffer += structure_pool_initialize(buffer);
        buffer += sizeof(Structure); /* one record is left free */
        buffer = memory_normalize(buffer);
        image_stamp_records = (Stamp far *)buffer;
        buffer += STAMP_POOL * sizeof(Stamp);
        buffer = memory_normalize(buffer);
        effect_records = (Explosion far *)buffer;
        buffer += EXPLOSION_POOL * sizeof(Explosion);
    }

    /* The main menu. */
    item = INTRODUCTION;
    redraw = 1;
    mouse_show();
    if (!menu_skip) {
        Word width;
        int saves, fame, menu, kind;
        Text labels[6];

        menu = 1;
        saves = file_find("_save000.dat");
        fame = file_find("SAVEFAME.DAT");
        kind = ((fame != 0) << 1) | (saves != 0);
        if (saves || file_find("ONETIME.DAT")) sequence_can_skip = 1;
        do {
            /* Do what was chosen. */
            switch (item) {
            case PLAY: break; /* EXACT: the case and its break */
            case INTRODUCTION:
                /* a larger voice buffer while the introduction runs */
                audio_sequence_select(MUSIC_NONE);
                memory_release(audio_voice_buffer);
                if (driver_selected_sample)
                    audio_voice_capacity = VOICE_SIZE_INTRO;
                else
                    audio_voice_capacity = VOICE_SIZE_SILENT;
                audio_voice_buffer =
                    memory_allocate(audio_voice_capacity, MEMORY_ALIGNED);
                mouse_hide();
                driver_fade_b();
                intro();
                audio_voice_request(VOICE_SILENCE);
                resource_read_file("IBM.PAL", graphics_palette, PALETTE_BYTES);
                memory_copy(graphics_palette, palette_active, PALETTE_BYTES);
                if (!sequence_can_skip) {
                    int file;
                    file = file_open("ONETIME.DAT", FILE_WRITE);
                    file_close(file);
                    sequence_can_skip = 1;
                }
                /* the game's buffer, texts and sprites again */
                audio_sequence_select(MUSIC_NONE);
                memory_release(audio_voice_buffer);
                text_resource_load("DUNE");
                if (driver_selected_sample)
                    audio_voice_capacity = VOICE_SIZE_GAME;
                else
                    audio_voice_capacity = VOICE_SIZE_SILENT;
                audio_voice_buffer =
                    memory_allocate(audio_voice_capacity, MEMORY_ALIGNED);
                mouse_show();
                sprite_files_load(SPRITES_GAME, SLOT_SPRITES, sprites);
                audio_sequence_select(MUSIC_MENU);
                redraw = 1;
                break;
            case QUIT:
                game_cleanup();
                exit(0);
                break; /* EXACT */
            case LOAD:
                mouse_hide();
                palette_fade(palette_black, 30); /* v1.07: was 15 */
                page_clear(PAGE_SCREEN);
                mouse_show();
                palette_set(palette_active);
                if (menu_file_list(0)) {
                    loaded = 1;
                    /* v1.07: a request to start a mission is kept. */
                    if (scenario_request != SCENARIO_REQUEST_START) {
                        scenario_request = SCENARIO_REQUEST_NONE;
                        sprite_files_load(SPRITES_GAME, SLOT_SPRITES, sprites);
                    }
                    menu = 0;
                } else {
                    palette_set(palette_black);
                    redraw = 1;
                }
                break;
            case HALL_OF_FAME:
                fame_open(-1); /* only show it; it may be deleted there */
                palette_set(palette_black);
                fame = file_find("SAVEFAME.DAT");
                kind = ((fame != 0) << 1) | (saves != 0);
                redraw = 1;
                break;
            default: break; /* EXACT */
            }

            /* Draw the menu. */
            if (redraw) {
                /* The labels, and their number: the place of the first 0. */
                menu_lists[0].rows = 0;
                for (i = 0; i < 6; i++) {
                    labels[i] = 0;
                    if (title_menu_items[kind][i])
                        labels[i] = text_string(title_menu_items[kind][i]);
                    else if (!menu_lists[0].rows)
                        menu_lists[0].rows = i;
                }

                /* Fit the window to the widest label and the number of
                 * rows, about the middle of the screen and line 160. A
                 * null text only selects the font. */
                text_format_draw(0, 0, 0, 0, 0,
                                 TEXT_FONT_DEFAULT | TEXT_SHADOW);
                width = 0;
                for (item = 0; item < menu_lists[0].rows; item++)
                    if (string_width(labels[item]) > width)
                        width = string_width(labels[item]);
                width += 7;
                menu_lists[0].columns = width >> 3;
                screen_windows[MENU_WINDOW].width = menu_lists[0].columns + 2;
                screen_windows[MENU_WINDOW].x = 19 - (width >> 4);
                item = menu_lists[0].rows;
                screen_windows[MENU_WINDOW].y =
                    160 - (Word)(font_height * item) / 2;
                screen_windows[MENU_WINDOW].height = font_height * item + 11;

                /* Compose the picture on the back page, whose memory is slot
                 * 3, and show it. */
                /* v1.07: a picture for each language. */
                picture_load(language_file_name("TITLE"), SLOT_BACK, SLOT_BACK,
                             0, 1);
                mouse_hide();
                page_clear(PAGE_SCREEN);
                page_copy_rect(0, 0, 0, 0, 40, 200, PAGE_BACK, PAGE_SCREEN);
                palette_fade(palette_active, 30); /* v1.07: was 15 */
                if (!shown) shown = 1;
                /* ORIGINAL: the text has no place for the last argument. */
                text_format_draw("V1.07", 319, 192, 133, 0,
                                 TEXT_RIGHT | TEXT_FONT_SMALL | TEXT_OUTLINE,
                                 0x39);
                text_format_draw(0, 0, 0, 0, 0,
                                 TEXT_FONT_DEFAULT | TEXT_SHADOW);
                window_select(MENU_WINDOW);
                window_draw(MENU_WINDOW, 2, 1);
                menu_draw(0, labels, 0xffff, 0, 0);
                mouse_show();
                redraw = 0;
            }
            /* Take a choice. */
            if (!menu) break; /* a game was loaded */
            item = menu_poll(0, labels, 0, 0xff, 0);
            if (item != -1) item = title_menu_items[kind][item];
            palette_animate();
        } while (item != PLAY);
    } else {
        /* no menu: only the voice buffer and the texts */
        audio_sequence_select(MUSIC_NONE);
        memory_release(audio_voice_buffer);
        text_resource_load("DUNE");
        if (driver_selected_sample)
            audio_voice_capacity = VOICE_SIZE_GAME;
        else
            audio_voice_capacity = VOICE_SIZE_SILENT;
        audio_voice_buffer =
            memory_allocate(audio_voice_capacity, MEMORY_ALIGNED);
    }

    /* Clear the current window; without a loaded game, choose a house and
     * start the first mission. */
    mouse_hide();
    sequence_can_skip = 0;
    rectangle_fill(window_x << 3, window_y, (window_x + window_width) << 3,
                   window_y + window_height, 12);
    if (!loaded) audio_effect_control(HOUSE_MERCENARY);
    if (!loaded) {
        palette_fade(palette_black, 15);
        page_clear(PAGE_SCREEN);
    }
    input_queue_reset();
    if (recording_startup_mode)
        recording_control(recording_startup_mode, "DUNE.LOG");
    if (!loaded) {
        if (player_house == -1) {
            mouse_show();
            player_house = HOUSE_MERCENARY; /* for house_choose, which loads
                                             * the mentat sprites of it */
            player_house = house_choose();
            mouse_hide();
        }
        initialize_icons();
        remap_house_fill(player_house);
        audio_effect_control(player_house);
        mouse_show();
        /* EXACT: the same test in both branches */
        if (menu_skip) {
            if (campaign_level)
                scenario_number = region_map_show(campaign_level, 1);
            mission_start(player_house, scenario_number);
        } else {
            if (campaign_level)
                scenario_number = region_map_show(campaign_level, 1);
            mission_start_brief(player_house, scenario_number);
        }
        mouse_hide();
        ui_state_transition(editor_mode ? UI_MODE_EDITOR : UI_MODE_IDLE);
    }
    palette_set(palette_active);
}

/* [32B7:224D] Load the script file NAME.EMC.
 *
 *   name       without the extension
 *   functions  the routines the scripts call by number
 *   storage    where the program goes; null allocates memory for it
 *   returns    the bytes used in storage */
Word far script_file_load(Text name, ScriptImage far *image,
                          ScriptCallback far *functions, Text storage)
{
    sprintf(text_buffer, "%s.EMC", name);
    return script_resource_load(text_buffer, image, functions, storage);
}
