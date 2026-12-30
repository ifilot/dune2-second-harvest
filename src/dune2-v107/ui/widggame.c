/* The callbacks of the widgets of the game screen: what a click on the
 * map, the radar, the scroll borders and the buttons of the side panel
 * does, and the routines that draw those buttons.
 *
 * Resident segment 08C1 (directory row 9), 0003..127F. One original
 * source file; the names are assigned, not historical. The bytes
 * 08C1:0000..0002 are the end of the last routine of row 8.
 *
 * Main data
 *   widget_descriptors  (widgdata.c) gives each widget of the game screen
 *                       its number, place and callback
 *   ui_mode             what a click on the map means: UI_MODE_...
 *   order_unit, order_action        the order that waits for its target
 *   missile_unit                    the palace missile that waits for one
 *   placement_structure, _type, _result     the structure to be placed
 *   selected_unit, selected_tile    what the side panel is about
 *   panel_button_text   text number on the build button, which also says
 *                       what the button does (panel_button_text_set)
 *
 * How the routines relate
 *   None calls another. The scan of the widget list (widget.c) calls
 *   ui_map_input for the map, the radar, the borders and the rest of the
 *   screen, and ui_selection_center, ui_cancel_button, ui_build_button,
 *   ui_selection_icon_button and ui_repair_button for the buttons.
 *   ui_widget_draw calls the three ..._draw routines, which widget_create
 *   (gameinit.c) puts into the widgets.
 *
 * Build: bcc -ml -y. */

#include <stdio.h>
#include "dune2.h"
#include "g_data.h"
#include "g_flow.h"
#include "g_units.h"
#include "g_struct.h"
#include "g_houses.h"
#include "g_tiles.h"
#include "g_view.h"
#include "g_widget.h"
#include "g_menus.h"
#include "g_sounds.h"
#include "e_data.h"
#include "e_video.h"
#include "e_input.h"
#include "e_time.h"

#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define MIN(a, b) ((a) > (b) ? (b) : (a))
#define BOUNDS map_bounds[scenario.map_scale]

/* clang-format off */

/* The numbers of the widgets that call ui_map_input: the four borders,
 * the view, the radar, and the whole screen for what is left. */
enum { TOP = 39, RIGHT, LEFT, BOTTOM, VIEW, MINIMAP, OTHER };

/* clang-format on */

/* The initialized data of this file, DS:2E36..2E55. */
long cursor_tick = 0; /* [DS:2E36] game tick of the last cursor change */
long scroll_tick = 0; /* [DS:2E3A] game tick of the last border scroll */

/* [DS:2E3E] The hot spots of the cursors, by cursor shape: 0 elsewhere,
 * 1 to 4 up, right, down and left, 5 the target. */
Offset cursor_hotspots[6] = {{0, 0}, {5, 0}, {8, 5}, {5, 8}, {0, 5}, {8, 8}};

/* [08C1:0003] A click on the title of the side panel: centre the
 * view on the unit or structure on the selected tile and select it. */
int far ui_selection_center(Widget far *widget)
{
    Object far *item;
    int tile;

    item = Cell_Object(selected_tile);
    if (item) {
        tile = position_tile(item->position);
        Center_Map(tile);
        tile_select(tile);
    }
    return 0;
}

/* [08C1:004D] The mouse on the map view, the radar, a scroll border or any
 * other part of the screen. Called while the pointer is there, with or
 * without a button.
 *
 * - It sets the cursor that belongs to the place.
 * - A border scrolls the view: at once for a button, else when more
 *   than 10 ticks have passed since the last step.
 * - The pointer is turned into a map tile. A press there gives the
 *   waiting order or launches the missile (UI_MODE_TARGET), puts the
 *   structure down (UI_MODE_PLACE), or selects what is on the view.
 * - A press or a held button on the radar centres the view.
 * - Without a press the frame of the structure to place follows the
 *   pointer.
 *
 *   returns  always 1, which ends the scan of the widget list
 *
 * DEFECT: the voice for an attack on a unit of the own house is never
 * heard: `encoded` is a tile reference, and reference_unit gives null for
 * one.
 * DEFECT: when no harvester can be delivered for a new refinery,
 * unit_deliver has already added one to House.harvesters if that was 0,
 * and one more is added here. */
int far ui_map_input(Widget far *widget)
{
    int direction;
    int cursor;
    int primary;
    int secondary;
    int x;
    int y;
    int tile;

    /* The cursor of the place. */
    cursor = cursor_shape;
    switch (widget->id) {
    case OTHER: cursor = 0; break;
    case VIEW:
    case MINIMAP: cursor = cursor_map_shape; break;
    case TOP: cursor = 1; break;
    case RIGHT: cursor = 2; break;
    case LEFT: cursor = 4; break;
    case BOTTOM: cursor = 3; break;
    default: break; /* EXACT */
    }

    if (cursor != cursor_shape) {
        cursor_tick = clock_game_ticks;
        mouse_sprite_update(cursor_hotspots[cursor].x,
                            cursor_hotspots[cursor].y, sprites[cursor]);
        cursor_shape = cursor;
    }

    if (widget->id == OTHER) return 1;

    /* primary: a button went down. secondary: one is held; that does not
     * count after a change of ui_mode until the next press. */
    primary = 0;
    secondary = 0;
    if (widget->state & WIDGET_PRESS) {
        primary = 1;
        ui_held_ignored = 0;
    } else if ((widget->state & WIDGET_HELD) && !ui_held_ignored) {
        secondary = 1;
    }

    /* The direction of a border: 0 up, then clockwise. */
    direction = -1; /* EXACT: set again by the default */
    switch (widget->id) {
    case LEFT: direction = 6; break;
    case RIGHT: direction = 2; break;
    case TOP: direction = 0; break;
    case BOTTOM: direction = 4; break;
    default: direction = -1; break;
    }

    /* Without a button: only 20 ticks after the cursor changed, and only
     * with the scroll option on, or, when DUNE.CFG says that a mouse is
     * used, while a target or a place is asked for. */
    if (direction != -1) {
        if ((scroll_tick + 10 < clock_game_ticks &&
             cursor_tick + 20 < clock_game_ticks &&
             (game_options.scroll ||
              (game_config.mouse == 1 && ui_mode != UI_MODE_IDLE &&
               ui_mode != UI_MODE_UNIT))) ||
            primary || secondary) {
            scroll_tick = clock_game_ticks;
            view_scroll(direction);
        }
        return 1;
    }

    /* The tile under the pointer, or where the button went down. */
    if (primary) {
        x = mouse_click_x;
        y = mouse_click_y;
    } else {
        x = mouse_x;
        y = mouse_y;
    }

    switch (widget->id) {
    case VIEW:
        /* The view starts at pixel row 40; a tile has 16 pixels. */
        x = x / 16; /* EXACT: not x /= 16 */
        y = (y - 40) / 16;
        x += tile_x(view_origin);
        y += tile_y(view_origin);
        break;
    case MINIMAP:
        /* The radar starts at 256, 136 and shows a tile with map_scale + 1
         * pixels a side. */
        x = MAX(x, 256);
        x = BOUNDS.x + (x - 256) / (scenario.map_scale + 1);
        x = MIN(BOUNDS.x + BOUNDS.width - 1, x);
        y = MAX(y, 136);
        y = BOUNDS.y + (y - 136) / (scenario.map_scale + 1);
        y = MIN(BOUNDS.y + BOUNDS.height - 1, y);
        break;
    }
    tile = tile_pack(x, y);

    /* The target of the missile or of the waiting order. */
    if (primary && ui_mode == UI_MODE_TARGET) {
        int action;
        int encoded;

        message_bar_update(0, MESSAGE_CLEAR);
        if (missile_unit) {
            missile_launch(tile);
            return 1;
        }

        /* Give the order: what the unit was doing is dropped. */
        action = order_action;
        object_unpair((Object far *)order_unit);
        order_unit->target_attack = 0;
        order_unit->target_move = 0;
        order_unit->route[0] = -1;
        /* Moving and harvesting go to the very tile, the others to a unit
         * near it (pick_tile). */
        if (action != ACTION_MOVE && action != ACTION_HARVEST)
            encoded = reference_make(pick_tile(tile), REFERENCE_TILE);
        else
            encoded = reference_make(tile, REFERENCE_TILE);
        unit_set_action(order_unit, action);

        switch (action) {
        case ACTION_MOVE: unit_set_goal(order_unit, encoded); break;
        case ACTION_HARVEST: order_unit->target_move = encoded; break;
        default: {
            Unit far *target;

            unit_set_target(order_unit, encoded);
            target = reference_unit(order_unit->target_attack);
            if (target) target->blink = 8;
            break;
        }
        }

        /* The answer of the unit: a sound effect without a voice driver,
         * the words that go with the order for foot units, one of two
         * others for the rest. */
        if (!driver_selected_sample) {
            driver_sequence_play(EFFECT_ACKNOWLEDGE);
        } else if (unit_types[order_unit->type].movement == MOVEMENT_FOOT) {
            if (action == ACTION_ATTACK && reference_unit(encoded) &&
                reference_unit(encoded)->owner == order_unit->owner)
                audio_voice_play(VOC_OK);
            else
                audio_voice_play(action_types[action].voice);
        } else {
            audio_voice_play((random_next() & 1) ? VOC_AFFIRM : VOC_REPORT3);
        }

        order_unit = 0;
        order_action = -1;
        ui_state_transition(UI_MODE_UNIT);
        return 1;
    }

    /* The place of the waiting structure: the selected tile, which the
     * pointer has moved (end of this routine). */
    if (primary && ui_mode == UI_MODE_PLACE) {
        StructureType far *type;
        Unit far *harvester;
        Structure far *builder;

        type = &structure_types[placement_type];
        if (structure_place(placement_structure, selected_tile)) {
            audio_effect_play(EFFECT_PLACEMENT, 0);
            if (placement_structure->type == STRUCTURE_PALACE)
                house_get(placement_structure->owner)->location =
                    placement_structure->position;
            /* A new refinery comes with a harvester. checks_suspended lets
             * the house have it above its limit of units. */
            if (placement_type == STRUCTURE_REFINERY && !checks_suspended) {
                checks_suspended++;
                harvester =
                    unit_deliver(player_house, UNIT_HARVESTER,
                                 reference_make(placement_structure->index,
                                                REFERENCE_STRUCTURE));
                checks_suspended--;
                if (!harvester)
                    player_house_record->harvesters++;
                else
                    harvester->origin = reference_make(
                        placement_structure->index, REFERENCE_STRUCTURE);
            }
            ui_state_transition(UI_MODE_IDLE);
            /* If the yard can no longer build its last product, -2 chooses
             * the first one it can. */
            builder = Cell_Building(selection_saved_tile);
            if (builder &&
                !(structure_options(builder) & NEEDS(builder->product)))
                structure_request(builder, REQUEST_FIRST);
            placement_type = -1;
            placement_structure = 0;
            placement_result = 0;
            hint_show(type->hint_text, type->icon);
            /* The power may have changed: switch the radar on or off, and
             * say so when it is too little for an outpost. */
            Toggle_Radar(player_house);
            if (player_house_record->power_available <
                    player_house_record->power_required &&
                (player_house_record->structures & NEEDS(STRUCTURE_OUTPOST)))
                message_bar_update(
                    text_string(STR_NOT_ENOUGH_POWER_FOR_RADAR), 3);
        } else {
            /* It does not fit there: say so and go on asking. */
            audio_effect_play(EFFECT_PLACEMENT_REFUSED, 0);
            if (placement_type == STRUCTURE_SLAB ||
                placement_type == STRUCTURE_SLAB4) {
                message_bar_update(
                    text_string(STR_CAN_NOT_PLACE_FOUNDATION), 2);
            } else {
                hint_show(HINT_STRUCTURES_MUST_BE_PLACED, -1);
                sprintf(text_buffer, text_string(STR_CAN_NOT_PLACE_HERE),
                        text_string(type->label_text));
                message_bar_update(text_buffer, 2);
            }
        }
        return 1;
    }

    /* Select the unit or structure at or near the tile, unless it is under
     * fog. The right button also centres the view. */
    if (primary && widget->id == VIEW) {
        int position;

        if (editor_mode)
            position = tile;
        else
            position = pick_tile(tile);
        if ((map_records[position].overlay != fog_image || editor_mode) &&
            (Cell_Object(position) || editor_mode)) {
            tile_select(position);
            unit_describe(selected_unit);
        }
        if (widget->state & WIDGET_RIGHT_PRESS) Center_Map(tile);
        return 1;
    }

    /* On the radar: centre the view there. */
    if ((primary || secondary) && widget->id == MINIMAP) {
        Center_Map(tile);
        return 1;
    }

    /* ORIGINAL: this has no effect, tile_select returns at once in this
     * mode. */
    if (ui_mode == UI_MODE_TARGET) {
        tile_select(pick_tile(tile));
        return 1;
    }
    /* Without a press the frame of the structure goes to the pointer. */
    if (ui_mode == UI_MODE_PLACE) {
        tile_select(tile);
        return 1; /* EXACT */
    }
    return 1;
}

/* The end of a draw routine: when the caller had the screen page selected
 * (page is 0), copy the widget with its border from the page it was
 * composed on to the screen, and select the screen page again. */
/* clang-format off */
#define COPY_WIDGET \
    if (!page) { \
        mouse_hide_in_area(x - 1, y - 1, x + width + 1, y + height + 1); \
        rectangle_copy(x - 1, y - 1, x - 1, y - 1, \
                       width + 2, height + 2, PAGE_BACK, PAGE_SCREEN); \
        mouse_show_from_area(); \
        page_select(PAGE_SCREEN); \
    }
/* clang-format on */

/* [08C1:0840] Draw the build button of the structure on the selected tile:
 * a picture of the product or the palace weapon, and the text that says
 * what a click does or how far the work is. Nothing is drawn without a
 * structure there. The shortcut becomes the first letter of the text;
 * while work or an upgrade goes on, that of "On hold". */
void far ui_build_draw(Widget far *widget)
{
    int icon;
    Structure far *item;
    int page;
    int pressed;
    int x, y, width, height;
    int color;
    int percent;

    icon = 0;
    percent = 0;
    if (!widget) return;
    item = Cell_Building(selected_tile);
    if (!item) return;
    panel_button_text_set();
    page = page_selected;
    if (!page) page_select(PAGE_BACK);

    /* The frame: raised, or flat while it is pressed. */
    pressed = (widget->state & WIDGET_STATE_DRAWN_PRESSED) != 0;
    x = widget->x;
    y = widget->y;
    width = widget->width;
    height = widget->height;
    border_draw(x - 1, y - 1, x + width, y + height, 12);
    bevel_draw(x, y, width, height, !pressed, 1);

    /* The picture of the product, or of the weapon of the palace. */
    switch (panel_button_text) {
    case PANEL_TEXT_PLACE:
    case PANEL_TEXT_COMPLETED:
    case PANEL_TEXT_ON_HOLD:
    case PANEL_TEXT_BUILD:
    case PANEL_TEXT_PROGRESS:
        if (item->type == STRUCTURE_CONSTRUCTION_YARD) {
            /* v1.07: picture numbers 5 higher, here and below. */
            raster_draw(page_selected, sprites[63], x + 37, y + 5, 0,
                        DRAW_REMAP, remap_dark, pressed << 1);
            {
                /* The size of the structure, as a grid of small squares,
                 * from its layout. */
                int column, row, step;
                StructureType far *type;
                void far *cell;

                cell = sprites[24];
                step = sprite_width(cell) + 1;
                type = &structure_types[item->product];
                for (row = layout_sizes[type->layout].height - 1; row >= 0;
                     row--)
                    for (column = layout_sizes[type->layout].width - 1;
                         column >= 0; column--)
                        raster_draw(page_selected, cell,
                                    x + column * step + 38, y + row * step + 6,
                                    0, 0);
            }
            icon = structure_types[item->product].icon;
        } else {
            /* EXACT: the end of a block after this store. */
            do {
                icon = unit_types[item->product].icon;
            } while (0);
        }
        break;
    case PANEL_TEXT_LAUNCH: icon = 30; break;
    case PANEL_TEXT_FREMEN: icon = 94; break;
    case PANEL_TEXT_SABOTEUR: icon = 96; break;
    case PANEL_TEXT_UPGRADING:
    default: icon = 0; break;
    }
    if (icon)
        raster_draw(page_selected, sprites[icon], x + 2, y + 2, 0, DRAW_REMAP,
                    remap_dark, pressed);

    /* The part of the build time that is done, in percent. countdown is
     * what is left, in 1/256.
     * ORIGINAL: a repair bay never shows this text (panel_button_text_set),
     * so its branch is not reached. */
    if (panel_button_text == PANEL_TEXT_PROGRESS) {
        int time;

        if (item->type == STRUCTURE_CONSTRUCTION_YARD)
            time = structure_types[item->product].build_time;
        else if (item->type == STRUCTURE_REPAIR)
            time = unit_types[linked_unit((Object far *)item)->type]
                       .build_time;
        else
            time = unit_types[item->product].build_time;
        percent = Fixed_To_Cardinal(
            100,
            Cardinal_To_Fixed(time, time - ((item->countdown + 255) >> 8)));
    }

    /* The text, and the shortcut that goes with it. */
    if (pressed)
        color = 14;
    else
        color = 15;

    if (panel_button_text == PANEL_TEXT_UPGRADING) {
        percent = 100 - item->upgrade_left;
        text_format_draw(text_string(panel_button_text), x + 1,
                         y + height - 19, color, 0,
                         TEXT_FONT_SMALL | TEXT_SHADOW, percent);
        widget->shortcut = ui_shortcut_translate(
            *text_string(PANEL_TEXT_ON_HOLD));
    } else {
        /* ORIGINAL: the test for PANEL_TEXT_UPGRADING always fails here.
         * Colour 0xef blinks (palette_animate). */
        text_format_draw(
            text_string(panel_button_text), x + (width >> 1),
            y + height - 9 -
                (panel_button_text == PANEL_TEXT_UPGRADING ? 10 : 0),
            panel_button_text == PANEL_TEXT_PLACE ? 0xef : color, 0,
            TEXT_CENTRED | TEXT_FONT_SMALL | TEXT_SHADOW, percent);
        widget->shortcut = ui_shortcut_translate(
            *text_string(panel_button_text));
    }
    if (panel_button_text == PANEL_TEXT_PROGRESS)
        widget->shortcut = ui_shortcut_translate(
            *text_string(PANEL_TEXT_ON_HOLD));
    COPY_WIDGET
}

/* [08C1:0CD8] Draw the picture of the selected unit, or else of the
 * structure on the selected tile, as a button.
 *
 * DEFECT: with neither it returns after it selected PAGE_BACK, and that
 * page stays selected. */
void far ui_selection_icon_draw(Widget far *widget)
{
    int icon;
    Structure far *item;
    int page;
    int pressed;
    int x, y, width, height;

    if (!widget) return;
    page = page_selected;
    if (!page) page_select(PAGE_BACK);
    if (selected_unit) {
        icon = unit_types[selected_unit->type].icon;
    } else {
        item = Cell_Building(selected_tile);
        if (item)
            icon = structure_types[item->type].icon;
        else /* EXACT: not the return first */
            return;
    }
    pressed = (widget->state & WIDGET_STATE_DRAWN_PRESSED) != 0;
    x = widget->x;
    y = widget->y;
    width = widget->width;
    height = widget->height;
    border_draw(x - 1, y - 1, x + width, y + height, 12);
    raster_draw(page_selected, sprites[icon], x, y, 0, DRAW_REMAP, remap_dark,
                pressed);
    bevel_draw(x, y, width, height, !pressed, 0);
    COPY_WIDGET
}

/* [08C1:0E75] Draw a button with a text, and make the first letter of the
 * text its shortcut. */
void far ui_text_button_draw(Widget far *widget)
{
    int page;
    int pressed;
    int selected;
    int color;
    int x, y, width, height;
    int string;

    if (!widget) return;
    page = page_selected;
    if (!page) page_select(PAGE_BACK);
    string = widget->text;
    selected = (widget->state & WIDGET_STATE_SELECTED) != 0;
    pressed = (widget->state & WIDGET_STATE_DRAWN_PRESSED) != 0;
    x = widget->x;
    y = widget->y;
    width = widget->width;
    height = widget->height;
    border_draw(x - 1, y - 1, x + width, y + height, 12);
    bevel_draw(x, y, width, height, !pressed, 1);
    if (pressed) {
        color = 14;
    } else {
        if (selected)
            color = 6;
        else
            color = 15;
        if (string == STR_REPAIR) color = 0xef; /* blinks */
    }
    text_format_draw(text_string(string), x + (width >> 1), y + 1, color, 0,
                     TEXT_CENTRED | TEXT_FONT_SMALL | TEXT_SHADOW);
    widget->shortcut = ui_shortcut_translate(*text_string(string));
    COPY_WIDGET
}

/* [08C1:100F] The cancel button: give up the placement of a structure or
 * the order that waits for a target. The structure goes back into the
 * construction yard, or is freed if the yard is gone. Returns 1. */
int far ui_cancel_button(Widget far *widget)
{
    Structure far *builder;

    if (placement_type != -1) {
        builder = Cell_Building(selection_saved_tile);
        if (builder)
            builder->link = placement_structure->index;
        else
            structure_free(placement_structure);
        placement_structure = 0;
        placement_type = -1;
        ui_state_transition(UI_MODE_IDLE);
        placement_result = 0;
    }
    if (order_unit) {
        order_unit = 0;
        order_action = -1;
        cursor_shape = 0;
        mouse_sprite_update(0, 0, sprites[0]);
        ui_state_transition(UI_MODE_UNIT);
    }
    return 1;
}

/* [08C1:10CA] A click on the button that ui_build_draw draws: do what its
 * text says. Returns 0.
 *
 * ORIGINAL: the structure is used without a test for null. */
int far ui_build_button(Widget far *widget)
{
    Structure far *item;
    Structure far *finished;

    item = Cell_Building(selected_tile);
    switch (panel_button_text) {
    case PANEL_TEXT_PLACE: /* take it out of the yard */
        if (item->type == STRUCTURE_CONSTRUCTION_YARD) {
            /* EXACT: finished, a copy. */
            finished = structure_by_index(item->link);
            placement_structure = finished;
            placement_type = item->product;
            placement_result = structure_site(selection_shown_tile,
                                              placement_type);
            selection_saved_tile = selected_tile;
            item->link = -1;
            ui_state_transition(UI_MODE_PLACE);
        }
        break;
    case PANEL_TEXT_PROGRESS: /* put on hold */
        item->flags |= STRUCTURE_FLAG_ON_HOLD;
        break;
    case PANEL_TEXT_ON_HOLD: /* resume */
        item->flags &= ~(STRUCTURE_FLAG_REPAIRING | STRUCTURE_FLAG_ON_HOLD);
        item->events &= ~STRUCTURE_EVENT_UPGRADING;
        break;
    case PANEL_TEXT_BUILD: /* start building */
        structure_request(item, item->product);
        break;
    case PANEL_TEXT_LAUNCH: /* use the weapon of the palace */
    case PANEL_TEXT_FREMEN:
    case PANEL_TEXT_SABOTEUR: palace_activate(item); break;
    default: break; /* EXACT */
    }
    return 0;
}

/* [08C1:11B8] A click on the picture of the selection: show the name of the
 * selected unit in the message bar, or open the order window of the
 * factory on the selected tile (structure_request with -1). Returns 0. */
int far ui_selection_icon_button(Widget far *widget)
{
    StructureType far *type;
    Structure far *item;

    if (selected_unit) {
        unit_describe(selected_unit);
    } else {
        item = Cell_Building(selected_tile);
        if (item) {
            type = &structure_types[item->type];
            if (type->flags & TYPE_FACTORY)
                structure_request(item, REQUEST_WINDOW);
        }
    }
    return 0;
}

/* [08C1:122D] The repair and upgrade button: start or stop (-1) the repair
 * of the structure on the selected tile; if that changes nothing, start or
 * stop its upgrade. Returns 0. */
int far ui_repair_button(Widget far *widget)
{
    Structure far *item;

    item = Cell_Building(selected_tile);
    if (!structure_repair(item, -1, widget))
        structure_upgrade(item, -1, widget);
    return 0;
}
