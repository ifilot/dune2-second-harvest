/* Structures: creation and placing, walls and slabs, damage and removal,
 * what a factory may build and the start of its work, upgrades and
 * repairs, power, and the choice of a structure as a target.
 *
 * Resident segment 0A13 (directory row 11), 0000..2907. One original
 * source file; the names are assigned, not historical.
 *
 * Main data
 *   Structure      a record of the structure pool (strupool.c)
 *   StructureType  its row of structure_types (strudata.c):
 *                  INFO(building)
 *   layout_...     tables by StructureType.layout (strudata.c): the tiles
 *                  a structure covers as steps from its top left tile,
 *                  their number, and the tiles around it
 *   map_records    the map; TILE(tile)
 *   ground_images  the ground under it, to restore a tile
 *   checks_suspended  not 0 while a game is loaded and while the program
 *                  places something itself. v1.07: structure_place then
 *                  accepts every site, structure_site no longer does
 *   editor_mode    a mode without fog and without playing. No routine of
 *                  the program turns it on
 *
 * How the routines relate
 *   life       structure_create makes a structure and structure_place
 *              puts it on the map, if structure_site allows it.
 *              structure_damage takes hit points; at 0 it calls
 *              structure_death, whose script ends in structure_retire.
 *   picture    structure_set_state and structure_stamp; wall_connect for
 *              walls.
 *   factory    structure_request starts a product and asks
 *              structure_options what there is; structure_cancel drops
 *              it. The work itself, the upgrades and the repairs go on
 *              in structure_update_all (struscr.c).
 *   house      structure_mask, structure_power and structure_hp_max work
 *              out what a house has.
 *
 * Build: bcc -ml -y. */
#include <string.h>
#include <stdio.h>
#include "dune2.h"
#include "g_data.h"
#include "g_flow.h"
#include "g_units.h"
#include "g_struct.h"
#include "g_houses.h"
#include "g_script.h"
#include "g_tiles.h"
#include "g_view.h"
#include "g_widget.h"
#include "g_menus.h"
#include "g_sounds.h"
#include "e_data.h"
#include "e_video.h"
#include "e_memory.h"
#include "e_time.h"

/* The type row of a structure. */
#define INFO(b) structure_types[(b)->type]
#define TILE(t) map_records[t]
/* The image numbers of a group of the file ICON.MAP. */
#define ICONS(group) (stamp_images + stamp_images[group])

/* [0A13:0000] Create a structure of a type for a house.
 *
 *   index    slot in the pool, -1 for the first free one
 *   tile     where to place it; -1 leaves it off the map
 *   returns  the structure, or null when no record is free or the tile
 *            is refused
 *
 * A factory starts with its first product selected, not in work. A
 * structure of a computer house gets every upgrade that the campaign
 * allows at once.
 *
 * ORIGINAL: a turret gets the number of an image as image_offset, where
 * the rest of the program keeps a direction of 0..7. structure_place
 * sets it to 0. */
Structure far *far structure_create(int index, int type, int owner, int tile)
{
    Structure far *building;
    StructureType far *info;

    info = &structure_types[type];
    building = structure_allocate(index, type);
    if (!building) return 0;
    building->owner = owner;
    building->creator = owner;
    building->flags |= OBJECT_OFF_MAP;
    building->position = 0;
    building->link = -1;
    building->state = -1;
    if (editor_mode) building->state = 0;
    /* 23 and 24 are the image groups of the two turrets. */
    if (type == STRUCTURE_TURRET) building->image_offset = ICONS(23)[1];
    if (type == STRUCTURE_ROCKET_TURRET) building->image_offset = ICONS(24)[1];
    building->hitpoints = info->hitpoints;
    building->hitpoints_max = info->hitpoints;
    /* A Harkonnen light factory starts with its upgrade. */
    if (owner == HOUSE_HARKONNEN && type == STRUCTURE_LIGHT_FACTORY)
        building->upgrade_level = 1;
    if (info->flags & TYPE_FACTORY)
        building->upgrade_left = structure_can_upgrade(building) ? 100 : 0;
    building->product = -1;
    structure_request(building, REQUEST_FIRST);
    building->countdown = 0;
    if (owner != player_house) {
        while (structure_can_upgrade(building))
            building->upgrade_level++;
        building->upgrade_left = 0;
    }
    if (tile != -1 && !structure_place(building, tile)) {
        structure_free(building);
        building = 0;
    }
    return building;
}

/* Uncover the map around a tile. */
#define REVEAL(t, n) Sight_From(tile_center(t), n)
/* Give a tile to the owner of `building` and mark its ground as changed.
 * mask has the flags that stay. */
#define SET_OWNER(t, mask)                                                    \
    TILE(t).flags &= mask;                                                    \
    TILE(t).flags |= building->owner;                                         \
    ground_images[t] |= GROUND_CHANGED

/* [0A13:01B1] Put a structure on the map. A wall or a slab becomes a
 * plain tile and its record is freed.
 *
 *   returns  nonzero when it was placed. The record of a refused
 *            structure is kept.
 *
 * Each tile without a slab costs the structure a share of half its hit
 * points. Units on its tiles are removed from the game.
 *
 * DEFECT: a wall clears only bits 0 and 1 of the house of its tile. A
 * tile of house 4 or 5 keeps bit 2, and the new owner is added to it. */
int far structure_place(Structure far *building, int tile)
{
    StructureType far *info;
    int penalty, forced, site;
    int far *offset;
    int count;

    if (!building) return 0;
    info = &INFO(building);
    /* v1.07: a computer house may build anywhere, in v1.0 only in the
     * editor. In the editor now the player may as well. Walls and slabs
     * still need a site. */
    forced = building->owner != player_house || editor_mode;
    if (tile == -1) return 0;
    /* A wall: change its tile, join it to its neighbours and free the
     * record. */
    if (building->type == STRUCTURE_WALL) {
        if (structure_site(tile, STRUCTURE_WALL)) {
            TILE(tile).ground = wall_image + 1;
            SET_OWNER(tile, ~3);
            if (building->owner == player_house) REVEAL(tile, 1);
            if (Is_Mapped(tile)) TILE(tile).overlay = 0;
            wall_connect(tile, 1);
            structure_free(building);
            return 1;
        }
        return 0;
    }
    /* A slab: change each tile that allows it, and free the record when one
     * did. */
    if (building->type == STRUCTURE_SLAB ||
        building->type == STRUCTURE_SLAB4) {
        int cell;
        int i, placed = 0;

        count = layout_tile_counts[info->layout];
        offset = layout_tile_offsets[info->layout];
        for (i = 0; i < count; i++) {
            cell = tile + *offset++;
            if (structure_site(cell, STRUCTURE_SLAB)) {
                TILE(cell).ground = slab_image;
                SET_OWNER(cell, ~TILE_HOUSE);
                if (building->owner == player_house) REVEAL(cell, 1);
                if (Is_Mapped(cell)) TILE(cell).overlay = 0;
                Refresh_Cell(cell, 0, 0);
                placed = 1;
            }
        }
        /* Once more for the large slab: a tile that was refused because it
         * touched nothing of the player may touch a new slab now. Tiles
         * that are slab already are refused. */
        if (building->type == STRUCTURE_SLAB4) {
            offset = layout_tile_offsets[info->layout];
            for (i = 0; i < count; i++) {
                cell = tile + *offset++;
                if (structure_site(cell, STRUCTURE_SLAB)) {
                    TILE(cell).ground = slab_image;
                    SET_OWNER(cell, ~TILE_HOUSE);
                    if (building->owner == player_house) {
                        REVEAL(cell, 1);
                        TILE(cell).overlay = 0;
                    }
                    Refresh_Cell(cell, 0, 0);
                    placed = 1;
                }
            }
        }
        if (placed) structure_free(building);
        return placed;
    }
    /* All other types: may it stand here? */
    site = structure_site(tile, building->type);
    if (!forced && !site && !checks_suspended) return 0;
    /* Set it down: uncover the map around one of the player, which every
     * house then sees, and give it its place and its strength. */
    if (building->owner == player_house) REVEAL(tile, 2);
    building->seen |= 1 << building->owner;
    if (building->owner == player_house) building->seen |= 255; /* EXACT */
    building->flags &= ~OBJECT_OFF_MAP;
    /* EXACT: in two steps. */
    building->position = tile_center(tile);
    building->position &= 0xff00ff00UL; /* the corner of the tile */
    building->image_offset = 0;
    building->hitpoints = info->hitpoints;
    /* A negative answer counts the tiles without a slab.
     * EXACT: hit points and flag are set twice, and the test of the tile
     * below is always true. */
    if (site < 0) {
        penalty = Cardinal_To_Fixed(layout_tile_counts[info->layout], -site);
        penalty = Fixed_To_Cardinal(info->hitpoints >> 1, penalty);
        building->hitpoints -= penalty;
        building->flags |= STRUCTURE_FLAG_DECAYS;
    } else
        building->hitpoints = info->hitpoints;
    building->flags |= STRUCTURE_FLAG_DECAYS;
    building->hitpoints_max = info->hitpoints;
    /* Start the script of its type. */
    script_state_initialize(&building->script, &build_script);
    building->script.variables[VAR_ORDER] = 0;
    building->script.variables[VAR_LINK] = 0;
    if (tile != -1) {
        building->delay = 0;
        /* v1.07: once more; it changes nothing. */
        script_state_initialize(&building->script, building->script.image);
        script_state_select_entry(&building->script, building->type);
    }
    /* Remove the units it was put on. */
    {
        int i;
        int cell;

        count = layout_tile_counts[info->layout];
        offset = layout_tile_offsets[info->layout];
        for (i = 0; i < count; i++) {
            cell = tile + *offset++;
            unit_remove(Cell_Unit(cell));
        }
    }
    /* What the house has now, and the picture on the map. */
    if (building->type == STRUCTURE_WINDTRAP)
        house_get(building->owner)->windtraps++;
    if (!checks_suspended) structure_power(building->owner);
    structure_stamp(building);
    house_get(building->owner)->structures = structure_mask(building->owner);
    return 1;
}

/* [2BB0:0000] What the wall images show, in the order of the images. Bits
 * 0..3 are the sides that join another wall, clockwise from north; bits
 * 4..7 are those of them where that wall is destroyed. */
/* clang-format off */
unsigned char far wall_codes[74] = {
    0x01, 0x02, 0x03, 0x04, 0x06, 0x07, 0x09, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f,
    0x11, 0x2a, 0x8a, 0xaa, 0x15, 0x45, 0x55, 0x13, 0x23, 0x33, 0x26, 0x46,
    0x66, 0x4c, 0x8c, 0xcc, 0x19, 0x89, 0x99, 0x17, 0x27, 0x37, 0x47, 0x57,
    0x67, 0x77, 0x2e, 0x4e, 0x6e, 0x8e, 0xae, 0xce, 0xee, 0x1d, 0x4d, 0x5d,
    0x8d, 0x9d, 0xcd, 0xdd, 0x1b, 0x2b, 0x3b, 0x8b, 0x9b, 0xab, 0xbb, 0x1f,
    0x2f, 0x3f, 0x4f, 0x5f, 0x6f, 0x7f, 0x8f, 0x9f, 0xaf, 0xbf, 0xcf, 0xdf,
    0xef, 0xff
};
/* clang-format on */

/* [DS:2E56] The steps to the four neighbours of a tile: north, east,
 * south, west. */
int wall_steps[4] = {-MAP_SIDE, 1, MAP_SIDE, -1};

/* [DS:2E5E] From a code of wall_codes to the number of the image.
 * wall_connect fills it in at its first call: it writes the entry of
 * every code that can occur except 0, whose image is 0 already. The
 * other values below are never used. They are for a code with its halves
 * exchanged, the sides that join in bits 4..7, and for a set of 81 images:
 * each of the four sides open, joined, or joined to a destroyed wall. */
/* clang-format off */
unsigned char wall_lookup[256] = {
     0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,
     1,  2,  1,  2,  1,  2,  1,  2,  1,  2,  1,  2,  1,  2,  1,  2,
     3,  3,  4,  4,  3,  3,  4,  4,  3,  3,  4,  4,  3,  3,  4,  4,
     5,  6,  7,  8,  5,  6,  7,  8,  5,  6,  7,  8,  5,  6,  7,  8,
     9,  9,  9,  9, 10, 10, 10, 10,  9,  9,  9,  9, 10, 10, 10, 10,
    11, 12, 11, 12, 13, 14, 13, 14, 11, 12, 11, 12, 13, 14, 13, 14,
    15, 15, 16, 16, 17, 17, 18, 18, 15, 15, 16, 16, 17, 17, 18, 18,
    19, 20, 21, 22, 23, 24, 25, 26, 19, 20, 21, 22, 23, 24, 25, 26,
    27, 27, 27, 27, 27, 27, 27, 27, 28, 28, 28, 28, 28, 28, 28, 28,
    29, 30, 29, 30, 29, 30, 29, 30, 31, 32, 31, 32, 31, 32, 31, 32,
    33, 33, 34, 34, 33, 33, 34, 34, 35, 35, 36, 36, 35, 35, 36, 36,
    37, 38, 39, 40, 37, 38, 39, 40, 41, 42, 43, 44, 41, 42, 43, 44,
    45, 45, 45, 45, 46, 46, 46, 46, 47, 47, 47, 47, 48, 48, 48, 48,
    49, 50, 49, 50, 51, 52, 51, 52, 53, 54, 53, 54, 55, 56, 55, 56,
    57, 57, 58, 58, 59, 59, 60, 60, 61, 61, 62, 62, 63, 63, 64, 64,
    65, 66, 67, 68, 69, 70, 71, 72, 73, 74, 75, 76, 77, 78, 79, 80
};
/* clang-format on */

/* [DS:2F5E] Nonzero when wall_lookup has been filled in. */
int wall_ready = 0;

/* [0A13:0748] Choose the wall image of a tile from its four neighbours.
 *
 *   spread   nonzero: do the same for every neighbour that is a wall
 *   returns  nonzero when the image of the tile itself changed
 *
 * The tile is taken for a wall, whatever it is. Only a destroyed wall
 * keeps its image; its neighbours are still renewed. */
int far wall_connect(int tile, int spread)
{
    int joined; /* EXACT: declared first */
    int damaged;
    int i, next, image;
    int destroyed;
    unsigned char far *lookup;

    if (!wall_ready) {
        wall_ready = 1;
        lookup = wall_lookup;
        for (i = 0; i < 74; i++)
            lookup[wall_codes[i]] = i;
        /* A wall that joins on one side only takes the image of one that
         * joins on the opposite side as well. */
        lookup[10] = 1;
        lookup[8] = 1;
        lookup[1] = 3;
        lookup[5] = 3;
        lookup[34] = 13;
        lookup[136] = 14;
        lookup[68] = 17;
    }
    image = 0; /* EXACT: not used */
    joined = 0;
    damaged = 0;
    destroyed = Terrain_Type(tile) == LANDSCAPE_DESTROYED_WALL;
    for (i = 0; i < 4; i++) {
        next = tile + wall_steps[i];
        if (spread && Terrain_Type(next) == LANDSCAPE_WALL)
            wall_connect(next, 0);
        if (!destroyed) {
            image = TILE(next).ground; /* EXACT: not used */
            if (Terrain_Type(next) == LANDSCAPE_WALL) joined |= 1 << i;
            if (Terrain_Type(next) == LANDSCAPE_DESTROYED_WALL) {
                joined |= 1 << i;
                damaged |= 1 << i;
            }
        }
    }
    if (!destroyed) {
        image = wall_image + wall_lookup[(damaged << 4) + joined] + 1;
        if (TILE(tile).ground != image) {
            TILE(tile).ground = image;
            ground_images[tile] |= GROUND_CHANGED;
            Refresh_Cell(tile, 0, 0);
            return 1;
        }
    }
    return 0;
}

/* [0A13:0904] Write the tiles of a structure into the map and start the
 * animation of its state. Fog on the tiles stays; any other overlay is
 * removed. */
void far structure_stamp(Structure far *building)
{
    StructureType far *info;
    int far *offsets;
    void far *animation;
    int offset, tile;
    unsigned far *icon;
    int count;
    int i;

    if (!building) return;
    if (!(building->flags & OBJECT_USED)) return;
    if (building->flags & OBJECT_OFF_MAP) return;
    info = &INFO(building);
    tile = position_tile(building->position); /* EXACT: not used */
    offsets = layout_tile_offsets[info->layout];
    count = layout_tile_counts[info->layout];
    /* An image group has one set of images for each frame of the
     * animation; the third set is the finished structure. */
    icon = ICONS(info->icon_group) + count + count;
    for (i = 0; i < count; i++) {
        offset = *offsets++; /* EXACT: a step of its own */
        tile = position_tile(building->position) + offset;
        TILE(tile).flags &= ~TILE_HOUSE;
        TILE(tile).flags |= building->owner;
        TILE(tile).flags |= TILE_STRUCTURE;
        TILE(tile).index = building->index + 1;
        TILE(tile).ground = *icon + building->image_offset;
        icon++;
        /* The 16 fog images end with fog_image. */
        if (TILE(tile).overlay < (unsigned)fog_image - 15 ||
            TILE(tile).overlay > fog_image)
            TILE(tile).overlay = 0;
        Refresh_Cell(tile, 0, 0);
    }
    if (building->state >= 0) {
        i = building->state;
        i = MINIMUM(i, 2); /* EXACT: in two steps */
        /* Without an animation for READY take the one for IDLE. */
        if (!info->animation[i]) i &= 1;
        animation = info->animation[i];
    } else
        animation = structure_idle;
    /* No reader. The same bit of a unit is UNIT_FLAG_REDRAW. */
    building->flags |= 0x1000;
    image_stamp_start(animation, building->position, info->layout,
                      building->owner, info->icon_group);
    unused_3348 = 0;
}

/* [0A13:0B6D] Is there a place on the map where all tiles of a structure
 * type fit on slabs of this house? A slab itself needs none: 1.
 *
 * ORIGINAL: the layout is not clipped, so a place may run over the right
 * edge into the next row, or past the end of the map. */
int far structure_has_slab(int type, int owner)
{
    int far *offset;
    int count, i, tile, found;
    StructureType far *info;
    int start;

    info = &structure_types[type];
    count = layout_tile_counts[info->layout];
    if (type != STRUCTURE_SLAB && type != STRUCTURE_SLAB4) {
        for (start = 0; start < MAP_TILES; start++) {
            found = 1;
            offset = layout_tile_offsets[info->layout];
            for (i = 0; i < count; i++) {
                tile = start + *offset++;
                if (Terrain_Type(tile) != LANDSCAPE_SLAB ||
                    (TILE(tile).flags & TILE_HOUSE) != owner) {
                    found = 0;
                    break;
                }
            }
            if (found) return 1;
        }
        return 0;
    }
    return 1;
}

/* [0A13:0C36] May a structure of this type stand here?
 *
 *   tile     its top left tile
 *   returns  0 no, 1 yes, -n yes, but n of its tiles have no slab
 *
 * Every tile must be free, inside the part of the map that the scenario
 * uses, and of the right ground: bare rock for a TYPE_NOT_ON_SLAB type,
 * rock or slab for the others. All types but the construction yard must
 * also touch a structure, a slab or a wall of the player. In the editor
 * any type may stand on free tiles of rock without slab, anywhere. While
 * checks_suspended is set neither the ground nor the neighbours count.
 *
 * v1.07: then v1.0 answered 1 at once. Now a tile that is in use or
 * outside the part of the map in use is refused also while a scenario is
 * loaded, and the tiles without a slab are counted, so that
 * structure_place takes hit points for them.
 *
 * DEFECT: the house that must be next to the site is the player, also
 * when a computer house builds. In v1.07 structure_place goes on without
 * a site for such a house. */
int far structure_site(int tile, int type)
{
    StructureType far *info;
    int far *offsets;
    int cell, count, bare;
    int result, i;

    info = &structure_types[type];
    offsets = layout_tile_offsets[info->layout];
    result = 1;
    count = layout_tile_counts[info->layout];
    bare = 0;
    /* Is every tile free and of the right ground? Count those without a
     * slab. */
    for (i = 0; i < count; i++) {
        int terrain;

        cell = tile + *offsets++;
        terrain = Terrain_Type(cell);
        if (editor_mode) {
            if (!landscapes[terrain].slab) {
                result = 0;
                break;
            }
        } else {
            if (!In_Radar(cell)) {
                result = 0;
                break;
            }
            if (info->flags & TYPE_NOT_ON_SLAB) {
                if (!landscapes[terrain].slab && !checks_suspended) {
                    result = 0;
                    break;
                }
            } else {
                if (!landscapes[terrain].buildable && !checks_suspended) {
                    result = 0;
                    break;
                } else if (terrain != LANDSCAPE_SLAB)
                    bare++;
            }
        }
        if (Cell_Object(cell)) {
            result = 0;
            break;
        }
    }
    /* Look for something of the player around the site. */
    if (!checks_suspended && result && type != STRUCTURE_CONSTRUCTION_YARD &&
        !editor_mode) {
        Structure far *neighbor;
        int terrain, step;

        result = 0;
        for (i = 0; i < 16; i++) {
            step = layout_neighbors[info->layout][i];
            if (!step) break;
            cell = tile + step;
            neighbor = Cell_Building(cell);
            if (neighbor) {
                if (neighbor->owner == player_house) {
                    result = 1;
                    break;
                }
            } else {
                terrain = Terrain_Type(cell);
                /* DEFECT: the house is masked with 3, not TILE_HOUSE, so
                 * slabs and walls of houses 4 and 5 never match
                 * (original-defects-notes.txt). */
                if ((terrain == LANDSCAPE_SLAB || terrain == LANDSCAPE_WALL) &&
                    (TILE(cell).flags & 3) == player_house) {
                    result = 1;
                    break;
                }
            }
        }
    }
    if (result) return bare ? -bare : 1;
    return 0;
}

/* [0A13:0E06] Start the end of a structure: run the script of its type
 * from the start with VAR_ORDER set to 1, which marks it as dying. The
 * script removes it later (vm_structure_destroy).
 *
 * The owner loses the share of its credits that this structure stored.
 * A computer house is paid the price of the structure, and half as much
 * again at campaign_level 8, the last campaign. In the editor the
 * structure is removed at once and no credits change.
 *
 * v1.07: what the structure holds goes with it, see below. The half more
 * needed campaign_level 9 in v1.0, which no campaign has. */
void far structure_death(Structure far *building)
{
    int held;

    if (!building) return;
    if (editor_mode) {
        structure_retire(building);
        return;
    }
    building->script.variables[VAR_ORDER] = 1;
    building->flags &= ~(STRUCTURE_FLAG_REPAIRING | OBJECT_ALLOCATED);
    building->delay = 0;
    script_state_initialize(&building->script, &build_script);
    script_state_select_entry(&building->script, building->type);
    audio_effect_play(EFFECT_STRUCTURE_DEATH, building->position);
    /* v1.07: new. The structure in work in a construction yard is
     * destroyed too, and the units inside any other type are removed. In
     * v1.0 their records stayed in use.
     *
     * DEFECT: that of the structure in work still does: it is off the
     * map, so structure_update_all passes over it and the script that
     * would free it never runs. And for a windtrap the count goes down
     * although it never went up. */
    held = building->link;
    if (held != -1) {
        if (building->type == STRUCTURE_CONSTRUCTION_YARD) {
            structure_death(structure_by_index(held));
            building->link = -1;
        } else {
            while (held != -1) {
                int next;
                Unit far *unit;

                unit = unit_get(held);
                next = unit->link;
                unit_remove(unit);
                held = next;
            }
        }
    }
    {
        /* EXACT: these two in a block of their own */
        House far *house;
        unsigned amount;

        house = house_get(building->owner);
        /* This structure's part of the storage, as a part of the
         * credits. */
        amount = Cardinal_To_Fixed(house->storage, house->credits);
        amount = Fixed_To_Cardinal(INFO(building).storage, amount);
        amount = MINIMUM(amount, house->credits);
        house->credits -= amount;
        if (building->owner != player_house) {
            amount = INFO(building).cost;
            if (campaign_level > 7) amount += (int)amount >> 1;
            house_get(building->owner)->credits += amount;
        }
    }
    if (building->type == STRUCTURE_WINDTRAP)
        house_get(building->owner)->windtraps--;
}

/* [0A13:0F70] Take a structure off the map and free its record. Its type
 * and tile go into the first free entry of the owner's rebuild list; when
 * the list is full they are not kept.
 *
 * ORIGINAL: the record is still read after it has been freed. That works
 * because structure_free leaves these members as they are. */
void far structure_retire(Structure far *building)
{
    StructureType far *info;
    int far *offset;
    int origin, owner;
    House far *house;
    int i, tile;

    if (!building) return;
    origin = position_tile(building->position);
    owner = building->owner;
    info = &INFO(building);
    offset = layout_tile_offsets[info->layout];
    for (i = 0; i < layout_tile_counts[info->layout]; i++) {
        tile = origin + *offset++;
        image_stamp_cancel(tile);
        TILE(tile).flags &= ~TILE_STRUCTURE;
        if (editor_mode) {
            TILE(tile).ground = ground_images[tile] & ~GROUND_CHANGED;
            TILE(tile).overlay = 0;
        }
    }
    if (!editor_mode)
        image_stamp_start(structure_rubble, building->position, info->layout,
                          owner, info->icon_group);
    house = house_get(building->owner);
    for (i = 0; i < REBUILD_SLOTS; i++) {
        if (!house->rebuild[i].type) {
            house->rebuild[i].type = building->type;
            house->rebuild[i].tile = position_tile(building->position);
            break;
        }
    }
    structure_free(building);
    structure_forget(building);
    house_get(building->owner)->structures = structure_mask(building->owner);
    house_storage_update(building->owner);
    if (!editor_mode) {
        switch (building->type) {
        case STRUCTURE_WINDTRAP: structure_power(building->owner); break;
        case STRUCTURE_OUTPOST: Toggle_Radar(building->owner); break;
        default: break; /* EXACT */
        }
    }
}

/* [0A13:1184] Take hit points from a structure.
 *
 *   effects  nonzero: show an explosion if it survives
 *   returns  1 when this destroys it, else 0
 *
 * A destroyed structure changes the score by a hundredth of its price,
 * at least 1. A structure that is dying already takes no damage. */
int far structure_damage(Structure far *building, int damage, int effects)
{
    StructureType far *info;
    int points, voice;

    if (building && damage && building->script.variables[VAR_ORDER] != 1) {
        info = &INFO(building);
        if (building->hitpoints >= damage)
            building->hitpoints -= damage;
        else
            building->hitpoints = 0;
        if (!building->hitpoints) {
            /* EXACT: INFO(building), not info. */
            points = INFO(building).cost / 100;
            points = MAXIMUM(points, 1);
            if (allied(building->owner, player_house)) {
                scenario.allied_structures_lost++;
                scenario.score -= points;
            } else {
                scenario.enemy_structures_lost++;
                scenario.score += points;
            }
            structure_death(building);
            if (building->owner == player_house) {
                voice = -1; /* EXACT: set again below */
                switch (building->owner) {
                case HOUSE_HARKONNEN: voice = VOICE_HARK_STRUCT_DESTROY; break;
                case HOUSE_ATREIDES: voice = VOICE_ATRE_STRUCT_DESTROY; break;
                case HOUSE_ORDOS: voice = VOICE_ORDOS_STRUCT_DESTROY; break;
                default: voice = -1; break;
                }
                audio_voice_request(voice);
            } else
                /* EXACT: the loop keeps this call apart from the one
                 * above; the original form is not known. */
                do
                    audio_voice_request(VOICE_ENEMY_STRUCT_DESTROY);
                while (0);
            structure_forget(building);
            return 1;
        } else if (effects) {
            explosion_start(EXPLOSION_SMALL,
                            position_add(building->position,
                                         layout_centers[info->layout]),
                            0, 0);
        }
    }
    return 0;
}

/* [0A13:1306] Set the state of a structure (STRUCTURE_STATE_...) and draw
 * it with the animation of that state. */
void far structure_set_state(Structure far *building, int state)
{
    if (!building) return;
    building->state = state;
    structure_stamp(building);
}

/* [0A13:132B] The structure types that a house has on the map, one bit
 * for each. */
unsigned long far structure_mask(int owner)
{
    Structure far *building;
    unsigned long mask = 0;

    for (building = structure_first(0, owner, -1); building;
         building = structure_next(0))
        if (!(building->flags & OBJECT_OFF_MAP)) mask |= NEEDS(building->type);
    return mask;
}

/* [0A13:139B] Give a factory something to do.
 *
 *   command  the type to build, or REQUEST_...
 *   returns  1 when a product was started. A starport gives 1 except
 *            for an upgrade or a cancelled window. Else 0
 *
 * A running repair is stopped first. The construction yard builds
 * structures, every other factory units. The starport builds nothing:
 * its orders are created at once, wait in the delivery list of the house
 * and arrive when delivery_delay has run out (house.c).
 *
 * REQUEST_FIRST only selects the product, 0 when nothing is on offer. For
 * a starport it stores REQUEST_FIRST itself as the product.
 * A type as command, which is how a computer house asks (struscr.c), does
 * nothing at a starport; the result is 1 all the same. */
int far structure_request(Structure far *building, int command)
{
    StructureType far *info;
    int owner;
    UnitType far *unit_row;
    Unit far *created;
    House far *house;
    ObjectType far *product;
    int index, i;

    if (!building) return 0;
    owner = building->owner;
    info = &INFO(building);
    house = house_get(building->owner);
    if (info->flags & TYPE_FACTORY) {
        structure_repair(building, 0, 0);
        if (command == REQUEST_UPGRADE) {
            structure_upgrade(building, 1, 0);
            return 0;
        }
        /* No type is given: find out what is on offer, and let the player
         * choose or take the first. */
        if (command == REQUEST_WINDOW || command == REQUEST_FIRST) {
            int price = 0, choice;
            unsigned long mask;

            /* The price of an upgrade, for an undamaged factory only. */
            if (structure_can_upgrade(building) &&
                info->hitpoints == building->hitpoints)
                price = info->cost / 2;
            /* EXACT: structure_can_upgrade has refused this one already. */
            if (price && building->type == STRUCTURE_HI_TECH &&
                building->owner == HOUSE_HARKONNEN)
                price = 0;
            if (building->type == STRUCTURE_STARPORT) price = 0;
            mask = structure_options(building);
            if (!mask) {
                building->product = 0;
                return 0;
            }
            /* Mark what is on offer in the type rows, for the window. */
            if (building->type == STRUCTURE_CONSTRUCTION_YARD) {
                factory_structures = 1;
                info = structure_types;
                for (i = 0; i < STRUCTURE_TYPES; info++, i++) {
                    if (mask & (1UL << i)) {
                        info->available = 1;
                        if (command == REQUEST_FIRST) {
                            building->product = command = i;
                            return 0;
                        }
                    }
                }
            } else {
                factory_structures = 0;
                if (building->type == STRUCTURE_STARPORT) {
                    int head = -1;
                    Unit far *unit;
                    int again, counts[UNIT_TYPES];

                    /* Find out how many units of each type can be had:
                     * allocate units until the stock or the pool is used
                     * up, and free them all again. The member available
                     * gets the number, -1 for a type that is sold out or
                     * has no free record, 0 for one never sold.
                     * v1.07: another round follows when any type got a
                     * unit; in v1.0 the last type alone decided. */
                    memset(counts, 0, sizeof counts);
                    again = 1;
                    while (again) {
                        again = 0;
                        for (i = 0; i < UNIT_TYPES; i++) {
                            int stock = starport_stock[i];

                            if (stock) {
                                if (stock < 0)
                                    unit_types[i].available = -1;
                                else if (counts[i] < stock) {
                                    checks_suspended++;
                                    unit = unit_allocate(-1, i, owner);
                                    checks_suspended--;
                                    if (unit) {
                                        again = 1;
                                        unit->link = head;
                                        head = unit->index;
                                        counts[i]++;
                                        unit_types[i].available = counts[i];
                                    } else if (counts[i] == 0)
                                        unit_types[i].available = -1;
                                }
                            } else
                                unit_types[i].available = 0;
                        }
                    }
                    while (head != -1) {
                        /* v1.07: read before the record is freed */
                        int next;

                        unit = unit_get(head);
                        next = unit->link;
                        unit_free(unit);
                        head = next;
                    }
                } else {
                    unit_row = unit_types;
                    for (i = 0; i < UNIT_TYPES; unit_row++, i++) {
                        if (mask & (1UL << i)) {
                            unit_row->available = 1;
                            if (command == REQUEST_FIRST) {
                                building->product = command = i;
                                return 0;
                            }
                        }
                    }
                }
            }
            if (command == REQUEST_WINDOW) {
                /* Show the window. The map images are loaded again after
                 * it. */
                initialize_icons_discard();
                memory_copy(mode3_palette_cache, palette_active, 768L);
                ui_state_transition(UI_MODE_OFF);
                /* v1.07: these two calls are new. The clock stands still
                 * in the window already (ui_state_transition); now it
                 * also runs while the pictures are loaded again. */
                clock_game_enable(0);
                choice = purchase_run(factory_structures,
                                      building->type == STRUCTURE_STARPORT,
                                      price);
                clock_game_enable(1);
                initialize_icons();
                palette_set(palette_active);
                sprite_files_load(SPRITES_GAME, SLOT_SPRITES, sprites);
                ui_state_transition(UI_MODE_IDLE);
                if (choice == PURCHASE_CANCELLED) return 0;
                if (choice == PURCHASE_UPGRADE) {
                    structure_upgrade(building, 1, 0);
                    return 0;
                }
                /* A factory gets the product ordered, a starport creates
                 * every unit of the order. */
                if (choice == PURCHASE_ORDERED) {
                    for (index = 0; index < 25; index++) {
                        if (factory_orders[index].quantity == 0) continue;
                        command = factory_orders[index].type;
                        if (building->type != STRUCTURE_STARPORT) {
                            structure_cancel(building);
                            building->product = command;
                            /* The hint appears once: the player may
                             * lay slabs first, and the product is only
                             * selected. */
                            if (factory_structures == 1 &&
                                !structure_has_slab(command,
                                                    building->owner) &&
                                hint_show(HINT_THERE_ISNT_ENOUGH_OPEN,
                                          structure_types[command].icon)) {
                                building->product = command;
                                return 0;
                            }
                        } else {
                            /* EXACT: product is not used here. */
                            product = (ObjectType far *)&unit_types[command];
                            checks_suspended++;
                            created = unit_create(-1, command, owner,
                                                  POSITION_NONE, 0);
                            checks_suspended--;
                            if (created) {
                                /* v1.07: new */
                                starport_index = building->index;
                                if (!house->delivery_delay)
                                    house->delivery_delay =
                                        house_info[house->index].delivery_time;
                                created->link = house->delivery_head;
                                house->delivery_head = created->index;
                                starport_stock[command]--;
                                if (starport_stock[command] <= 0)
                                    starport_stock[command] = -1;
                                /* Come back to this line for the rest. */
                                factory_orders[index].quantity--;
                                if (factory_orders[index].quantity) index--;
                            } else {
                                /* v1.07: the price is paid back.
                                 *
                                 * DEFECT: that of the type table, not the
                                 * price of the day, and for one unit
                                 * however many were ordered. */
                                house->credits += unit_types[command].cost;
                                if (owner == player_house)
                                    message_bar_update(
                                        text_string(STR_UNABLE_TO_CREATE_MORE),
                                        2);
                            }
                        }
                    }
                }
            } else
                building->product = command;
        }
        /* Another product than the one in work: drop that one. */
        if (building->type != STRUCTURE_STARPORT) {
            if (building->product != command) structure_cancel(building);
        } else
            return 1;
        /* Nothing is in work now: create the product off the map and start
         * the work on it. */
        if (building->link == -1 && command != REQUEST_WINDOW) {
            char far *name;

            if (building->type != STRUCTURE_CONSTRUCTION_YARD) {
                product = (ObjectType far *)&unit_types[command];
                created = unit_create(-1, command, owner, POSITION_NONE, 0);
                name = text_string(unit_types[command].name_text);
            } else {
                product = (ObjectType far *)&structure_types[command];
                created = (Unit far *)structure_create(-1, command, owner, -1);
                name = text_string(structure_types[command].name_text);
            }
            building->flags &= ~STRUCTURE_FLAG_ON_HOLD;
            if (created) {
                building->link = created->index;
                building->product = command;
                building->countdown = product->build_time << 8;
                structure_set_state(building, STRUCTURE_STATE_BUSY);
                if (owner == player_house) {
                    sprintf(text_buffer,
                            text_string(STR_PRODUCTION_OF_HAS_STARTED), name);
                    message_bar_update(text_buffer, 2);
                }
                return 1;
            } else if (owner == player_house)
                message_bar_update(text_string(STR_UNABLE_TO_CREATE_MORE), 2);
        }
    }
    return 0;
}

/* [0A13:1AD2] What may this factory build now?
 *
 *   returns  one bit for each type: of a structure for the construction
 *            yard, of a unit for the others. All bits for a starport.
 *
 * The answer also goes into the member available of the type rows: 1
 * yes, -1 after the next upgrade, 0 no. For a starport
 * structure_request fills that in. */
unsigned long far structure_options(Structure far *building)
{
    unsigned long available = 0;
    unsigned long built;
    StructureType far *info;
    int i;
    int needed;

    if (!building) return 0;
    info = &INFO(building);
    built = house_get(building->owner)->structures;
    switch (building->type) {
    case STRUCTURE_CONSTRUCTION_YARD: {
        /* Every structure type whose requirements, campaign, houses and
         * upgrade level allow it. */
        unsigned long bit = 1;
        StructureType far *row = structure_types;
        unsigned long mask;

        for (i = 0; i < STRUCTURE_TYPES; bit <<= 1, row++, i++) {
            row->available = 0;
            needed = row->campaign;
            mask = row->requires;
            /* Harkonnen has no barracks and builds the WOR without. */
            if (i == STRUCTURE_WOR && building->owner == HOUSE_HARKONNEN &&
                campaign_level >= 1) {
                mask &= ~NEEDS(STRUCTURE_BARRACKS);
                needed = 2;
            }
            /* The campaigns of the type rows count from 1, campaign_level
             * from 0. */
            /* v1.07: a computer house needs neither the other structures
             * nor the upgrade. */
            if ((built & mask) == mask || building->owner != player_house) {
                /* Its row has 3, which is for Harkonnen only. */
                if (building->owner != HOUSE_HARKONNEN &&
                    i == STRUCTURE_LIGHT_FACTORY)
                    needed = 2;
                if (needed - 1 <= campaign_level &&
                    (row->houses & (1 << building->owner))) {
                    if ((unsigned char)row->upgrade_level <=
                            building->upgrade_level ||
                        building->owner != player_house) {
                        row->available = 1;
                        available |= bit;
                    } else if (building->upgrade_left &&
                               row->upgrade_level <=
                                   (unsigned char)building->upgrade_level + 1)
                        row->available = -1;
                }
            }
        }
        break;
    }
    case STRUCTURE_LIGHT_FACTORY:
    case STRUCTURE_HEAVY_FACTORY:
    case STRUCTURE_HI_TECH:
    case STRUCTURE_WOR:
    case STRUCTURE_BARRACKS: {
        /* The same for the unit types that this factory makes. */
        UnitType far *row;
        int type;

        for (i = 0; i < UNIT_TYPES; i++)
            unit_types[i].available = 0;
        for (i = 0; i < 8; i++) {
            type = info->products[i];
            if (type == -1) continue;
            /* What a factory builds depends on the house that made it,
             * not on its owner. */
            if (type == UNIT_TRIKE && building->creator == HOUSE_ORDOS)
                type = UNIT_RAIDER_TRIKE;
            row = &unit_types[type];
            needed = row->upgrade_level;
            if (type == UNIT_SIEGE_TANK && building->creator == HOUSE_ORDOS)
                needed--;
            if ((built & row->requires) == row->requires &&
                (row->houses & (1 << building->creator))) {
                if ((unsigned char)building->upgrade_level >= needed) {
                    row->available = 1;
                    available |= 1UL << type;
                } else if (building->upgrade_left &&
                           (unsigned char)building->upgrade_level + 1 >=
                               needed)
                    row->available = -1;
            }
        }
        break;
    }
    case STRUCTURE_STARPORT: available = 0xffffffffUL; break;
    default: available = 0; break;
    }
    return available;
}

/* [0A13:1DA7] Abandon the product in work and pay back the part of its
 * price that matches the work done.
 *
 * ORIGINAL: only the high byte of the countdown counts, and the type of
 * the product is read after its record has been freed. */
void far structure_cancel(Structure far *building)
{
    ObjectType far *row;
    Structure far *structure;
    Unit far *unit;
    unsigned fraction;

    if (!building) return;
    if (building->link == -1) return;
    if (building->type == STRUCTURE_CONSTRUCTION_YARD) {
        structure = structure_by_index(building->link);
        structure_free(structure);
        row = (ObjectType far *)&structure_types[structure->type];
    } else {
        unit = unit_get(building->link);
        unit_free(unit);
        row = (ObjectType far *)&unit_types[unit->type];
    }
    fraction = Cardinal_To_Fixed(row->build_time,
                                 row->build_time - (building->countdown >> 8));
    house_get(building->owner)->credits += Fixed_To_Cardinal(row->cost,
                                                             fraction);
    building->flags &= ~STRUCTURE_FLAG_ON_HOLD;
    building->countdown = 0;
    building->link = -1;
}

/* [0A13:1EB0] Add up the spice storage, the power supply and the power
 * demand of a house. A damaged windtrap supplies less in proportion, but
 * at least half. The player is told when the power is short, and loses
 * credit_start_limit when no structure is left to him. */
void far structure_power(int owner)
{
    int demand;
    Structure far *building;
    StructureType far *info;
    House far *house;
    unsigned fraction;
    int supply;

    house = house_get(owner);
    if (!house) return; /* v1.07: new */
    supply = 0;
    demand = 0;
    house->storage = 0;
    for (building = structure_first(0, owner, -1); building;
         building = structure_next(0)) {
        info = &INFO(building);
        house->storage += info->storage;
        if (info->power < 0) {
            if (building->hitpoints < info->hitpoints) {
                fraction = Cardinal_To_Fixed(info->hitpoints,
                                             building->hitpoints);
                fraction = MAXIMUM(fraction, 128);
                fraction = MINIMUM(fraction, 255);
                supply += (int)Fixed_To_Cardinal(-info->power, fraction);
            } else
                supply += -info->power;
        } else
            demand += info->power;
    }
    house->power_available = supply;
    house->power_required = demand;
    if (owner == player_house && demand > supply)
        message_bar_update(text_string(STR_INSUFFICIENT_POWER_WINDTRAP), 1);
    if (house->index == player_house && !house->structures &&
        !checks_suspended)
        credit_start_limit = 0;
}

/* [0A13:2010] Set the hit point limit of all structures of a house to the
 * part of their full strength that the power supply covers, at least
 * half. A structure above its limit loses one point for each call. For
 * the player it first switches the radar on or off as the power demands,
 * and waits for the pictures of that (Toggle_Radar). */
void far structure_hp_max(int owner)
{
    unsigned available;
    unsigned required;
    unsigned ratio;
    int damage;
    Structure far *building;
    StructureType far *info;
    House far *house;

    house = house_get(owner);
    available = house->power_available;
    required = house->power_required;
    if (owner == player_house) Toggle_Radar(owner);
    ratio = Cardinal_To_Fixed(required, available);
    ratio = MINIMUM(ratio, 256);
    for (building = structure_first(0, owner, -1); building;
         building = structure_next(0)) {
        info = &INFO(building);
        if (building->owner == owner) {
            building->hitpoints_max = Fixed_To_Cardinal(info->hitpoints,
                                                        ratio);
            building->hitpoints_max = MAXIMUM(building->hitpoints_max,
                                              info->hitpoints >> 1);
            if (building->hitpoints_max < building->hitpoints) {
                /* EXACT: a variable, and the test. */
                damage = 1;
                if (damage > 0) structure_damage(building, damage, 0);
            }
        }
    }
}

/* [0A13:213C] How much a unit wants a structure as its target: the
 * priorities of the type divided by the distance in tiles. 0 for a
 * structure of an ally or one the house of the unit has not seen.
 *
 * ORIGINAL: the unit's own house must have seen the structure, also while
 * the unit is under foreign control and unit_house names another. */
unsigned far structure_priority(Unit far *unit, Structure far *building)
{
    StructureType far *info;
    unsigned score, distance;

    if (!unit || !building) return 0;
    if (allied(unit_house(unit), building->owner)) return 0;
    if (!(building->seen & (1 << unit->owner))) return 0;
    info = &INFO(building);
    score = info->build_priority + info->target_priority;
    distance = position_tile_distance(unit->position, building->position);
    if (distance) score /= distance;
    return MINIMUM(32000, score);
}

/* [0A13:2202] The structure a unit should attack: the one of the highest
 * structure_priority, the last of them if several are equal.
 *
 *   mode     which structures count: 0 and 4 all, 1 those in weapon range
 *            of the unit, 2 those within twice that range of its origin;
 *            any other mode finds none
 *   returns  null when no structure has a priority above 0 */
Structure far *far structure_target(Unit far *unit, int mode)
{
    Structure far *building;
    Structure far *result;
    int score, best;
    Position origin;
    Position center;
    int range;

    best = 0;
    result = 0;
    if (!unit) return 0;
    origin = reference_position(unit->origin);
    range = unit_types[unit->type].range << 8;
    for (building = structure_first(0, -1, -1); building;
         building = structure_next(0)) {
        /* v1.07: the distance goes to the centre of the structure, in
         * v1.0 to its top left corner. */
        center = building->position + layout_centers[INFO(building).layout];
        if (mode == 0 || mode == 4 ||
            (mode == 1 &&
             (int)position_distance(unit->position, center) <= range) ||
            (mode == 2 &&
             (int)position_distance(origin, center) <= range * 2)) {
            score = structure_priority(unit, building);
            if (score >= best) {
                result = building;
                best = score;
            }
        }
    }
    if (!best) result = 0;
    return result;
}

/* [0A13:2331] Uncover the map around a structure of the player, as far as
 * its type sees. */
void far structure_reveal(Structure far *building)
{
    if (building && building->owner == player_house)
        Sight_From(building->position, INFO(building).sight);
}

/* [0A13:2378] Find a free tile next to a structure.
 *
 *   toward_spice  0: take the first one from a random start; else the
 *                 one nearest to spice within 10 tiles (nearest to
 *                 tile 0 when there is no spice)
 *   returns       the tile, or 0
 *
 * DEFECT: the index goes up by two in each round. From an even start
 * only every second tile around the structure is looked at, and from an
 * odd one the odd ones before the start are left out, so 0 does not
 * mean that all are taken. For the 3 by 3 layout, whose list is full, the
 * index can reach 16: that reads the first word behind the table, which
 * is a 1, and tests a tile of the structure itself.
 * DEFECT: the distance 0 also stands for "none found yet". When the spice
 * lies on the best tile itself, the next free tile takes its place. */
int far exit_tile(Structure far *building, int toward_spice)
{
    StructureType far *info;
    int far *offset;
    int center, spice, best, distance, remaining;
    int i, tile;

    if (!building) return 0;
    info = &INFO(building);
    center = position_tile(position_center(building->position));
    offset = layout_neighbors[info->layout];
    spice = 0;
    if (toward_spice) spice = Search_For_Spice(center, 10, building->owner);
    best = 0;
    distance = 0;
    i = random_next() & 15;
    remaining = 16;
    while (remaining > 0) {
        if (offset[i]) {
            int terrain;

            tile = center + offset[i];
            terrain = Terrain_Type(tile);
            if ((TILE(tile).flags & (TILE_UNIT | TILE_STRUCTURE)) == 0 &&
                In_Radar(tile) && Terrain_Type(tile) != LANDSCAPE_WALL &&
                terrain != LANDSCAPE_MOUNTAIN &&
                /* v1.07: nor on the edge of a mountain */
                terrain != LANDSCAPE_PARTIAL_MOUNTAIN) {
                if (toward_spice) {
                    if (!distance ||
                        (int)tile_distance(tile, spice) < distance) {
                        best = tile;
                        distance = tile_distance(tile, spice);
                    }
                } else {
                    best = tile;
                    break;
                }
            }
        }
        i++;
        remaining--;
        if (i > 15 || !offset[i]) {
            remaining -= 16 - i;
            i = 0;
        } else
            i++;
    }
    return best;
}

/* [0A13:24DD] Does the current campaign allow the next upgrade of this
 * structure?
 *
 * The type row has the campaign number for each upgrade. The exceptions:
 * a Harkonnen hi-tech factory gets none; the second one of an Ordos heavy
 * factory waits until campaign_level reaches the number of the third
 * (structure_update_all then gives both together); the second one of the
 * construction yard needs the structures that the rocket turret needs; a
 * Harkonnen WOR gets its first one from campaign_level 3 on.
 *
 * DEFECT: for a heavy factory of upgrade_level 3 the test reads one word
 * past upgrade_campaign, the label_text of the next type row. That is
 * larger than any campaign number, so the answer is 0. */
int far structure_can_upgrade(Structure far *building)
{
    StructureType far *info;

    if (building) {
        info = &INFO(building);
        if (building->owner == HOUSE_HARKONNEN &&
            building->type == STRUCTURE_HI_TECH)
            return 0;
        if (building->owner == HOUSE_ORDOS &&
            building->type == STRUCTURE_HEAVY_FACTORY &&
            building->upgrade_level == 1 &&
            info->upgrade_campaign[2] > campaign_level)
            return 0;
        if (info->upgrade_campaign[(unsigned char)building->upgrade_level] &&
            info->upgrade_campaign[(unsigned char)building->upgrade_level] <=
                campaign_level + 1) {
            if (building->type == STRUCTURE_CONSTRUCTION_YARD &&
                building->upgrade_level == 1 &&
                (house_get(building->owner)->structures &
                 structure_types[STRUCTURE_ROCKET_TURRET].requires) !=
                    structure_types[STRUCTURE_ROCKET_TURRET].requires)
                return 0;
            return 1;
        }
        if (building->type == STRUCTURE_WOR &&
            building->owner == HOUSE_HARKONNEN &&
            building->upgrade_level == 0 && campaign_level >= 3)
            return 1;
    }
    return 0;
}

/* [0A13:2605] Start or stop the upgrade of a structure.
 *
 *   enable   1 start, 0 stop, -1 change over
 *   button   the widget to show as selected or not, or null
 *   returns  1 when something changed
 *
 * An upgrade starts only when upgrade_left is not 0. It ends a repair and
 * puts production on hold. */
int far structure_upgrade(Structure far *building, int enable,
                          void far *button)
{
    int changed;

    if (!building) return 0;
    changed = 0;
    if (enable == -1) /* EXACT: with ?: */
        enable = !(building->events & STRUCTURE_EVENT_UPGRADING) ? 1 : 0;
    if (!enable && (building->events & STRUCTURE_EVENT_UPGRADING)) {
        if (building->owner == player_house)
            message_bar_update(text_string(STR_UPGRADING_STOPS), 2);
        building->events &= ~STRUCTURE_EVENT_UPGRADING;
        building->flags &= ~STRUCTURE_FLAG_ON_HOLD;
        ui_widget_deselect(button, 0);
        changed = 1;
    }
    if (enable && !(building->events & STRUCTURE_EVENT_UPGRADING) &&
        building->upgrade_left) {
        if (building->owner == player_house)
            message_bar_update(text_string(STR_UPGRADING_STARTS), 2);
        building->flags |= STRUCTURE_FLAG_ON_HOLD;
        building->flags &= ~STRUCTURE_FLAG_REPAIRING;
        building->events |= STRUCTURE_EVENT_UPGRADING;
        ui_widget_select(button, 0);
        changed = 1;
    }
    return changed;
}

/* [0A13:2705] Start or stop the repair of a structure.
 *
 *   enable   1 start, 0 stop, -1 change over; a dying structure always
 *            stops
 *   button   the widget to show as selected or not, or null
 *   returns  1 when something changed
 *
 * An undamaged structure is not repaired. Production is on hold while a
 * repair runs. */
int far structure_repair(Structure far *building, int enable, void far *button)
{
    int changed;

    if (!building) return 0;
    changed = 0;
    if (!(building->flags & OBJECT_ALLOCATED)) enable = 0;
    if (enable == -1) /* EXACT: with ?: */
        enable = !(building->flags & STRUCTURE_FLAG_REPAIRING) ? 1 : 0;
    if (!enable && (building->flags & STRUCTURE_FLAG_REPAIRING)) {
        if (building->owner == player_house)
            message_bar_update(text_string(STR_REPAIRING_STOPS), 2);
        building->flags &= ~STRUCTURE_FLAG_REPAIRING; /* EXACT: two steps */
        building->flags &= ~STRUCTURE_FLAG_ON_HOLD;
        ui_widget_deselect(button, 0);
        changed = 1;
    }
    if (enable && !(building->flags & STRUCTURE_FLAG_REPAIRING) &&
        INFO(building).hitpoints != building->hitpoints) {
        if (building->owner == player_house)
            message_bar_update(text_string(STR_REPAIRING_STARTS), 2);
        building->flags |= STRUCTURE_FLAG_REPAIRING | STRUCTURE_FLAG_ON_HOLD;
        ui_widget_select(button, 0);
        changed = 1;
    }
    return changed;
}

/* [0A13:281A] Make every unit and every team forget a structure as their
 * target, and break its pair and the pairs of units with it. */
void far structure_forget(Structure far *building)
{
    Unit far *unit;
    Team far *team;
    unsigned target;

    if (!building) return;
    target = reference_make(building->index, REFERENCE_STRUCTURE);
    object_unpair((Object far *)building);
    for (unit = unit_first(0, -1, -1); unit; unit = unit_next(0)) {
        if (object_partner((Object far *)unit) == target)
            object_unpair((Object far *)unit);
        if (unit->target_move == target) unit->target_move = 0;
        if (unit->target_attack == target) unit->target_attack = 0;
    }
    for (team = team_first(0, -1); team; team = team_next(0))
        if (team->target == target) team->target = 0;
}
