/* The map services: marking tiles for the painter, what stands on a
 * tile and what ground it is, uncovering the map for the player, spice,
 * the radar screen, the view, and places for arrivals.
 *
 * Overlay, stub segment 32CC (directory row 198), 0000..1BA6. One
 * original source file; the names are assigned, not historical. The
 * addresses are offsets inside the overlay.
 *
 * Main data
 *   map_records    the map: a Tile (map.h) for each of 64 by 64 tiles
 *   ground_images  the ground image of each tile without what stands
 *                  on it, with GROUND_CHANGED in the top bit
 *   tile_dirty     one bit for each tile: units and explosions on it
 *                  are drawn again and it is copied to the screen
 *   tile_repaint   one bit for each tile: its ground is drawn again
 *   stamp_images   the file ICON.MAP: groups of image numbers
 *   map_bounds     the part of the map that the scenario uses, by
 *                  scenario.map_scale
 *   view_origin    the tile in the upper left corner of the view
 *
 * How the routines relate
 *   painting   Unit_Mark (a unit) and Mark_Area (an explosion) find the
 *              tiles that are covered with map_area, which calls a
 *              handler for each one. The handler calls Refresh_Cell,
 *              which sets the bits of the tile. map_render (mapview.c)
 *              paints what the bits ask for and clears them.
 *   fog        Sight_From uncovers a circle with Map_Cell, which
 *              renews the fog images through map_fog_edge.
 *   spice      Spice_Bloom calls Create_Spice for a field of spice;
 *              that one, like the harvester and the explosions, calls
 *              Spice_Adjust for one tile, which renews the images
 *              around it through spice_edge.
 *   looking    Cell_Object, Cell_Unit and Cell_Building give what
 *              stands on a tile, Terrain_Type its kind of ground,
 *              Is_Mapped whether it is free of fog, In_Radar whether
 *              the scenario uses it, In_View and In_Tactical whether
 *              it is in the view.
 *
 * Build: bcc -ml, through the assembler because of the asm statements.
 * EXACT: no public routine may get another name. The assembler orders
 * the public names by a value computed from their letters, and the
 * entries of the overlay are numbered in that order.
 * EXACT: several routines copy an argument to a register variable. Where
 * the copy is marked, an argument that is declared register itself gives
 * other bytes. */
#pragma inline
#include "dune2.h"
#include "g_data.h"
#include "g_flow.h"
#include "g_units.h"
#include "g_struct.h"
#include "g_houses.h"
#include "g_tiles.h"
#include "g_view.h"
#include "g_scenes.h"
#include "g_sounds.h"
#include "e_data.h"
#include "e_video.h"
#include "e_input.h"
#include "e_time.h"

/* What map_area calls for each tile: the object it works for and the
 * tile. */
typedef void(far *TileVisit)(void far *context, int tile);

/* The length of ICON_GROUP_WALL: wall_image, which is the overlay of a
 * destroyed wall, and behind it the 74 images of a wall that stands. */
#define WALL_IMAGES 75

/* Sizes of areas for map_area, in 1/16 tile. Above 32 it takes the wide
 * area of 5 by 5 tiles. */
enum { EXPLOSION_SIZE = 24, LARGE_SIZE = 33 };

/* A set of neighbors, a bit for each: 1 north, 2 east, 4 south, 8
 * west. */
#define ALL_SIDES 15

/* What Toggle_Radar has to do. */
enum { RADAR_STAYS, RADAR_ON, RADAR_OFF };


/* The sample points of a square area: AREA_POINTS[n + 1] is the row n of
 * area_offsets (offsets.c), for a side of n + 1 sixteenths of a tile. The
 * table is reached through unit_wobble_offsets, which lies in front of it
 * in the same segment and is as long as one row.
 * EXACT: area_offsets itself gives other bytes. */
#define AREA_POINTS ((Position far(*)[8])unit_wobble_offsets)

/* The part of the map that the scenario uses. */
#define BOUNDS map_bounds[scenario.map_scale]
/* The image number of entry i of a group. */
#define ICON(group, i) ((stamp_images + stamp_images[group])[i])

static void far map_area(int extent, Position position, void far *context,
                         TileVisit visit);
static void far spice_edge(int tile);
static void far map_fog_edge(int tile);

/* The initialized data of this file, DS:1ECE..1FEB, stands in front of the
 * routines that use it; the file name of the radar comes last. */

/* [DS:1ECE] The eight neighbors, clockwise from north, then the tile. */
/* clang-format off */
int tile_neighbors[9] = {
    -MAP_SIDE, -MAP_SIDE + 1, 1, MAP_SIDE + 1,
    MAP_SIDE, MAP_SIDE - 1, -1, -MAP_SIDE - 1,
    0
};
/* clang-format on */

/* [32CC:0000] Mark a tile for the painter.
 *
 *   mode   1, 2 and 3 set the bit of the tile in tile_dirty; 0 (and any
 *          other value) has the ground drawn again: it sets the bit of
 *          the tile in tile_repaint and those of the tile and its eight
 *          neighbors in tile_dirty
 *   force  0 leaves a tile outside the view alone
 *
 * Mode 0 does nothing when the bit in tile_repaint is set already. When
 * one of the nine tiles belongs to the selected area, the frame of the
 * selection is drawn again too. Beyond the left or right edge of the map
 * the neighbor is a tile of the row above or below, and the tile numbers
 * wrap from the last row to the first. */
void far Refresh_Cell(int index, int mode, int force)
{
    if (!force && !In_View(index)) return;
    switch (mode) {
    default:
    case 0:
        if (!(tile_repaint[index >> 3] & (1 << (index & 7)))) {
            ++tile_updates;
            /* For each offset of tile_neighbors: BX is the byte and
             * DL the bit of that tile. The tile itself comes last, so
             * after the loop BX and AL are those of the tile. */
            /* clang-format off */
            asm {
                push si
                mov si, offset tile_neighbors
                mov cx, 9
            }
        neighbor:
            asm {
                push cx
                lodsw
                add ax, index
                and ax, 0fffh
                mov bx, ax
                mov cl, 3
                shr bx, cl
                mov cl, al
                and cl, 7
                mov dx, 1
                shl dx, cl
                mov ax, dx
                or byte ptr tile_dirty[bx], dl
                and dl, byte ptr tile_selected[bx]
                or selection_frame_redraw, dx
                pop cx
                loop neighbor
                or byte ptr tile_repaint[bx], al
                pop si
            }
            /* clang-format on */
        }
        break;
    case 1:
    case 2:
    case 3: tile_dirty[index >> 3] |= 1 << (index & 7); break;
    }
}

/* [DS:1EE0] One tile further in each of the eight directions, clockwise
 * from north, in position units: x, then y. */
int adjacent_x[8] = {0, 256, 256, 256, 0, -256, -256, -256};
int adjacent_y[8] = {-256, -256, 0, 256, 256, 256, 0, -256};

/* [32CC:00A5] The position one tile further.
 *
 *   heading  0..255, rounded to one of the eight directions
 *   returns  the new position, or the old one when a coordinate would be
 *            above MAP_EDGE
 *
 * ORIGINAL: MAP_EDGE itself is accepted although it is off the map. */
Position far Get_Adjacent_Coord(Position position, unsigned heading)
{
    unsigned y;
    register unsigned toward = heading; /* EXACT */
    register unsigned x;

    x = position_x(position);
    y = position_y(position);
    toward = Facing_To_8(toward);
    /* EXACT: += gives other bytes. */
    x = x + adjacent_x[toward];
    y = y + adjacent_y[toward];
    if (x > MAP_EDGE || y > MAP_EDGE) return position;
    return position_make(x, y);
}

/* [DS:1F00] What map_area calls for each tile, by mode: MARK_CLEAR,
 * MARK_ENTER, MARK_REDRAW. For aircraft and shots, for units on the
 * ground (DS:1F0C) and for explosions (DS:1F18). */
TileVisit unit_visits[3] = {Map_Flyer_Off_Handler, Map_Flyer_Down_Handler,
                            Map_Flyer_Refresh_Handler};
TileVisit ground_visits[3] = {(TileVisit)Map_Ground_Clear_Handler,
                              (TileVisit)Map_Ground_Enter_Handler,
                              Map_Ground_Redraw_Handler};
TileVisit effect_visits[3] = {Map_Anim_Pickup_Handler, Map_Anim_Down_Handler,
                              Map_Anim_Redraw_Handler};

/* [32CC:011A] Mark the area of a unit of MOVEMENT_AIR. Such a unit is not
 * entered in the map.
 *
 *   mode  MARK_CLEAR, MARK_ENTER or MARK_REDRAW */
static void far map_unit_area(register int mode, Unit far *unit)
{
    if (!unit) return;
    if (mode) {
        unit->flags |= UNIT_FLAG_REDRAW;
        ++map_air_updates;
    }
    map_area(unit_types[unit->type].area_size, unit->position, unit,
             unit_visits[mode]);
}

/* [32CC:017F] MARK_CLEAR for an aircraft: the ground is drawn again. */
void far Map_Flyer_Off_Handler(void far *context, int tile)
{
    Refresh_Cell(tile, 0, 0);
}

/* [32CC:0194] MARK_ENTER for an aircraft. */
void far Map_Flyer_Down_Handler(void far *context, int tile)
{
    Refresh_Cell(tile, 3, 0);
}

/* [32CC:01AA] MARK_REDRAW for an aircraft: the ground is drawn again. */
void far Map_Flyer_Refresh_Handler(void far *context, int tile)
{
    Refresh_Cell(tile, 0, 0);
}

/* [32CC:01BF] Mark the area of a unit, and enter it in the map or take it
 * out.
 *
 *   mode  MARK_CLEAR   the unit leaves its place
 *         MARK_ENTER   it has come to its place
 *         MARK_REDRAW  it looks different
 *
 * A unit that is off the map or not in use is passed over. Aircraft and
 * shots go to map_unit_area. For the others:
 * - The player's house sees the unit when it is the player's own or its
 *   tile is uncovered; otherwise it is marked as seen by no house.
 * - With MARK_ENTER a unit on the player's side, except a sandworm,
 *   uncovers the tiles around it when its own tile is not free of fog;
 *   and the tile gets the number of the unit when nothing stands on it.
 * - The area is the area_size of the type plus 3. It is the wide one for
 *   a unit that smokes or has UNIT_FLAG_LARGE and for a harvester at
 *   work. A sandworm marks its last two positions as well. */
void far Unit_Mark(register int mode, Unit far *unit)
{
    Object far *other;
    int size;
    Position position;
    int tile;

    if (!unit) return;
    if (unit->flags & OBJECT_OFF_MAP) return;
    if (!(unit->flags & OBJECT_USED)) return;
    if (unit_types[unit->type].movement == MOVEMENT_AIR) {
        map_unit_area(mode, unit);
        return;
    }
    position = unit->position;
    tile = position_tile(position);
    /* EXACT: the tile is computed a second time. */
    if ((map_records[position_tile(unit->position)].flags & TILE_UNVEILED) ||
        unit->owner == player_house)
        visibility_add(unit, player_house);
    else
        visibility_clear(unit, player_house);
    if (mode == MARK_ENTER) {
        if (allied(unit_house(unit), player_house) && !Is_Mapped(tile) &&
            unit->type != UNIT_SANDWORM)
            Sight_From(unit->position, 1);
        other = Cell_Object(tile); /* EXACT: through a local */
        if (!other) {
            map_records[tile].index = unit->index + 1;
            map_records[tile].flags |= TILE_UNIT;
        }
    }
    if (mode) {
        unit->flags |= UNIT_FLAG_REDRAW;
        ++map_ground_updates;
    }
    size = unit_types[unit->type].area_size;
    size += 3; /* EXACT: two statements */
    if ((unit->flags & (UNIT_FLAG_SMOKING | UNIT_FLAG_LARGE)) ||
        (unit->type == UNIT_HARVESTER && unit->action == ACTION_HARVEST))
        size = LARGE_SIZE;
    map_area(size, position, unit, ground_visits[mode]);
    if (unit->type == UNIT_SANDWORM) {
        map_area(size, unit->trail[0], unit, ground_visits[mode]);
        map_area(size, unit->trail[1], unit, ground_visits[mode]);
    }
}

/* [32CC:0408] MARK_CLEAR for a unit on the ground: take it out of the
 * map and have the tile drawn again. The tile that the unit is moving to
 * stays its own, unless the unit has UNIT_FLAG_LARGE. */
void far Map_Ground_Clear_Handler(Unit far *unit, register int tile)
{
    if ((map_records[tile].flags & TILE_UNIT) && Cell_Unit(tile) == unit &&
        (position_tile(unit->destination) != tile ||
         (unit->flags & UNIT_FLAG_LARGE))) {
        map_records[tile].index = 0;
        map_records[tile].flags &= ~TILE_UNIT;
    }
    minimap_queue_add(tile);
    Refresh_Cell(tile, 0, 0);
}

/* [32CC:048E] MARK_ENTER for a unit on the ground: uncover the tile, when
 * the house of the unit is the player's, and mark it. */
void far Map_Ground_Enter_Handler(Unit far *unit, register int tile)
{
    Map_Cell(tile, unit_house(unit));
    minimap_queue_add(tile);
    Refresh_Cell(tile, 1, 0);
}

/* [32CC:04C4] MARK_REDRAW for a unit on the ground. */
void far Map_Ground_Redraw_Handler(void far *context, int tile)
{
    Refresh_Cell(tile, 0, 0);
}

/* [32CC:04D9] Mark the area of an explosion.
 *
 *   mode  MARK_CLEAR, MARK_ENTER or MARK_REDRAW; the last two set the
 *         dirty member, and MARK_ENTER does nothing when it is set
 *         already */
void far Mark_Area(register int mode, Explosion far *effect)
{
    if (!effect) return;
    if (mode == MARK_ENTER && effect->dirty) return;
    effect->dirty = mode != 0;
    map_area(EXPLOSION_SIZE, effect->position, effect, effect_visits[mode]);
}

/* [32CC:053B] MARK_CLEAR for an explosion: the ground is drawn again. */
void far Map_Anim_Pickup_Handler(void far *context, int tile)
{
    Refresh_Cell(tile, 0, 0);
}

/* [32CC:0550] MARK_ENTER for an explosion. */
void far Map_Anim_Down_Handler(void far *context, int tile)
{
    Refresh_Cell(tile, 3, 0);
}

/* [32CC:0566] MARK_REDRAW for an explosion: the ground is drawn again. */
void far Map_Anim_Redraw_Handler(void far *context, int tile)
{
    Refresh_Cell(tile, 0, 0);
}

/* [32CC:057B] Call a handler for each tile that a square area touches,
 * and set the bit of the tile in tile_dirty first.
 *
 *   extent    side of the square in 1/16 tile; 0 does nothing
 *   position  its center; 0 does nothing
 *   context   passed on to the handler
 *
 * Above 32 the area is the 5 by 5 tiles around the center. Up to 32 it is
 * at least one tile wide and is tested at up to nine points: the upper
 * left corner and up to eight points of area_offsets, where a 0 ends a
 * shorter list. A tile is passed over when it is the same as the one
 * before.
 *
 * ORIGINAL: the wide area computes a radius from the extent and then
 * takes 2 all the same. The test against 32 behind it is never true.
 * ORIGINAL: in a small area tile 0 is passed over as the first tile. */
static void far map_area(int extent, Position position, void far *context,
                         TileVisit visit)
{
    int tile, previous;
    Position point;
    int i;
    Position far *sample;
    Position delta;
    int dy, x, y;
    register int size = extent; /* EXACT */
    register int dx;

    if (!size || !position) return;
    --size;
    if (size > 31) {
        /* the wide area: 5 by 5 tiles */
        x = position_tile_x(position);
        y = position_tile_y(position);
        size /= 16;
        size = (size + 1) & 0xfe;
        size = 2;
        for (dy = -size; dy <= size; ++dy) {
            for (dx = -size; dx <= size; ++dx) {
                if (x + dx >= 0 && x + dx < MAP_SIDE &&
                    y + dy >= 0 && y + dy < MAP_SIDE) {
                    /* EXACT: dx in front of x. */
                    tile = tile_pack(dx + x, dy + y);
                    tile_dirty[tile >> 3] |= 1 << (tile & 7);
                    ++tile_updates;
                    visit(context, tile);
                }
            }
        }
        return;
    }
    /* the small area: the tiles under its sample points
     * EXACT: an if in place of each of these gives other bytes. */
    size = size > 32 ? 32 : size;
    size = size < 15 ? 15 : size;
    position -= tile_half_span[size];
    sample = AREA_POINTS[size + 1];
    delta = 0;
    previous = 0;
    for (i = 0; i < 9; ++i) {
        point = position_add(position, delta);
        if (position_on_map(point)) {
            tile = position_tile(point);
            if (tile != previous) {
                tile_dirty[tile >> 3] |= 1 << (tile & 7);
                ++tile_updates;
                visit(context, tile);
                previous = tile;
            }
        }
        delta = *sample++;
        if (!delta) break;
    }
}

/* [DS:1F24] The kind of ground of each image of ICON_GROUP_LANDSCAPE. After
 * the first image there are 16 for each kind, by the set of neighbors
 * that are of the kind too; the last one has all four. The two entries at
 * the end stand for the images of the spice bloom, which follow in
 * ICON.MAP; Terrain_Type finds a bloom before it reads the table. */
/* clang-format off */
#define FIVE(kind) kind, kind, kind, kind, kind
#define FIFTEEN(kind) FIVE(kind), FIVE(kind), FIVE(kind)
int terrain_types[83] = {
    LANDSCAPE_SAND,
    LANDSCAPE_PARTIAL_ROCK, LANDSCAPE_PARTIAL_ROCK, LANDSCAPE_PARTIAL_ROCK,
    LANDSCAPE_MOSTLY_ROCK, LANDSCAPE_PARTIAL_ROCK,
    FIVE(LANDSCAPE_MOSTLY_ROCK), FIVE(LANDSCAPE_MOSTLY_ROCK),
    LANDSCAPE_ROCK,
    FIFTEEN(LANDSCAPE_PARTIAL_DUNE), LANDSCAPE_DUNE,
    FIFTEEN(LANDSCAPE_PARTIAL_MOUNTAIN), LANDSCAPE_MOUNTAIN,
    FIFTEEN(LANDSCAPE_SPICE), LANDSCAPE_SPICE,
    FIFTEEN(LANDSCAPE_THICK_SPICE), LANDSCAPE_THICK_SPICE,
    LANDSCAPE_SAND, LANDSCAPE_SAND
};
/* clang-format on */

/* [32CC:0750] The kind of ground of a tile, LANDSCAPE_... (map.h). The
 * images of slabs, spice blooms and walls are tested first, then the
 * overlay of a destroyed wall, then whether a structure stands there. An
 * image outside the group of the ground counts as LANDSCAPE_ROCK.
 *
 * ORIGINAL: the tile number is not checked. */
int far Terrain_Type(register int tile)
{
    register int ground;

    ground = map_records[tile].ground;
    if (ground == slab_image) return LANDSCAPE_SLAB;
    if (ground == bloom_image || ground == bloom_image + 1)
        return LANDSCAPE_BLOOM;
    /* EXACT: each cast to unsigned is needed. */
    if (ground > (unsigned)wall_image &&
        ground < (unsigned)wall_image + WALL_IMAGES)
        return LANDSCAPE_WALL;
    if (map_records[tile].overlay == wall_image)
        return LANDSCAPE_DESTROYED_WALL;
    if (Cell_Building(tile)) return LANDSCAPE_STRUCTURE;
    ground -= (unsigned)terrain_image;
    if (ground < 0 || ground > 82) return LANDSCAPE_ROCK;
    return terrain_types[ground];
}

/* [32CC:07F4] Uncover the map for the player around a position.
 *
 *   radius  in tiles, by the approximate distance of tile.c from tile to
 *           tile; where the position lies inside its tile does not count */
void far Sight_From(Position position, int radius)
{
    int center, tile, x, y;
    Position point;
    register int dx, dy;

    center = position_tile(position);
    /* v1.07: nothing around a place outside the part of the map that the
     * scenario uses. In v1.0 the reinforcements that wait off the map, at
     * POSITION_NONE, uncovered its lower right corner when a mission
     * began. */
    if (!In_Radar(center)) return;
    x = tile_x(center);
    y = tile_y(center);
    position = position_swap_bytes(x, y);
    for (dy = -radius; dy <= radius; ++dy) {
        for (dx = -radius; dx <= radius; ++dx) {
            if (x + dx >= 0 && x + dx < MAP_SIDE &&
                y + dy >= 0 && y + dy < MAP_SIDE) {
                tile = tile_pack(x + dx, y + dy);
                point = position_swap_bytes(x + dx, y + dy);
                if (position_tile_distance(position, point) <= radius)
                    Map_Cell(tile, player_house);
            }
        }
    }
}

/* [32CC:08D7] Look for spice around a tile.
 *
 *   radius   in tiles
 *   house    not used
 *   returns  a tile, or 0 when no spice counts
 *
 * A tile counts when it is in the part of the map that the scenario uses
 * and has neither a structure nor a unit on it. Thick spice 4 or more
 * tiles away does not count at all; nearer than that it goes before
 * other spice. Of the same kind the nearest tile wins, and the last one
 * of those at the same distance.
 *
 * DEFECT: the walk covers a square, whose corners are farther away than
 * the range. Spice that is not thick is still taken at range + 1; when
 * all there is lies too far away, the center comes back.
 * ORIGINAL: the test with In_Radar is always passed now. */
int far Search_For_Spice(register int center, register int radius, int house)
{
    int x, y, regular, dense;
    int nearest = radius + 1;
    int rich = radius + 1;
    int found;
    int left, right, top, bottom;
    int terrain;
    int tile;
    Unit far *unit;
    int distance;

    regular = center;
    dense = center;
    found = 0;
    /* v1.07: the walk stays inside the part of the map that the scenario
     * uses. In v1.0 it went through the whole square and read tiles off
     * the map too. */
    left = tile_x(center) - radius;
    right = tile_x(center) + radius;
    top = tile_y(center) - radius;
    bottom = tile_y(center) + radius;
    left = MAXIMUM(left, BOUNDS.x);
    right = MINIMUM(right, BOUNDS.x + BOUNDS.width - 1);
    top = MAXIMUM(top, BOUNDS.y);
    bottom = MINIMUM(bottom, BOUNDS.y + BOUNDS.height - 1);
    for (y = top; y <= bottom; y++) {
        for (x = left; x <= right; x++) {
            tile = x + (y << 6);
            terrain = Terrain_Type(tile);
            if (In_Radar(tile) && /* EXACT: the cast in the next line */
                (unsigned char)(map_records[tile].flags &
                                TILE_STRUCTURE) == 0) {
                unit = Cell_Unit(tile); /* EXACT: through a local */
                if (unit) continue;
                distance = tile_distance(tile, center);
                if (terrain == LANDSCAPE_THICK_SPICE && distance < 4) {
                    found = 1;
                    if (distance <= rich) {
                        rich = distance;
                        dense = tile;
                    }
                }
                if (terrain == LANDSCAPE_SPICE) {
                    found = 1;
                    if (distance <= nearest) {
                        nearest = distance;
                        regular = tile;
                    }
                }
            }
        }
    }
    /* Thick spice goes before other spice. */
    if (found) {
        if (rich <= radius) return dense;
        return regular;
    }
    return 0;
}

/* [DS:1FCA] The neighbors that decide the image of a tile with spice:
 * north, east, south, west. */
int spice_neighbors[4] = {-MAP_SIDE, 1, MAP_SIDE, -1};

/* [32CC:09E3] Add spice to a tile or take spice away, one step at a time,
 * and renew the images of the tile and its four neighbors.
 *
 *   amount  above 0: sand and dunes get spice (but not the edge of the
 *                    dunes, LANDSCAPE_PARTIAL_DUNE), spice becomes thick
 *           below 0: thick spice becomes spice, spice becomes sand
 *           0: nothing
 *
 * Any other ground stays as it is. Only the sign of the amount counts. */
void far Spice_Adjust(int tile, int amount)
{
    int terrain, image;
    if (!amount) return;
    /* the ground that cannot change this way */
    terrain = Terrain_Type(tile);
    if (terrain == LANDSCAPE_THICK_SPICE && amount > 0) return;
    if (terrain != LANDSCAPE_SPICE && terrain != LANDSCAPE_THICK_SPICE &&
        amount < 0)
        return;
    if (terrain != LANDSCAPE_SAND && terrain != LANDSCAPE_DUNE &&
        terrain != LANDSCAPE_SPICE && amount > 0)
        return;
    /* one step up or down */
    if (amount > 0) {
        if (terrain == LANDSCAPE_SPICE)
            terrain = LANDSCAPE_THICK_SPICE;
        else
            terrain = LANDSCAPE_SPICE;
    } else {
        if (terrain == LANDSCAPE_THICK_SPICE)
            terrain = LANDSCAPE_SPICE;
        else
            terrain = LANDSCAPE_SAND;
    }
    image = 0;
    if (terrain == LANDSCAPE_SPICE) image = SPICE_IMAGES;
    if (terrain == LANDSCAPE_THICK_SPICE) image = THICK_SPICE_IMAGES;
    image = ICON(ICON_GROUP_LANDSCAPE, image);
    /* EXACT: the word is written in two steps. */
    ground_images[tile] = GROUND_CHANGED;
    ground_images[tile] |= (map_records[tile].ground = image);
    spice_edge(tile);
    spice_edge(tile + 1);
    spice_edge(tile - 1);
    spice_edge(tile - MAP_SIDE);
    spice_edge(tile + MAP_SIDE);
}

/* [32CC:0B1F] Give a tile with spice the image that fits its neighbors
 * and mark the tile. For spice a neighbor with any spice counts, for
 * thick spice only one with thick spice.
 *
 * DEFECT: the test for a neighbor off the map is never true, because
 * tile_x and tile_y return 0..63. At the edge of the map the neighbor is
 * a tile of the row above or below, or lies in front of the map or
 * behind it. */
static void far spice_edge(register int tile)
{
    int i, other, terrain, neighbor, x, y;
    register int mask;
    tile &= MAP_TILES - 1;
    terrain = Terrain_Type(tile);
    mask = 0;
    if (terrain == LANDSCAPE_SPICE || terrain == LANDSCAPE_THICK_SPICE) {
        for (i = 0; i < 4; i++) {
            neighbor = tile + spice_neighbors[i];
            x = tile_x(neighbor);
            y = tile_y(neighbor);
            if (x < 0 || x > MAP_SIDE || y < 0 || y > MAP_SIDE) {
                /* EXACT: tested again. */
                if (terrain == LANDSCAPE_SPICE ||
                    terrain == LANDSCAPE_THICK_SPICE)
                    mask |= 1 << i;
                continue;
            }
            other = Terrain_Type(neighbor);
            if (terrain == LANDSCAPE_SPICE) {
                if (other == LANDSCAPE_SPICE || other == LANDSCAPE_THICK_SPICE)
                    mask |= 1 << i;
            } else if (other == LANDSCAPE_THICK_SPICE)
                mask |= 1 << i;
        }
        if (terrain == LANDSCAPE_SPICE)
            mask += SPICE_IMAGES;
        else
            mask += THICK_SPICE_IMAGES;
        /* EXACT: the word is written in two steps. */
        ground_images[tile] = GROUND_CHANGED;
        ground_images[tile] |=
            (map_records[tile].ground = ICON(ICON_GROUP_LANDSCAPE, mask));
    }
    Refresh_Cell(tile, 0, 0);
}

/* [32CC:0C5D] Switch the radar screen of the player on or off when that
 * is due: it needs an outpost and enough power. The change is shown with
 * the animation STATIC.WSA in the place of the small map, backwards for
 * on and forwards for off, and the routine waits until it is over.
 *
 *   owner    any house but the player's does nothing
 *   returns  1 when the radar was switched on, else 0
 *
 * ORIGINAL: switching on starts at the frame number that is equal to the
 * frame count; wsa_display draws nothing for that one.
 * ORIGINAL: switching off plays the sound twice. */
int far Toggle_Radar(int owner)
{
    House far *house;
    void far *animation = 0;
    register int frame, change;
    if (owner != player_house) return 0;
    house = house_get(owner);
    /* Has the outpost or the power come or gone? */
    change = RADAR_STAYS;
    if ((house->flags & HOUSE_FLAG_RADAR) &&
        (!(house->structures & NEEDS(STRUCTURE_OUTPOST)) ||
         house->power_required > house->power_available))
        change = RADAR_OFF;
    if (!(house->flags & HOUSE_FLAG_RADAR) &&
        (house->structures & NEEDS(STRUCTURE_OUTPOST)) &&
        house->power_required <= house->power_available)
        change = RADAR_ON;
    /* Open the animation. */
    if (change) {
        /* v1.07: one more argument, for a palette in the file; none. */
        animation = wsa_open(radar_name, resource_slot(SLOT_BACK),
                             page_sizes[SLOT_BACK], 1, 0L);
        message_bar_redraw = 1;
        mouse_hide();
        while (driver_sample_active()) {
        }
        audio_effect_play(EFFECT_RADAR_STATIC, 0);
    }
    /* Play it and switch. */
    switch (change) {
    case RADAR_ON:
        audio_voice_request(VOICE_RADAR_ON);
        for (frame = wsa_frame_count(animation); frame >= 0; frame--) {
            wsa_display(animation, frame, 256, 136, PAGE_SCREEN, 0);
            palette_animate();
            clock_countdown = 3; /* ticks for each frame */
            while (clock_countdown) {
            }
        }
        house->flags |= HOUSE_FLAG_RADAR;
        break;
    case RADAR_OFF:
        audio_effect_play(EFFECT_RADAR_STATIC, 0);
        audio_voice_request(VOICE_RADAR_OFF);
        for (frame = 0; frame < wsa_frame_count(animation); frame++) {
            wsa_display(animation, frame, 256, 136, PAGE_SCREEN, 0);
            palette_animate();
            clock_countdown = 3; /* ticks for each frame */
            while (clock_countdown) {
            }
        }
        house->flags &= ~HOUSE_FLAG_RADAR;
        break;
    default: break; /* EXACT */
    }
    /* Show the small map in its new state. */
    if (change) {
        wsa_close(animation);
        view_redraw_all = 1;
        mouse_show();
        minimap_draw(0);
    }
    return change == RADAR_ON;
}

/* [32CC:0E6E] Whether a tile is in the part of the map that the scenario
 * uses. */
int far In_Radar(unsigned index)
{
    register unsigned tile = index; /* EXACT */
    register int x;
    int y;
    /* v1.07: a number below 0 or far above the map is refused. In v1.0
     * tile_x and tile_y made a tile of the map of it. */
    if (tile & 0xc000) return 0;
    x = tile_x(tile);
    y = tile_y(tile);
    if (BOUNDS.x > x || BOUNDS.x + BOUNDS.width <= x || BOUNDS.y > y ||
        BOUNDS.y + BOUNDS.height <= y)
        return 0;
    return 1;
}

/* [32CC:0EF3] Whether a tile is in the view. The same question as In_View,
 * with unsigned comparisons. */
int far In_Tactical(unsigned index)
{
    register unsigned tile = index; /* EXACT */
    register unsigned x;
    unsigned y;

    x = tile_x(tile);
    y = tile_y(tile);
    if (tile_x(view_origin) > x || tile_x(view_origin) + VIEW_COLUMNS <= x ||
        tile_y(view_origin) > y || tile_y(view_origin) + VIEW_ROWS <= y)
        return 0;
    return 1;
}

/* [32CC:0F60] The unit on a tile, or the structure, or null.
 *
 * ORIGINAL: here and in the next two routines a tile number above the map
 * gives null, but a negative one is not tested. */
Object far *far Cell_Object(int index)
{
    register int tile = index; /* EXACT */
    register int object;

    if (tile < MAP_TILES) {
        object = map_records[tile].index - 1;
        if (object >= 0) {
            if (map_records[tile].flags & TILE_UNIT)
                return (Object far *)unit_get(object);
            if (map_records[tile].flags & TILE_STRUCTURE)
                return (Object far *)structure_by_index(object);
        }
    }
    return 0;
}

/* [32CC:0FC8] The unit on a tile, or null. */
Unit far *far Cell_Unit(register int tile)
{
    if (tile < MAP_TILES && (map_records[tile].flags & TILE_UNIT))
        return unit_get(map_records[tile].index - 1);
    return 0;
}

/* [32CC:100D] The structure that a tile is part of, or null. */
Structure far *far Cell_Building(register int tile)
{
    if (tile < MAP_TILES && (map_records[tile].flags & TILE_STRUCTURE))
        return structure_by_index(map_records[tile].index - 1);
    return 0;
}

/* [32CC:1052] Ask for the view to be centered on a tile, as far as the
 * part of the map that the scenario uses allows. The view moves when
 * view_wanted is looked at next (mapview.c). */
void far Center_Map(unsigned tile)
{
    register int x = tile_x(tile);
    register int y = tile_y(tile);

    /* EXACT: not part of the initializers. */
    x -= VIEW_COLUMNS / 2;
    y -= VIEW_ROWS / 2;
    x = MINIMUM(x, BOUNDS.x + BOUNDS.width - VIEW_COLUMNS);
    y = MINIMUM(y, BOUNDS.y + BOUNDS.height - VIEW_ROWS);
    x = MAXIMUM(x, BOUNDS.x);
    y = MAXIMUM(y, BOUNDS.y);
    view_wanted = tile_pack(x, y);
}

/* [DS:1FD2] The neighbors that decide the fog image of a tile: north,
 * east, south, west. */
int fog_neighbors[4] = {-MAP_SIDE, 1, MAP_SIDE, -1};

/* [32CC:1143] Uncover a tile for the player: set TILE_UNVEILED, make the
 * unit and the structure on it seen, and renew the fog images of the
 * tile and its four neighbors.
 *
 *   house    any house but the player's does nothing
 *   returns  1 when the tile was uncovered, 0 when there was nothing to
 *            do
 *
 * A tile that is uncovered already is done again as long as it has a fog
 * image.
 *
 * ORIGINAL: the test for coordinates off the map is never true, because
 * tile_x and tile_y return 0..63. */
int far Map_Cell(int index, int house)
{
    int y;
    unsigned overlay;
    Structure far *structure;
    register int tile = index, x; /* EXACT */
    if (house != player_house) return 0;
    overlay = map_records[tile].overlay;
    /* The 16 images in front of fog_image, or fog_image itself.
     * EXACT: the cast. */
    if ((map_records[tile].flags & TILE_UNVEILED) &&
        (overlay > fog_image || overlay < (unsigned)fog_image - 16))
        return 0;
    x = tile_x(tile);
    y = tile_y(tile);
    if (y < 0 || y >= MAP_SIDE || x < 0 || x >= MAP_SIDE) return 0;
    map_records[tile].flags |= TILE_UNVEILED;
    minimap_queue_add(tile);
    visibility_add(Cell_Unit(tile), house);
    structure = Cell_Building(tile);
    if (structure) {
        structure->seen |= 1 << house;
        /* v1.07: what Atreides sees, the Fremen see too. v1.0 did this
         * for units only (visibility_add). */
        if (house == HOUSE_ATREIDES) structure->seen |= 1 << HOUSE_FREMEN;
    }
    map_fog_edge(tile);
    map_fog_edge(tile + 1);
    map_fog_edge(tile - 1);
    map_fog_edge(tile - MAP_SIDE);
    map_fog_edge(tile + MAP_SIDE);
    return 1;
}

/* [32CC:1253] Renew the fog image of a tile and mark the tile. A covered
 * tile gets the image for all four sides, which is black, an uncovered
 * one the image for the sides where the neighbor is still covered, or
 * none. The unit on a tile with fog on one to three sides is made seen.
 *
 * An uncovered tile whose overlay is not a fog image is left alone,
 * except while checks_suspended is set.
 *
 * DEFECT: the test for a neighbor off the map is never true, because
 * tile_x and tile_y return 0..63. At the edge of the map the neighbor is
 * a tile of the row above or below, or lies in front of the map or
 * behind it. */
static void far map_fog_edge(register int tile)
{
    int i, neighbor, x, y;
    register unsigned mask;

    tile &= MAP_TILES - 1;
    mask = 0; /* EXACT: also == 0 in the next line */
    if ((map_records[tile].flags & TILE_UNVEILED) == 0) {
        mask = ALL_SIDES;
    } else {
        mask = map_records[tile].overlay;
        /* EXACT: the cast. */
        if (!checks_suspended &&
            (mask > fog_image || mask < (unsigned)fog_image - 15))
            return;
        mask = 0;
        for (i = 0; i < 4; ++i) {
            neighbor = tile + fog_neighbors[i];
            x = tile_x(neighbor);
            y = tile_y(neighbor);
            if (x < 0 || x >= MAP_SIDE || y < 0 || y >= MAP_SIDE) {
                mask |= 1 << i;
                continue;
            }
            /* EXACT: the neighbor is computed again. */
            if ((map_records[tile + fog_neighbors[i]].flags &
                 TILE_UNVEILED) == 0)
                mask |= 1 << i;
        }
    }
    if (mask) {
        if (mask != ALL_SIDES) visibility_add(Cell_Unit(tile), player_house);
        mask = ICON(ICON_GROUP_FOG, mask);
    }
    map_records[tile].overlay = mask;
    Refresh_Cell(tile, 0, 0);
}

/* [32CC:1396] Open a spice bloom: remove the unit on the tile, take the
 * bloom off the ground with an explosion that does no damage, and spread
 * spice 5 tiles around. While checks_suspended is set only the spice is
 * made.
 *
 *   owner  the house that set it off; the player's hears a voice */
void far Spice_Bloom(register int tile, int owner)
{
    if (!checks_suspended) {
        unit_remove(Cell_Unit(tile));
        map_records[tile].ground = ground_images[tile] & ~GROUND_CHANGED;
        explosion_start(EXPLOSION_BLOOM, tile_center(tile), 0, 0);
    }
    if (owner == player_house) audio_voice_request(VOICE_BLOOM_LOCATED);
    Create_Spice(tile, 5);
}

/* [32CC:1418] Spread spice around a tile.
 *
 *   radius  in tiles; 0 does nothing
 *
 * Each tile inside the radius gets spice, one exactly at the radius with
 * a chance of one half; tiles that have spice already are passed over.
 * The center gets one step more at the end, so it becomes thick when it
 * could take spice at all.
 *
 * DEFECT: the tiles are not tested against the edge of the map. Beyond
 * the left, right or upper edge the distance comes out too large and the
 * tile is dropped; below the last row it does not, and the number is
 * that of a tile behind the map. */
void far Create_Spice(register int center, register int radius)
{
    int tile, dx, dy, x, y, distance;
    if (!radius) return;
    x = tile_x(center);
    y = tile_y(center);
    for (dy = -radius; dy <= radius; dy++) {
        for (dx = -radius; dx <= radius; dx++) {
            tile = tile_pack(x + dx, y + dy);
            distance = tile_distance(center, tile);
            if (distance < radius ||
                (distance == radius && (random_next() & 1))) {
                if (Terrain_Type(tile) != LANDSCAPE_SPICE) {
                    Spice_Adjust(tile, 1);
                    if (editor_mode) minimap_queue_add(tile);
                }
            }
        }
    }
    Spice_Adjust(center, 1);
}

/* A position in the tile or up to one tile away, in the center of its
 * tile. */
#define NEARBY(tile) random_move(tile_center(tile), 16, 1)

/* [32CC:14D8] Open a special bloom. The tile becomes sand, and one of four
 * things happens at random: 150 to 400 credits for the finder, or one of
 * three units is created; the last two get the order to hunt. The calls
 * look meant for a trike of the finder, a trike of another house and
 * infantry of another house; what they create is told below.
 *
 *   owner  the house of the finder
 *
 * The other house is that of the first unit in the list that is not the
 * finder's; without one it is the finder itself.
 *
 * DEFECT: unit_create takes the type and then the house. The three calls
 * give the house and then the type, so the number of the house is taken
 * for the type (0..5 are UNIT_CARRYALL to UNIT_TROOPER) and the owner
 * becomes house 13 or 2. */
void far Open_Special_Bloom(register int tile, register int owner)
{
    House far *house;
    int enemy;
    Unit far *unit;

    house = house_get(owner);
    map_records[tile].ground = terrain_image;
    ground_images[tile] = GROUND_CHANGED | terrain_image;
    Refresh_Cell(tile, 0, 0);

    enemy = owner;
    for (unit = unit_first(0, -1, -1); unit; unit = unit_next(0)) {
        if (unit->owner != owner) {
            enemy = unit->owner;
            break;
        }
    }
    /* EXACT: each result is stored, also the unused one of case 1. */
    switch (random_next() & 3) {
    case 0: house->credits += random_range(150, 400); break;
    case 1:
        unit = unit_create(-1, owner, UNIT_TRIKE, NEARBY(tile), random_next());
        break;
    case 2:
        unit = unit_create(-1, enemy, UNIT_TRIKE, NEARBY(tile), random_next());
        if (unit) unit_set_action(unit, ACTION_HUNT);
        break;
    case 3:
        unit = unit_create(-1, enemy, UNIT_INFANTRY, NEARBY(tile),
                           random_next());
        if (unit) unit_set_action(unit, ACTION_HUNT);
        break;
    default: break; /* EXACT */
    }
}
#undef NEARBY

/* [32CC:16A8] A heading 0..255 rounded to one of 8 directions, 0..7: the low
 * half of its byte in facing_table (gameinit.c). */
unsigned far Facing_To_8(unsigned index)
{
    /* v1.07: 7 where v1.0 has 0Fh. The table holds nothing above 7
     * there, so the result is the same. */
    return facing_table[index & 0xff] & 7;
}

/* [32CC:16C3] A heading 0..255 rounded to one of 16 directions, 0..15: the
 * high half of the byte. */
unsigned far Facing_To_16(unsigned index)
{
    return (facing_table[index & 0xff] & 0xf0) >> 4;
}

/* [DS:1FDA] Where units arrive at an edge, by scenario.map_scale: added to
 * the first row or column of the used part of the map, or taken from the
 * number behind the last one. Below 0 the tile is outside that part. */
int arrival_inset[3] = {1, -2, -2};

/* A random number from 0 to n, both included. */
#define DRAW(n) random_range(0, (n))

/* [32CC:16E2] Choose a free tile for an arrival or a strike at random.
 *
 *   mode     LOCATION_NORTH .. _WEST  at this edge of the used part
 *            LOCATION_AIR             anywhere in the used part
 *            LOCATION_VISIBLE         in the view
 *            LOCATION_ENEMY_BASE      up to 7 1/2 tiles from the first
 *                                     structure of another house
 *            LOCATION_HOME_BASE       the same for the house itself
 *   returns  the tile; 0 for another mode
 *
 * For a base without a structure the first unit of the house is taken,
 * and without a unit any tile of the used part. In all modes but the
 * edges a tile for the player's house must be one that In_Radar accepts.
 * For LOCATION_ENEMY_BASE the house that counts, here and for the base,
 * is the one attacked and not the one arriving; when no other house has a
 * structure it is the arriving house itself, as for LOCATION_HOME_BASE.
 * The draw is repeated until nothing stands on the tile.
 *
 * ORIGINAL: there is no limit to the number of draws. The ends of a range
 * of random_range are both included, so a draw over the full width or
 * height can give the tile just outside. */
int far Calculated_Cell(int mode, register int house)
{
    int inset;
    Structure far *building;
    Unit far *unit;
    register int tile = 0;
    inset = arrival_inset[scenario.map_scale];

    /* An attack: from here on house is the one attacked. */
    if (mode == LOCATION_ENEMY_BASE) {
        for (building = structure_first(0, -1, -1); building;
             building = structure_next(0)) {
            if (building->owner != house) {
                house = building->owner;
                break;
            }
        }
    }
    /* Draw a tile until one is free. */
    while (!tile) {
        switch (mode) {
        /* at an edge of the used part */
        case LOCATION_NORTH:
            tile = tile_pack(DRAW(BOUNDS.width - 2) + BOUNDS.x,
                             BOUNDS.y + inset);
            break;
        case LOCATION_EAST:
            tile = tile_pack(BOUNDS.width + BOUNDS.x - inset,
                             DRAW(BOUNDS.height - 2) + BOUNDS.y);
            break;
        case LOCATION_SOUTH:
            tile = tile_pack(DRAW(BOUNDS.width - 2) + BOUNDS.x,
                             BOUNDS.height + BOUNDS.y - inset);
            break;
        case LOCATION_WEST:
            tile = tile_pack(BOUNDS.x + inset,
                             DRAW(BOUNDS.height - 2) + BOUNDS.y);
            break;
        /* anywhere in the used part */
        case LOCATION_AIR:
            tile = tile_pack(DRAW(BOUNDS.width) + BOUNDS.x,
                             DRAW(BOUNDS.height) + BOUNDS.y);
            if (house == player_house && !In_Radar(tile)) tile = 0;
            break;
        /* where the player is looking */
        case LOCATION_VISIBLE:
            tile = tile_pack(tile_x(view_origin) + DRAW(VIEW_COLUMNS - 1),
                             tile_y(view_origin) + DRAW(VIEW_ROWS - 1));
            if (house == player_house && !In_Radar(tile)) tile = 0;
            break;
        /* near the first structure of the house, else its first unit */
        case LOCATION_ENEMY_BASE:
        case LOCATION_HOME_BASE:
            building = structure_first(0, house, -1);
            if (building)
                tile = position_tile(random_move(building->position, 120, 1));
            else {
                unit = unit_first(0, house, -1);
                if (unit)
                    tile = position_tile(random_move(unit->position, 120, 1));
                else
                    tile = tile_pack(DRAW(BOUNDS.width) + BOUNDS.x,
                                     DRAW(BOUNDS.height) + BOUNDS.y);
            }
            if (house == player_house && !In_Radar(tile)) tile = 0;
            break;
        default: return 0;
        }
        tile &= MAP_TILES - 1;
        if (tile && Cell_Object(tile)) tile = 0;
    }
    return tile;
}
#undef DRAW

/* [32CC:1A27] Whether a tile is in the view. */
int far In_View(int index)
{
    register int tile = index; /* EXACT */
    register int x = tile_x(tile);
    int y = tile_y(tile);
    int left = tile_x(view_origin);
    int top = tile_y(view_origin);
    if (x < left || y < top || x >= left + VIEW_COLUMNS ||
        y >= top + VIEW_ROWS)
        return 0;
    return 1;
}

/* [32CC:1A90] Whether the player sees all of a tile: it is uncovered and
 * its overlay is not a fog image. In the editor every tile counts as
 * seen. */
int far Is_Mapped(int index)
{
    register int tile = index; /* EXACT */
    register unsigned overlay;

    if (editor_mode) return 1;
    overlay = map_records[tile].overlay;
    /* EXACT: the cast. */
    if ((map_records[tile].flags & TILE_UNVEILED) &&
        (overlay > fog_image || overlay < (unsigned)fog_image - 15))
        return 1;
    return 0;
}

/* [32CC:1AE6] A tile beside a target through which a team can approach
 * it, off the straight line between the two.
 *
 *   from     the tile of a unit of the team
 *   goal     the tile of the target
 *   returns  the tile, or 0 when the target is not more than 10 tiles
 *            away or four tries gave no tile in the used part of the map
 *
 * The direction is the one from the target to the unit, turned by 31 to 94
 * units (256 to the full turn) to either side.
 *
 * DEFECT: it asks for a step of up to 20 tiles, but move_heading goes
 * 255 position units at most, not quite one tile. So the result is always
 * a neighbor of the target. */
unsigned far Find_Approach_Cell(unsigned from, register unsigned goal)
{
    int heading, distance, scale, i;
    unsigned tile;
    register int turn;

    if (!from || !goal) return 0;
    distance = tile_distance(from, goal);
    heading = tile_heading(goal, from);
    if (distance > 10) {
        for (i = 0; i < 4; i++) {
            turn = random_next() & 63;
            turn += 31; /* EXACT: two statements */
            if (random_next() & 1) turn = -turn;
            scale = distance < 20 ? distance : 20;
            scale <<= 8; /* EXACT: two statements */
            tile = position_tile(
                move_heading(tile_center(goal), heading + turn, scale));
            if (In_Radar(tile)) return tile;
        }
    }
    return 0;
}

/* v1.07: new, [327E:1CDA] there. Take a wall off the map: the tile gets
 * back its ground, with the overlay of a destroyed wall where the player
 * sees it, and the walls around it are joined anew. v1.0 has these lines
 * in explosion_start (explosn.c).
 *
 *   returns  1, or 0 when there is no wall on the tile */
int far Destroy_Wall(register int tile)
{
    if (Terrain_Type(tile) == LANDSCAPE_WALL) {
        map_records[tile].ground = ground_images[tile] & GROUND_IMAGE_MASK;
        /* this overlay makes the ground LANDSCAPE_DESTROYED_WALL */
        if (Is_Mapped(tile)) map_records[tile].overlay = wall_image;
        wall_connect(tile, 1);
        Refresh_Cell(tile, 0, 0);
        return 1;
    }
    return 0;
}

/* [DS:1FE0] The animation of Toggle_Radar. EXACT: it stands behind all
 * tables. */
char radar_name[] = "STATIC.WSA";
