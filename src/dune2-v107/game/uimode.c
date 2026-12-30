/* The input mode of the screen: changing it, the two clock switches, and
 * the callback of the help button.
 *
 * Overlay with the stub segment 32E8 (directory row 202), 0000..03ED,
 * no data of its own. One original source file; the names are assigned,
 * not historical.
 *
 * Main data
 *   ui_mode         the input mode in force, UI_MODE_...
 *   ui_mode_wanted  the mode the main loop enters next; the change sets
 *                   both
 *   screen_states   what the screen shows in each mode (ScreenState,
 *                   gui.h; globals.c)
 *
 * What the mode numbers mean shows in ui_state_transition and in the
 * routines that ask for them:
 *   UI_MODE_OFF     another screen is up: briefing, results, the factory
 *                   window
 *   UI_MODE_TARGET  the next click on the map is the target of an order
 *                   (unit_action_button) or of a missile
 *                   (palace_activate)
 *   UI_MODE_PLACE   a finished structure is being placed
 *                   (ui_build_button)
 *   UI_MODE_UNIT    selected_unit is set
 *   UI_MODE_IDLE    no unit is selected; the panel shows the structure
 *                   on the selected tile
 *   UI_MODE_EDITOR  entered at the start when editor_mode is set, and
 *                   by victory_controls_key, which nothing calls
 *   UI_MODE_VICTORY no routine asks for it; its widgets are those of
 *                   victory.c
 *   UI_MODE_INTRO   while the introduction runs
 *
 * Build: bcc -ml -y -i64. */
#include <string.h>
#include "dune2.h"

/* The public routines of this file.
 * EXACT: declared in front of the declaration headers; the entries of the
 * overlay are numbered in this order. */
unsigned far clock_game_enable(unsigned enabled);
unsigned far clock_ui_enable(unsigned enabled);
int far ui_state_transition(register int state);
int far help_run(Widget far *widget);

#include "g_data.h"
#include "g_flow.h"
#include "g_units.h"
#include "g_struct.h"
#include "g_tiles.h"
#include "g_view.h"
#include "g_widget.h"
#include "g_mentat.h"
#include "g_sounds.h"
#include "e_data.h"
#include "e_video.h"
#include "e_text.h"
#include "e_input.h"
#include "e_time.h"

/* [32E8:0000] Let the game clock (clock_game_ticks) run, or stop it.
 *
 * ORIGINAL: the result is the state of the clock flag after the one that
 * changes, not the old state of the game clock (clockbit.c). */
unsigned far clock_game_enable(unsigned enabled)
{
    register unsigned result; /* EXACT: the local */
    if (enabled)
        result = clock_flag_set(CLOCK_FLAG_GAME);
    else
        result = clock_flag_clear(CLOCK_FLAG_GAME);
    return result;
}

/* [32E8:0028] Let the interface clock (clock_ui_ticks) run, or stop it.
 *
 * ORIGINAL: the result is the state of the game clock (clockbit.c). */
unsigned far clock_ui_enable(unsigned enabled)
{
    register unsigned result;
    if (enabled)
        result = clock_flag_set(CLOCK_FLAG_UI);
    else
        result = clock_flag_clear(CLOCK_FLAG_UI);
    return result;
}

/* [32E8:0050] Change the input mode: leave the old one, show the window
 * and the widgets of the new one and draw the side panel.
 *
 *   state    UI_MODE_...; UI_MODE_UNIT without a selected unit is taken
 *            as UI_MODE_IDLE
 *   returns  0 always
 *
 * UI_MODE_IDLE drops the selected unit. Nothing else happens when the
 * mode is in force already, unless its always_apply is set. The game
 * clock stands still during the change; it runs again (as far as
 * game_clock_enabled lets it) in the four modes of the map screen only.
 * The whole screen is drawn again when the old mode has leave_fade and
 * the new one has enter_fade. */
int far ui_state_transition(register int state)
{
    int previous;
    int page;
    Widget far *widget;
    Byte far *ids;

    if (state == UI_MODE_UNIT && !selected_unit) state = UI_MODE_IDLE;
    if (state == UI_MODE_IDLE && selected_unit) selected_unit = 0; /* EXACT */
    page = page_select(PAGE_BACK);
    if (ui_mode != state || screen_states[state].always_apply) {
        /* Leave the old mode: give the selection back or drop it. */
        previous = ui_mode;
        clock_game_enable(0);
        ui_mode = state;
        ui_mode_wanted = state;
        ui_held_ignored = 1; /* until the next press of a mouse button */
        switch (previous) {
        case UI_MODE_TARGET:
        case UI_MODE_PLACE:
            tile_select(selection_saved_tile);
            /* fall through */
        case UI_MODE_IDLE:
            cursor_map_shape = 0;
            message_bar_update(0, MESSAGE_CLEAR); /* clear the message bar */
            break;
        case UI_MODE_UNIT:
            if (selected_unit && state != UI_MODE_UNIT &&
                state != UI_MODE_TARGET) {
                Unit_Mark(MARK_REDRAW, selected_unit);
                selected_unit = 0;
            }
            break;
        case UI_MODE_OFF: /* EXACT: this label and the default */
        default: break;
        }
        /* Back to the map from another screen: draw everything. */
        if (screen_states[previous].leave_fade &&
            screen_states[state].enter_fade) {
            view_redraw_all = 1;
            map_shuffle = 1; /* the map appears in random pieces */
            screen_redraw(0);
        }
        /* The window and the widgets of the new mode. */
        window_select(screen_states[state].window);
        if (window_index) window_draw(window_index, 0, 0);
        if (state != UI_MODE_OFF) {
            /* Enable the widgets of the mode, disable all others. */
            widget = player_ui_list;
            ids = screen_states[state].widgets; /* the count comes first */
            while (widget) {
                widget->state &= ~WIDGET_STATE_SELECTED;
                widget->flags |= WIDGET_DISABLED;
                if (memchr(ids + 1, widget->id, ids[0]))
                    widget->flags &= ~WIDGET_DISABLED;
                ui_widget_draw(widget);
                widget = widget->next;
            }
            ui_list_draw(player_ui_list);
            message_bar_redraw = 1;
        }
        /* The side panel, the pointer and the game clock. */
        switch (ui_mode) {
        case UI_MODE_UNIT:
            clock_game_enable(game_clock_enabled);
            panel_draw(1);
            break;
        case UI_MODE_TARGET:
            selection_saved_tile = selected_tile;
            panel_draw(1);
            cursor_map_shape = 5;
            clock_game_enable(game_clock_enabled);
            break;
        case UI_MODE_PLACE:
            unit_select(0);
            panel_draw(1);
            selection_resize(structure_types[placement_type].layout);
            clock_game_enable(game_clock_enabled);
            break;
        case UI_MODE_IDLE:
            panel_draw(1);
            clock_game_enable(game_clock_enabled);
            break;
        case UI_MODE_OFF:
            if (previous != UI_MODE_INTRO) {
                cursor_shape = 0;
                mouse_sprite_update(0, 0, sprites[0]);
            }
            window_select(screen_states[state].window);
            break;
        default: break; /* EXACT */
        }
    }
    page_select(page);
    return 0;
}

/* [32E8:0345] Callback of the help button: silence the voices, show the
 * help screen with the briefing music of the player's house, then load
 * the images of the game again, redraw the screen and start other
 * music. */
int far help_run(Widget far *widget)
{
    /* v1.07: the plain pointer, also while an order waits for a tile. */
    cursor_shape = 0;
    mouse_sprite_update(0, 0, sprites[0]);
    audio_voice_request(VOICE_SILENCE);
    driver_sample_play(0);
    audio_sequence_select(house_info[player_house].brief);
    initialize_icons_discard();
    sprite_files_load(SPRITES_MENTAT, SLOT_SPRITES, sprites);
    /* v1.07: the game clock stands while the help screen is open. */
    clock_game_enable(0);
    help_open(0);
    clock_game_enable(1);
    driver_sequence_play(SEQUENCE_FADE);
    sprite_files_load(SPRITES_GAME, SLOT_SPRITES, sprites);
    initialize_icons();
    message_bar_redraw = 1;
    screen_redraw(0);
    audio_sequence_select(random_range(0, 5) + MUSIC_IDLE_1);
    return 1;
}
