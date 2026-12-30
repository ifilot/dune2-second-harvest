/* The map painter: the map window with its tiles, units and explosions,
 * and the minimap.
 *
 * Resident segment 05C2 (directory row 7), 000E..19C7. One original
 * source file; the names are assigned, not historical.
 *
 * The map window (screen window 2) shows 15 by 10 tiles of 16 by 16
 * pixels, 40 lines below the top of the screen. It is composed on
 * PAGE_BACK and the changed part is copied to the screen. The minimap
 * (window 3, 64 by 64 pixels at 256, 136) is made in the same way.
 *
 * Main data
 *   view_origin, view_wanted  the tile in the upper left corner: the
 *                        one shown now and the one to show next
 *   tile_repaint         one bit for each tile: paint its images
 *   tile_dirty           one bit for each tile: something in it has
 *                        changed. Units on it are painted again and it
 *                        is copied to the screen
 *   UNIT_FLAG_REDRAW, Explosion.dirty  the same for a unit or an effect
 *   minimap_queue        the tiles to paint in the minimap, with a bit
 *                        for each in minimap_pending
 * Refresh_Cell, Unit_Mark and Mark_Area (map.c) set these marks.
 *
 * How the routines relate
 *   map_render_update, called in each turn of the game loop, runs the
 *   effects and image stamps, scrolls, and calls map_render. That
 *   paints in layers: tiles, sandworms, the frame of the selection,
 *   ground units, explosions, aircraft and shots; then the queued tiles
 *   of the minimap; then it copies to the screen. minimap_draw paints
 *   the whole minimap, minimap_tile_draw one tile of it.
 *   image_for_house and position_view_pixel serve the layers.
 *
 * Build: bcc -ml -y, through the assembler.
 * EXACT: the pragma is needed. Two routines have statements of
 * assembly, and calls to a later routine have another form when the
 * compiler writes assembly for the whole file. */
#pragma inline
#include <string.h>
#include "dune2.h"

typedef void far *Image;

/* The bit of a tile in a map of TILE_SET bytes. */
#define BIT(map, tile) (map[(tile) >> 3] & (1 << ((tile) & 7)))
#define SET(map, tile) map[(tile) >> 3] |= 1 << ((tile) & 7)
#define ABS(value) ((value) < 0 ? -(value) : (value))

/* The length of minimap_queue. */
#define QUEUE 200

/* The first screen line of the map window. Its size in tiles is
 * VIEW_COLUMNS by VIEW_ROWS (map.h). */
#define VIEW_TOP 40

/* The tiles under the line of text that can stand over the map: 14
 * tiles of row 6, from the first column on. STRIP_FIRST is the first
 * one, counted from the corner of the view.
 * v1.07: v1.0 has 13 tiles from the second column on, so what a long
 * line of text left in the first column was not painted over. */
#define STRIP_ROW 6
#define STRIP_COLUMN 0
#define STRIP_FIRST (STRIP_ROW * MAP_SIDE + STRIP_COLUMN)
#define STRIP_TILES 14

/* The unit pool slots of the two passes over the units. */
#define SLOT_AIR_LAST 15
#define SLOT_GROUND_FIRST 20    /* v1.07: v1.0 has 22, see map_render */
#define SLOT_GROUND_LAST 101

/* The initialized data of this file, DS:2CA0..2DB1. */

#define BOTH (DRAW_MIRROR | DRAW_UPSIDE_DOWN)

/* clang-format off */

/* For each heading, clockwise from north: the step from the first image
 * of the unit, and the flags to draw it with. */

/* [DS:2CA0] Vehicles and turrets, 5 images. */
int view_vehicle_headings[8][2] = {
    {0, 0}, {1, 0}, {2, 0}, {3, 0},
    {4, 0}, {3, DRAW_MIRROR}, {2, DRAW_MIRROR}, {1, DRAW_MIRROR}
};

/* [DS:2CC0] Units on foot, 3 groups of images. */
int view_foot_headings[8][2] = {
    {0, 0}, {1, 0}, {1, 0}, {1, 0},
    {2, 0}, {1, DRAW_MIRROR}, {1, DRAW_MIRROR}, {1, DRAW_MIRROR}
};

/* [DS:2CE0] Aircraft, 3 images. */
int view_air_headings[8][2] = {
    {0, 0}, {1, 0}, {2, 0}, {1, DRAW_UPSIDE_DOWN},
    {0, DRAW_UPSIDE_DOWN}, {1, BOTH}, {2, DRAW_MIRROR}, {1, DRAW_MIRROR}
};

/* [DS:2D00] Rockets, 5 images, by sixteen headings. */
int view_air_headings_16[16][2] = {
    {0, 0}, {1, 0}, {2, 0}, {3, 0},
    {4, 0}, {3, DRAW_UPSIDE_DOWN}, {2, DRAW_UPSIDE_DOWN},
    {1, DRAW_UPSIDE_DOWN},
    {0, DRAW_UPSIDE_DOWN}, {1, BOTH}, {2, BOTH}, {3, BOTH},
    {4, DRAW_MIRROR}, {3, DRAW_MIRROR}, {2, DRAW_MIRROR}, {1, DRAW_MIRROR}
};

int minimap_queue_count = 0;            /* [DS:2D40] tiles in the queue */
long view_text_deadline = 0;            /* [DS:2D42] tick of the next
                                         * blink of the text line */

/* [DS:2D46] The image for each value of Unit.frame of a unit on foot. */
char view_foot_frames[4] = {0, 1, 0, 2};

/* Offsets in pixels, for each heading. */

/* [DS:2D4A] The dust a harvester raises. */
int view_dust_offsets[8][2] = {
    {0, 7}, {-7, 6}, {-14, 1}, {-9, -6}, {0, -9}, {9, -6}, {14, 1}, {7, 6}
};

/* [DS:2D6A] The turret of a siege tank. */
int siege_tank_turret_offsets[8][2] = {
    {0, -5}, {0, -5}, {2, -3}, {2, -1}, {-1, -3}, {-2, -1}, {-2, -3}, {-1, -5}
};

/* [DS:2D8A] The turret of a devastator. */
int devastator_turret_offsets[8][2] = {
    {0, -4}, {-1, -3}, {2, -4}, {0, -3}, {-1, -3}, {0, -3}, {-2, -4}, {1, -3}
};

/* [DS:2DAA] The image for each value of Unit.frame of a unit with
 * wings. */
int view_wing_frames[4] = {2, 1, 0, 1};
/* clang-format on */

/* The uninitialized data of this file, DS:796A..7B09.
 * EXACT: defined in front of the declaration headers, highest address first
 * (dune2.h). */
Byte view_house_colors[16];     /* [DS:7AFA] the 16 colours of the image
                                 * that image_for_house looked up last */
int minimap_queue[QUEUE];       /* [DS:796A] tile numbers */

#include "g_data.h"
#include "g_units.h"
#include "g_tiles.h"
#include "g_view.h"
#include "g_widget.h"
#include "g_scenes.h"
#include "e_data.h"
#include "e_video.h"
#include "e_text.h"
#include "e_time.h"

/* [05C2:000E] Bring the map window up to date. Does nothing unless the
 * mode is one of the four in which the map is played on.
 *
 * It does more than draw: the explosions (effect_update), with what they
 * do to the map, the moving images (image_stamp_update) and the order of
 * the list of units (unit_list_sort_pass) go on only here.
 *
 *   page  PAGE_SCREEN, or the page on which the caller puts the screen
 *         together: then everything is painted again and the map is not
 *         copied to the screen. It is always composed on PAGE_BACK
 *
 * After a scroll by less than the window, the tiles that stay in view
 * are copied to their new place on PAGE_BACK and only the others are
 * marked. */
void far map_render_update(int page)
{
    int width, height, x, y, row, left, top, scrolled, previous, i, tile;
    int dx, dy;

    if (ui_mode != UI_MODE_TARGET && ui_mode != UI_MODE_UNIT &&
        ui_mode != UI_MODE_PLACE && ui_mode != UI_MODE_IDLE)
        return;
    scrolled = 0;
    previous = page_select(page);
    if (page) view_redraw_all = 1;

    /* What moves on the map by itself. */
    effect_update();
    image_stamp_update();
    unit_list_sort_pass();

    /* The view has to move: keep the part that stays in it. */
    if (!view_redraw_all && view_wanted != view_origin) {
        left = tile_x(view_wanted);
        top = tile_y(view_wanted);
        dx = tile_x(view_origin) - left;
        dy = tile_y(view_origin) - top;
        /* dx, dy: where the old view goes; width, height: what stays */
        width = VIEW_COLUMNS - ABS(dx);
        height = VIEW_ROWS - ABS(dy);
        if (width < 1) view_redraw_all = 1;
        if (height < 1) view_redraw_all = 1;
        if (!view_redraw_all &&
            (width != VIEW_COLUMNS || height != VIEW_ROWS)) {
            selection_move(-1);
            scrolled = 1;
            mouse_hide_in_window(WINDOW_MAP);
            /* x and width count 8 pixels, y and height one */
            page_copy_rect(dx < 0 ? -dx << 1 : 0,
                           (dy < 0 ? -dy << 4 : 0) + VIEW_TOP,
                           dx < 0 ? 0 : dx << 1,
                           (dy < 0 ? 0 : dy << 4) + VIEW_TOP,
                           width << 1, height << 4, PAGE_SCREEN, PAGE_BACK);
        } else
            view_redraw_all = 1;

        /* Mark the tiles that come into view. */
        if (dx < 0) dx = 0;
        if (dy < 0) dy = 0;
        for (y = 0; y < VIEW_ROWS; y++) {
            row = (y + top) << 6;
            for (x = 0; x < VIEW_COLUMNS; x++) {
                if (x < dx || dx + width <= x || y < dy || dy + height <= y ||
                    view_redraw_all) {
                    tile = x + left + row;
                    Refresh_Cell(tile, 0, 1);
                }
            }
        }
    }
    if (scrolled) {
        /* The line of text was copied along with the old view: paint the
         * tiles that were below it again. */
        selection_move(-1);
        for (i = 0; i < STRIP_TILES; i++) {
            int strip = view_origin + i + STRIP_FIRST;
            SET(tile_dirty, strip);
            SET(tile_repaint, strip);
            tile_updates++;
        }
    }
    view_origin = view_wanted;
    selection_shown_tile = selected_tile;

    /* The line of text over the map comes or goes every 60 ticks: paint
     * the tiles below it again. */
    if (view_text_blinks && view_text_deadline < clock_ui_ticks) {
        view_text_blinks--;
        view_text_deadline = clock_ui_ticks + 60;
        for (i = 0; i < STRIP_TILES; i++)
            Refresh_Cell(view_wanted + i + STRIP_FIRST, 0, 1);
    }

    map_render(view_redraw_all, scrolled, page);
    view_redraw_all = 0;
    page_select(previous);
    selection_move(selection_shown_tile);
    minimap_outline_move(view_origin, 0);
    mouse_show_from_window();
}

/* [05C2:0306] Queue a tile for the minimap. When the queue is full only
 * its bit in minimap_pending is kept; map_render looks for it later.
 *
 * DEFECT: listed in original-defects-notes.txt. map_scale + 1 is not 0
 * for the scales 0..2, so the test never keeps a tile under the outline
 * out. */
void far minimap_queue_add(int tile)
{
    if (!BIT(tile_outlined, tile) || scenario.map_scale + 1 != 0) {
        SET(minimap_pending, tile);
        if (minimap_queue_count < QUEUE) {
            minimap_queue[minimap_queue_count] = tile;
            minimap_queue_count++;
        }
    }
}

/* [05C2:035B] Compose the map window on PAGE_BACK and copy the changed
 * part of each row of tiles to the screen.
 *
 *   force     nonzero: paint everything
 *   scrolled  nonzero: the view has moved, copy all rows whole
 *   hidden    the page the caller draws for; nonzero (not the screen):
 *             compose only, copy nothing of the map
 *
 * A tile the player has not uncovered is painted black, and a unit or an
 * explosion on one is not drawn, except in the editor. raster_draw gets
 * WINDOW_MAP and positions in that window.
 *
 * v1.07: the pass over the ground units begins at slot 20 and the
 * saboteurs have the slots 20 and 21 (unit_types), so they are drawn. In
 * v1.0 it begins at 22 and a saboteur, in one of the slots 16 to 18, was
 * never drawn. The slots 16 to 19 belong to neither pass; 16 and 17 are
 * those of the sandworms, which have a pass of their own. */
void far map_render(int force, int scrolled, int hidden)
{
    int x, y, width, height;
    Word left, top;
    int i, tile, redraw = 0, old_page, old_window;
    int first[VIEW_ROWS], last[VIEW_ROWS]; /* changed columns of each row;
                                            * none while first > last */

    /* ORIGINAL: this fills bytes, so every word is 0F0Fh and not 15. Any
     * value above 14 does. */
    memset(first, 15, sizeof(first));
    memset(last, 0, sizeof(last));
    old_page = page_select(PAGE_BACK);
    old_window = window_select(WINDOW_MAP);
    redraw = force; /* EXACT: set twice */

    /* The tiles. For the screen one more column is painted than the
     * window shows; it does not count as a change. Its use is not
     * known. */
    if (tile_updates || force) {
        for (y = 0; y < VIEW_ROWS; y++) {
            top = (y << 4) + VIEW_TOP;
            for (x = 0; x < (hidden == 0) + VIEW_COLUMNS; x++) {
                int ground, overlay, house;
                tile = view_wanted + (y << 6) + x;
                /* Something in the tile has changed: copy it. */
                if (x < VIEW_COLUMNS && !force && BIT(tile_dirty, tile)) {
                    if (last[y] < x) last[y] = x;
                    if (first[y] > x) first[y] = x;
                    redraw = 1;
                }
                /* Paint the tile, and so what stands on it as well. */
                if (!BIT(tile_repaint, tile) && !force) continue;
                SET(tile_dirty, tile);
                if (x < VIEW_COLUMNS) {
                    redraw = 1;
                    if (last[y] < x) last[y] = x;
                    if (first[y] > x) first[y] = x;
                }
                left = x << 4;
                overlay = map_records[tile].overlay;
                ground = map_records[tile].ground;
                if (!editor_mode && fog_image == overlay) {
                    /* black */
                    rectangle_fill(left, top, left + 15, top + 15, 12);
                    continue;
                }
                /* the ground, then what lies on it: a mark or the fog */
                house = map_records[tile].flags & TILE_HOUSE;
                tile_draw(ground, left >> 3, top, house);
                if (overlay && !editor_mode)
                    tile_draw(overlay, left >> 3, top, house);
            }
        }
        tile_updates = 0;
    }

    /* The sandworms: at their position and at the last two, each time
     * as a wobble of the picture below. sprites[6] marks the selected
     * unit.
     * ORIGINAL: the counter of changes is not tested, the loop always
     * runs.
     * EXACT: the constant 1; without it the test is compiled. */
    if (1 || map_worm_updates || force) {
        PoolSearch find;
        Unit far *unit;
        UnitType far *kind;
        Image image;
        for (unit = unit_first(&find, -1, UNIT_SANDWORM); unit;
             unit = unit_next(&find)) {
            if (!(unit->flags & UNIT_FLAG_REDRAW) && !force) continue;
            unit->flags &= ~UNIT_FLAG_REDRAW;
            tile = position_tile(unit->position);
            if ((map_records[tile].flags & TILE_UNVEILED) == 0 && !editor_mode)
                continue;
            kind = &unit_types[unit->type];
            image = image_for_house(kind->image, unit_house(unit));
            image_flags = DRAW_WOBBLE;
            /* the body and the two places behind it */
            if (position_view_pixel(unit->position, &x, &y))
                raster_draw(page_selected, image, x, y, WINDOW_MAP,
                            image_flags | (DRAW_IN_WINDOW | DRAW_CENTRED));
            if (position_view_pixel(unit->trail[0], &x, &y))
                raster_draw(page_selected, image, x, y, WINDOW_MAP,
                            image_flags | (DRAW_IN_WINDOW | DRAW_CENTRED));
            if (position_view_pixel(unit->trail[1], &x, &y))
                raster_draw(page_selected, image, x, y, WINDOW_MAP,
                            image_flags | (DRAW_IN_WINDOW | DRAW_CENTRED));
            if (unit == selected_unit &&
                position_view_pixel(unit->position, &x, &y))
                raster_draw(page_selected, sprites[6], x, y, WINDOW_MAP,
                            DRAW_IN_WINDOW | DRAW_CENTRED);
        }
        map_worm_updates = 0;
    }

    /* The frame of the selected structure or of the place to build on. A
     * cross in it says that the structure cannot stand there. */
    if (!selected_unit && (selection_frame_redraw || scrolled) &&
        (Cell_Building(selection_shown_tile) || ui_mode == UI_MODE_PLACE ||
         editor_mode)) {
        int right, bottom, left, top;
        left = (tile_x(selection_shown_tile) - tile_x(view_origin)) << 4;
        top = ((tile_y(selection_shown_tile) - tile_y(view_origin)) << 4) +
              VIEW_TOP;
        right = left + (selection_columns << 4) - 1;
        bottom = top + (selection_rows << 4) - 1;
        line_clip_bounds_set(0, VIEW_TOP, 239, 199); /* the window */
        border_draw(left, top, right, bottom, 255);
        if (!placement_result && ui_mode == UI_MODE_PLACE) {
            line_draw(left, top, right, bottom, 255);
            line_draw(right, top, left, bottom, 255);
        }
        line_clip_bounds_set(0, 0, 319, 199);
        selection_frame_redraw = 0;
    }

    /* The ground units: those that asked for it, and those on a changed
     * tile.
     * EXACT: the casts to int, here and in the passes below. They choose
     * signed comparisons and shifts. */
    if (map_ground_updates || force || redraw) {
        PoolSearch find;
        Unit far *unit;
        UnitType far *kind;
        Image image;
        for (unit = unit_first(&find, -1, -1); unit; unit = unit_next(&find)) {
            int number, heading;
            if ((int)unit->index < SLOT_GROUND_FIRST) continue;
            if ((int)unit->index > SLOT_GROUND_LAST) continue;
            if ((unit->flags & (UNIT_FLAG_REDRAW | OBJECT_OFF_MAP)) !=
                    UNIT_FLAG_REDRAW &&
                !force &&
                !BIT(tile_dirty, (int)position_tile(unit->position)))
                continue;
            unit->flags &= ~UNIT_FLAG_REDRAW;
            tile = position_tile(unit->position);
            if ((map_records[tile].flags & TILE_UNVEILED) == 0 && !editor_mode)
                continue;
            kind = &unit_types[unit->type];
            if (!position_view_pixel(unit->position, &x, &y)) continue;
            x += unit_wobble_offsets[unit->wobble][0];
            y += unit_wobble_offsets[unit->wobble][1];

            /* The image of the unit, by heading and frame. */
            heading = Facing_To_8(unit->facing[0].current);
            /* v1.07: a type without wreck images keeps its normal
             * image. v1.0 took sprite -frame - 1 for it, one of the
             * first sprites, which are the mouse pointers. */
            if (unit->frame >= 0 || kind->wreck_image == 0) {
                number = kind->image;
                switch (kind->display) {
                case DISPLAY_DIRECTIONS:
                case DISPLAY_DIRECTIONS_16:
                    if (kind->movement == MOVEMENT_SLITHER) break;
                    number += view_vehicle_headings[heading][0];
                    image_flags = view_vehicle_headings[heading][1];
                    break;
                case DISPLAY_STEPS_3:
                    number += view_foot_headings[heading][0] * 3;
                    number += view_foot_frames[unit->frame & 3];
                    image_flags = view_foot_headings[heading][1];
                    break;
                case DISPLAY_STEPS_4:
                    number += view_foot_headings[heading][0] * 4;
                    number += unit->frame & 3;
                    image_flags = view_foot_headings[heading][1];
                    break;
                case DISPLAY_STILL: image_flags = 0; break; /* EXACT */
                default: image_flags = 0; break;
                }
            } else {
                /* a negative frame selects one of the wreck images */
                number = kind->wreck_image + -unit->frame - 1; /* EXACT */
                image_flags = 0;
            }

            /* Draw it. A deviated unit has the colours of the Ordos. */
            image = image_for_house(
                number, unit->deviation ? HOUSE_ORDOS : unit_house(unit));
            if (unit->type != UNIT_SANDWORM && (unit->flags & UNIT_FLAG_BLINK))
                image_flags |= DRAW_REMAP;
            if (kind->flags & TYPE_BLUR) image_flags |= DRAW_WOBBLE;
            raster_draw(
                page_selected, image, x, y, WINDOW_MAP,
                image_flags | (DRAW_PALETTE | DRAW_IN_WINDOW | DRAW_CENTRED),
                view_house_colors, remap_light, 1);
            /* v1.07: only with the order to harvest and a frame not
             * below 0. v1.0 looks at the frame alone, which is enough
             * there. In v1.07 a damaged harvester smokes and its frame
             * runs then too (unit_update_all); without the new test it
             * would raise dust when it only crosses spice.
             * EXACT: the action is tested again. */
            if (unit->type == UNIT_HARVESTER &&
                unit->action == ACTION_HARVEST && unit->frame >= 0 &&
                (unit->action == ACTION_HARVEST ||
                 unit->action == ACTION_MOVE)) {
                /* A harvester at work on spice raises dust. */
                switch (Terrain_Type(tile)) {
                case LANDSCAPE_SPICE:
                case LANDSCAPE_THICK_SPICE:
                    /* 3 images for each of 5 headings.
                     * EXACT: the sum in three statements. */
                    number = unit->frame % 3;
                    number += 223; /* v1.07: v1.0 has 222 */
                    number += view_vehicle_headings[heading][0] * 3;
                    image = image_for_house(number, unit_house(unit));
                    raster_draw(page_selected, image,
                                x + view_dust_offsets[heading][0],
                                y + view_dust_offsets[heading][1], WINDOW_MAP,
                                view_vehicle_headings[heading][1] |
                                    (DRAW_IN_WINDOW | DRAW_CENTRED));
                    break;
                default: break; /* EXACT */
                }
            }

            /* The turret, or the weapon on the back of a launcher. */
            if (unit->frame >= 0 && kind->turret_image != -1) {
                int across, down;
                across = down = 0;
                image = 0; /* EXACT: set, though not used */
                number = kind->turret_image;
                /* a turret of its own turns apart from the body */
                heading = Facing_To_8(kind->flags & TYPE_TURRET
                                          ? unit->facing[1].current
                                          : unit->facing[0].current);
                switch (number) {
                /* v1.07: each number is 1 higher than in v1.0. */
                case 141: down = -2; break; /* sonic tank */
                case 146: down = -3; break; /* launcher, deviator */
                case 126:                   /* siege tank */
                    across = siege_tank_turret_offsets[heading][0];
                    down = siege_tank_turret_offsets[heading][1];
                    /* EXACT: with break the store is shared with the next
                     * case. */
                    goto placed;
                case 136: /* devastator */
                    across = devastator_turret_offsets[heading][0];
                    down = devastator_turret_offsets[heading][1];
                    break;
                default: break;
                }
            placed:
                image_flags = view_vehicle_headings[heading][1];
                number += view_vehicle_headings[heading][0];
                image = image_for_house(number, unit_house(unit));
                raster_draw(
                    page_selected, image, x + across, y + down, WINDOW_MAP,
                    image_flags |
                        (DRAW_PALETTE | DRAW_IN_WINDOW | DRAW_CENTRED),
                    view_house_colors);
            }

            if (unit->flags & UNIT_FLAG_SMOKING) {
                /* Smoke, images 180 to 182 in the order 0 1 2 1.
                 * v1.07: v1.0 has 179. */
                int smoke = unit->frame & 3;
                if (smoke == 3) smoke = 1;
                raster_draw(page_selected, sprites[smoke + 180], x, y - 14,
                            WINDOW_MAP, DRAW_IN_WINDOW | DRAW_CENTRED);
            }
            /* the mark of the selected unit */
            if (unit == selected_unit)
                raster_draw(page_selected, sprites[6], x, y, WINDOW_MAP,
                            DRAW_IN_WINDOW | DRAW_CENTRED);
        }
        map_ground_updates = 0;
    }

    /* The explosions. Their colour table is handed over without
     * DRAW_PALETTE, so raster_draw does not use it. */
    for (i = 0; i < EXPLOSION_POOL; i++) {
        Explosion far *effect = &effect_records[i];
        Image image;
        if (BIT(tile_dirty, (int)position_tile(effect->position)))
            effect->dirty = 1;
        if (!effect->stream) continue;
        if (effect->dirty == 0 && !force) continue;
        if (effect->image == 0) continue;
        effect->dirty = 0;
        tile = position_tile(effect->position);
        if ((map_records[tile].flags & TILE_UNVEILED) || editor_mode) {
            if (position_view_pixel(effect->position, &x, &y)) {
                image_flags = DRAW_IN_WINDOW | DRAW_CENTRED;
                image = image_for_house(effect->image, effect->owner);
                raster_draw(page_selected, image, x, y, WINDOW_MAP,
                            image_flags, view_house_colors);
            }
        }
    }

    /* Aircraft and shots in flight, chosen like the ground units. */
    if (map_air_updates || force || redraw) {
        PoolSearch find;
        Unit far *unit;
        UnitType far *kind;
        for (unit = unit_first(&find, -1, -1); unit; unit = unit_next(&find)) {
            int number, heading, step;
            Image image;
            if ((int)unit->index > SLOT_AIR_LAST) continue;
            if ((unit->flags & (UNIT_FLAG_REDRAW | OBJECT_OFF_MAP)) !=
                    UNIT_FLAG_REDRAW &&
                !force &&
                !BIT(tile_dirty, (int)position_tile(unit->position)))
                continue;
            unit->flags &= ~UNIT_FLAG_REDRAW;
            tile = position_tile(unit->position);
            if ((map_records[tile].flags & TILE_UNVEILED) == 0 && !editor_mode)
                continue;
            kind = &unit_types[unit->type];
            if (!position_view_pixel(unit->position, &x, &y)) continue;

            /* The image, by heading and frame. */
            number = kind->image;
            step = 0;
            heading = unit->facing[0].current;
            image_flags = DRAW_IN_WINDOW | DRAW_CENTRED;
            switch (kind->display) {
            case DISPLAY_STILL:
                if (unit->flags & UNIT_FLAG_LARGE) number++;
                break;
            case DISPLAY_DIRECTIONS:
                heading = Facing_To_8(heading);
                step = view_air_headings[heading][0];
                number += step;
                image_flags |= view_air_headings[heading][1];
                break;
            case DISPLAY_DIRECTIONS_16:
                heading = Facing_To_16(heading);
                step = view_air_headings_16[heading][0];
                number += step;
                image_flags |= view_air_headings_16[heading][1];
                break;
            case DISPLAY_WINGS:
                heading = Facing_To_8(heading);
                number += view_air_headings[heading][0] * 3;
                number += view_wing_frames[unit->frame & 3];
                image_flags |= view_air_headings[heading][1];
                break;
            default: image_flags = 0;
            }
            /* a rocket whose flame flickers, a carryall with a load */
            if ((kind->traits & TRAIT_FLICKERS) &&
                (unit->flags & UNIT_FLAG_FLICKER))
                number += 5;
            if (unit->type == UNIT_CARRYALL &&
                (unit->flags & UNIT_FLAG_LOADED))
                number += 3;

            /* Draw the shadow and then the aircraft or shot. */
            image = image_for_house(number, unit_house(unit));
            if (kind->flags & TYPE_SHADOW) /* drawn through remap_dark */
                raster_draw(page_selected, image, x + 1, y + 3, WINDOW_MAP,
                            (image_flags & ~DRAW_PALETTE) |
                                (DRAW_REMAP | DRAW_WOBBLE),
                            remap_dark, 1);
            if (kind->flags & TYPE_BLUR) image_flags |= DRAW_WOBBLE;
            raster_draw(page_selected, image, x, y, WINDOW_MAP,
                        image_flags | DRAW_PALETTE,
                        view_house_colors);
        }
        map_air_updates = 0;
    }

    /* All marks have been seen to. */
    if (redraw) {
        memset(tile_repaint, 0, sizeof(tile_repaint));
        memset(tile_dirty, 0, sizeof(tile_dirty));
    }

    /* The queued tiles of the minimap. The outline of the view is drawn
     * again when one of them lies on it. */
    if (minimap_queue_count) {
        int shown = 0, in_view = 0, old = PAGE_BACK;
        for (i = 0; i < minimap_queue_count; i++) {
            tile = minimap_queue[i];
            minimap_pending[tile >> 3] &= ~(1 << (tile & 7));
            if (!shown) {
                shown = 1;
                old = page_select(PAGE_BACK);
                mouse_hide_in_window(WINDOW_MINIMAP);
            }
            minimap_tile_draw(tile);
            if (!in_view && BIT(tile_outlined, tile)) in_view = 1;
        }
        if (in_view) minimap_outline_move(view_origin, 1);
        if (shown) {
            page_copy_rect(32, 136, 32, 136, 8, 64, page_selected,
                           PAGE_SCREEN);
            page_select(old);
            mouse_show_from_window();
        }
        if (minimap_queue_count == QUEUE) {
            /* It may have overflowed: refill it from the bits. */
            minimap_queue_count = 0;
            for (i = 0; i < MAP_TILES; i++) {
                if (BIT(minimap_pending, i)) {
                    minimap_queue[minimap_queue_count] = i;
                    minimap_queue_count++;
                    if (minimap_queue_count == QUEUE) break;
                }
            }
        } else
            minimap_queue_count = 0;
    }

    /* The line of text over the map, shown while the count of blinks is
     * odd: the words of a message that is not spoken (audio.c). Not
     * needed when its row has not changed.
     * v1.07: the test of last[] is always true now, for the array starts
     * at 0. So the text is drawn in every call. */
    if ((view_text_blinks & 1) && audio_voice_text &&
        (first[STRIP_ROW] <= STRIP_COLUMN + STRIP_TILES ||
         last[STRIP_ROW] >= STRIP_COLUMN || scrolled || force)) {
        text_format_draw(audio_voice_text, 112, 139, 15, 0,
                         TEXT_CENTRED | TEXT_FONT_DEFAULT | TEXT_OUTLINE);
        /* v1.07: v1.0 has 0 here and 1 for the column. The -1 does no
         * harm: page_copy_rect cuts it off. */
        first[STRIP_ROW] = STRIP_COLUMN - 1;
        last[STRIP_ROW] = VIEW_COLUMNS - 1;
    }

    /* To the screen: the whole window in random order after a change of
     * the screen, else the changed columns of each row. */
    if (redraw && !hidden) {
        if (map_shuffle) {
            mouse_hide_in_window(window_index);
            graphics_shuffled_copy(window_x, window_y, window_x, window_y,
                                   window_width, window_height, page_selected,
                                   PAGE_SCREEN);
            mouse_show_from_window();
            map_shuffle = 0;
        } else {
            int shown = 0;
            for (i = 0; i < VIEW_ROWS; i++) {
                if (scrolled) {
                    first[i] = 0;
                    last[i] = VIEW_COLUMNS - 1;
                }
                if (last[i] < first[i]) continue;
                x = first[i] << 1;
                y = (i << 4) + VIEW_TOP;
                width = (last[i] - first[i] + 1) << 1;
                height = 16;
                if (!shown) {
                    mouse_hide_in_window(window_index);
                    shown = 1;
                    unused_3348 = 0;
                }
                page_copy_rect(x, y, x, y, width, height, page_selected,
                               PAGE_SCREEN);
            }
            if (shown) mouse_show_from_window();
        }
    }
    page_select(old_page);
    window_select(old_window);
}

/* [05C2:157A] Paint the whole minimap.
 *
 *   direct  0: compose it on PAGE_BACK and copy it to the screen;
 *           nonzero: paint it on the current page */
void far minimap_draw(int direct)
{
    int page = 0, tile;

    if (!direct) page = page_select(PAGE_BACK);
    for (tile = 0; tile < MAP_TILES; tile++)
        minimap_tile_draw(tile);
    minimap_outline_move(view_origin, 1);
    if (!direct) {
        page_select(page);
        mouse_hide_in_window(WINDOW_MINIMAP);
        page_copy_rect(32, 136, 32, 136, 8, 64, PAGE_BACK, PAGE_SCREEN);
        mouse_show_from_window();
    }
}

/* [05C2:1605] Paint one tile of the minimap: a pixel at map scale 0, a
 * small image at the larger scales. Tiles outside the part of the map
 * that the scenario uses are left alone.
 *
 * Where the player has uncovered the tile and the radar is on (or in the
 * editor) it shows the unit on it, else the owner of a structure or
 * wall, else the kind of ground. Elsewhere it shows only structures of
 * the player, and black or the image of a mountain for the rest.
 *
 * sprites[31] and up are the images of the houses, two for each house:
 * one for each of the larger scales. Two more, 55 and 56, are the
 * sandworm. v1.07: these numbers are 5 higher than in v1.0.
 *
 * DEFECT: listed in original-defects-notes.txt. Tile 4096, one past the
 * map, is let through.
 * DEFECT: listed there as well. scale is never 0, so a tile under the
 * outline of the view is painted. */
void far minimap_tile_draw(int tile)
{
    int x, y, color = 12 /* black */, land;
    Unit far *unit;
    Structure far *building;
    int house;
    int sprite = -1, scale; /* scale: pixels to a tile, 1 to 3 */

    if (tile > MAP_TILES) return;
    x = tile_x(tile);
    y = tile_y(tile);
    scale = scenario.map_scale + 1;

    /* What the tile shows: a colour or a sprite. */
    if (!In_Radar(tile)) return;
    if (scale == 0 && BIT(tile_outlined, tile)) return;
    if (((map_records[tile].flags & TILE_UNVEILED) &&
         (player_house_record->flags & HOUSE_FLAG_RADAR)) ||
        editor_mode) {
        /* the player sees it: the ground first */
        land = Terrain_Type(tile);
        if (scale > 1)
            sprite = scenario.map_scale + landscapes[land].sprite - 1;
        else
            color = landscapes[land].color;
        if (landscapes[land].color == -1) { /* a structure or a wall */
            house = map_records[tile].flags & TILE_HOUSE;
            if (scale > 1)
                sprite = scale + house * 2 + 29;
            else
                color = house_info[house].color;
        }
        /* a unit hides both */
        unit = Cell_Unit(tile);
        if (unit) {
            if (scale > 1) {
                if (unit->type == UNIT_SANDWORM)
                    sprite = scale + 53;
                else
                    sprite = scale + unit_house(unit) * 2 + 29;
            } else {
                if (unit->type == UNIT_SANDWORM)
                    color = 255;
                else
                    color = house_info[unit_house(unit)].color;
            }
        }
    } else {
        /* no radar, or fog */
        building = Cell_Building(tile);
        if (building && building->owner == player_house) {
            if (scale > 1)
                sprite = scale + building->owner * 2 + 29;
            else
                color = house_info[building->owner].color;
        } else {
            if (scale > 1)
                sprite = scenario.map_scale +
                         landscapes[LANDSCAPE_MOUNTAIN].sprite - 1;
            else
                color = 12;
        }
    }

    /* Draw it at its place in the used part of the map. */
    x -= map_bounds[scenario.map_scale].x;
    y -= map_bounds[scenario.map_scale].y;
    if (sprite != -1) {
        x *= scenario.map_scale + 1;
        y *= scenario.map_scale + 1;
        raster_draw(page_selected, sprites[sprite], x, y, WINDOW_MINIMAP,
                    DRAW_IN_WINDOW);
    } else
        pixel_write(x + 256, y + 136, color);
    minimap_paint_count++;
}

/* [05C2:189D] Look up an image. If it carries a table of 16 colours,
 * copy that to view_house_colors in the colours of a house: 90h..98h
 * move up by 16 for each house number.
 *
 *   returns  the image, or null for a number without one
 *
 * DEFECT: listed in original-defects-notes.txt for v1.0. The number 355
 * passes, but sprites has the entries 0..354.
 * ORIGINAL: the end mark FFh is never seen, because every colour above
 * 98h has gone to store before; all 16 colours are copied. */
Image far image_for_house(int number, int house)
{
    Image image;
    int shift;
    Byte far *from, far *to;

    if (number > 355) return 0; /* v1.07: v1.0 has 354 */
    image = sprites[number];
    if (!image) return 0;
    if (sprite_flags_get(image) & SPRITE_HAS_PALETTE) {
        from = image;
        from += 10; /* EXACT; the colours follow the header */
        to = view_house_colors;
        shift = house << 4;
        /* copy 16 colours from `from` to `to`, moving 90h..98h by shift */
        /* clang-format off */
        asm push ds
        asm push es
        asm push di
        asm push si
        asm push ax
        asm push bx
        asm push cx
        asm lds si,from
        asm les di,to
        asm mov bx,shift
        asm mov cx,16
next:
        asm lodsb
        asm cmp al,90h
        asm jl store
        asm cmp al,98h
        asm jg store
        asm cmp al,0ffh
        asm je done
        asm add al,bl
store:
        asm stosb
        asm loop next
done:
        asm pop cx
        asm pop bx
        asm pop ax
        asm pop si
        asm pop di
        asm pop es
        asm pop ds
        /* clang-format on */
    }
    return image;
}

/* [05C2:194B] Where a position of the map lies in the map window, in
 * pixels from its corner. It counts from view_wanted.
 *
 *   to_x, to_y  receive the place; null is allowed
 *   returns     0 when it is more than 16 pixels outside the window */
int far position_view_pixel(Position position, int far *to_x, int far *to_y)
{
    int x, y;

    /* x = low word / 16 - column of the view * 16; y the same from the
     * high word and the row */
    /* clang-format off */
    asm mov cl,4
    asm mov ax,word ptr position
    asm shr ax,cl
    asm mov bx,view_wanted
    asm and bx,3fh
    asm shl bx,cl
    asm sub ax,bx
    asm mov x,ax
    asm mov cl,4
    asm mov ax,word ptr position+2
    asm shr ax,cl
    asm mov bx,view_wanted
    asm and bx,0fc0h
    asm mov cl,2
    asm shr bx,cl
    asm sub ax,bx
    asm mov y,ax
        /* clang-format on */
        if (to_x) *to_x = x;
    if (to_y) *to_y = y;
    if (x < -16 || x > 240 + 16 || y < -16 || y > 160 + 16) return 0;
    return 1;
}
