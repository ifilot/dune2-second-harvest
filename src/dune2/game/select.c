/* What the player points at on the map: the selected ground, the choice
 * of a tile by a click, the outline of the view on the minimap, and
 * scrolling.
 *
 * Resident segment 0D50 (directory row 15), 0006..053B. One original
 * source file; the names are assigned, not historical. The bytes
 * 0D50:0000..0005 belong to the file before.
 *
 * Main data
 *   selected_tile          the tile chosen last (globals.c)
 *   selection_marked_tile  the upper left tile of the ground that is
 *                          marked as selected now; selection_columns by
 *                          selection_rows tiles. Their bits are set in
 *                          tile_selected.
 *   minimap_outline_tile   the upper left tile of the outline on the
 *                          minimap. The bits of the tiles under its lines
 *                          are set in tile_outlined.
 *   view_origin            the upper left tile of the map view;
 *                          view_wanted is the one to scroll to
 *
 * How the routines relate
 *   tile_select is what a click on the map ends in. It sets
 *   selected_tile; the next update of the map view (mapview.c) moves the
 *   marks there with selection_move, and moves the outline with
 *   minimap_outline_move. view_scroll only sets view_wanted, which the
 *   same update carries out.
 *
 * Build: bcc -ml -y -i64. */
#include "dune2.h"
#include "g_data.h"
#include "g_units.h"
#include "g_struct.h"
#include "g_tiles.h"
#include "g_view.h"
#include "g_widget.h"
#include "e_video.h"
#include "e_input.h"

struct Step {
    int dx, dy;
};

/* The place of the minimap on the screen, in pixels, and its side. */
#define MINIMAP_X 256
#define MINIMAP_Y 136
#define MINIMAP_SIDE 64

/* The part of the map in play, and the side of a tile on the minimap in
 * pixels. */
#define BOUNDS map_bounds[scenario.map_scale]
#define SCALE (scenario.map_scale + 1)


/* The initialized data of this file, DS:3108..318B. */

int minimap_outline_tile = -1; /* [DS:3108] -1 none */

/* clang-format off */

/* [DS:310A] The tiles under the lines of the outline, counted from its
 * upper left tile: a frame of VIEW_COLUMNS by VIEW_ROWS. -1 ends them. */
int minimap_outline_offsets[47] = {
    0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14,
    64, 78, 128, 142, 192, 206, 256, 270, 320, 334, 384, 398, 448, 462,
    512, 526,
    576, 577, 578, 579, 580, 581, 582, 583, 584, 585, 586, 587, 588, 589, 590,
    -1
};

int selection_marked_tile = -1; /* [DS:3168] -1 none */
int selection_size = 0;         /* [DS:316A] a layout: the index into
                                 * layout_sizes (strudata.c) */

/* [DS:316C] What a step of the view in each of the eight directions adds
 * to x and y; 0 is up, then clockwise. */
struct Step view_scroll_steps[8] = {
    {0, -1}, {1, -1}, {1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}, {-1, -1}
};
/* clang-format on */

/* [0D50:0006] Move the outline of the view on the minimap.
 *
 *   tile   the upper left tile of the view; -1 takes the outline away
 *   force  nonzero draws it again although the tile is the same
 *
 * It is drawn on page 2. The minimap is then copied to the screen when an
 * old outline had to go and page 0 is the current page; else the copy is
 * left to the caller. Nothing happens with UI_MODE_OFF. */
void far minimap_outline_move(int tile, int force)
{
    int saved;
    int removed = 0;
    int x1, y1, x2, y2;
    int far *offset;
    int covered;

    if (tile != -1 && tile == minimap_outline_tile && !force ||
        ui_mode == UI_MODE_OFF)
        return;
    saved = page_select(PAGE_BACK);
    /* The tiles under the old lines, without them. */
    if (minimap_outline_tile != -1 && tile != minimap_outline_tile) {
        removed = 1;
        offset = minimap_outline_offsets;
        while (*offset != -1) {
            covered = minimap_outline_tile + *offset++;
            tile_outlined[covered >> 3] &= ~(1 << (covered & 7));
            minimap_tile_draw(covered);
        }
    }
    /* The new outline: one frame, and the marks of the tiles under it. */
    if (tile != -1 && (tile != minimap_outline_tile || force)) {
        x1 = (tile_x(tile) - BOUNDS.x) * SCALE + MINIMAP_X;
        x2 = x1 + SCALE * (VIEW_COLUMNS - 1) + scenario.map_scale;
        y1 = (tile_y(tile) - BOUNDS.y) * SCALE + MINIMAP_Y;
        y2 = y1 + SCALE * (VIEW_ROWS - 1) + scenario.map_scale;
        border_draw(x1, y1, x2, y2, 15); /* colour 15 */
        offset = minimap_outline_offsets;
        while (*offset != -1) {
            covered = tile + *offset++;
            tile_outlined[covered >> 3] |= 1 << (covered & 7);
        }
    }
    if (removed && saved == PAGE_SCREEN) {
        mouse_hide();
        /* x and width count 8 pixels. */
        page_copy_rect(MINIMAP_X / 8, MINIMAP_Y, MINIMAP_X / 8, MINIMAP_Y,
                       MINIMAP_SIDE / 8, MINIMAP_SIDE, PAGE_BACK,
                       PAGE_SCREEN);
        mouse_show();
    }
    page_select(saved);
    minimap_outline_tile = tile;
}

/* [0D50:01B2] Move the marks of the selected ground to another place; -1
 * takes them away. Returns the tile it was at. */
int far selection_move(int wanted)
{
    /* EXACT: a copy of the parameter, and the tests below that cannot fail
     * any more. */
    register int tile = wanted;
    register int previous = selection_marked_tile;

    if (tile == selection_marked_tile) return previous;
    if (tile != selection_marked_tile)
        selection_mark(selection_marked_tile, 0);
    if (tile != -1 && tile != selection_marked_tile) selection_mark(tile, 1);
    selection_marked_tile = tile;
    return previous;
}

/* [0D50:01FD] Set (enable nonzero) or clear the bits in tile_selected for
 * the ground of the current selection size at a tile, and have those of
 * these tiles that are in the view drawn again. */
void far selection_mark(int tile, int enable)
{
    int covered;
    register int x;
    register int y;

    if (tile == -1) return;
    for (y = 0; y < selection_rows; y++) {
        for (x = 0; x < selection_columns; x++) {
            covered = tile_pack(x, y);
            covered = tile + covered; /* EXACT: a step of its own */
            Refresh_Cell(covered, 0, 0);
            if (enable)
                tile_selected[covered >> 3] |= 1 << (covered & 7);
            else
                tile_selected[covered >> 3] &= ~(1 << (covered & 7));
        }
    }
}

/* [0D50:0283] Change the size of the selected ground.
 *
 *   size     the layout of a structure, LAYOUT_1X1 for a unit or a tile;
 *            below 0 changes nothing
 *   returns  the size it had */
int far selection_resize(int size)
{
    int saved;
    int previous = selection_size;

    if (size >= 0) {
        saved = selection_move(-1);
        selection_size = size;
        selection_columns = layout_sizes[size].width;
        selection_rows = layout_sizes[size].height;
        selection_move(saved);
    }
    return previous;
}

/* [0D50:02D3] Choose a tile of the map; it becomes selected_tile.
 *
 * With UI_MODE_TARGET nothing happens. With UI_MODE_PLACE the answer of
 * structure_site for the structure to place goes to placement_result.
 * Otherwise a structure there is selected in its full size, with its hint
 * when it is the player's, and selected_tile is its first tile. Then a
 * unit on the tile is selected; if there is none, which is the rule on a
 * structure, the unit selected so far is given up. Under fog neither is
 * looked for, except in the editor. */
void far tile_select(int tile)
{
    Unit far *unit;
    Structure far *building;

    if (ui_mode == UI_MODE_TARGET) return;
    if (ui_mode == UI_MODE_PLACE) {
        placement_result = structure_site(tile, placement_type);
    } else if (map_records[tile].overlay != fog_image || editor_mode) {
        building = Cell_Building(tile);
        if (building) {
            if (building->owner == player_house && ui_mode != UI_MODE_OFF)
                hint_show(structure_types[building->type].hint_text,
                          structure_types[building->type].icon);
            tile = position_tile(building->position);
            selection_resize(structure_types[building->type].layout);
            structure_stamp(building);
        } else {
            selection_resize(LAYOUT_1X1);
        }
        if (ui_mode != UI_MODE_TARGET) {
            unit = Cell_Unit(tile);
            if (unit) {
                if (unit->flags & OBJECT_ALLOCATED) unit_select(unit);
            } else if (selected_unit) {
                unit_select(0);
            }
        }
    } else {
        selection_resize(LAYOUT_1X1);
    }
    selected_tile = tile;
}

/* [0D50:0433] Ask for the view to scroll by one tile, as far as the part
 * of the map in play allows.
 *
 *   direction  0..7, 0 up, then clockwise
 *   returns    view_wanted, the new upper left tile */
int far view_scroll(int direction)
{
    register int x = tile_x(view_origin) + view_scroll_steps[direction].dx;
    register int y = tile_y(view_origin) + view_scroll_steps[direction].dy;

    x = MAXIMUM(x, BOUNDS.x);
    y = MAXIMUM(y, BOUNDS.y);
    x = MINIMUM(x, BOUNDS.x + BOUNDS.width - VIEW_COLUMNS);
    y = MINIMUM(y, BOUNDS.y + BOUNDS.height - VIEW_ROWS);
    view_wanted = tile_pack(x, y);
    return view_wanted; /* EXACT: read again */
}
