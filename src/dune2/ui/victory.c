/* The screen "Victory Controls for Player" of the scenario editor: one
 * row for each condition that can end a mission.
 *
 * FBOV row 188, stub segment 32A7. One original source file; the names are
 * assigned, not historical. The initialized data are the eight captions,
 * DS:1396..1417.
 *
 * The screen belongs to the scenario editor: its switches are in the widget
 * list of input mode 6 (UI_MODE_VICTORY), and victory_controls_key leads to
 * UI_MODE_EDITOR, the mode the game takes when editor_mode is set.
 *
 * Build: bcc -ml -i64. */

#include "dune2.h"

/* The first widgets of the two columns, four each. */
#define WIDGETS_END 18          /* Scenario.win_flags */
#define WIDGETS_WIN 22          /* Scenario.lose_flags */

#define CAPTION(text, x, y)                                                   \
    text_format_draw(text, x, y, window_ink, window_paper,                    \
                     TEXT_PLAIN | TEXT_FONT_DEFAULT)

/* The public routines of this file.
 * EXACT: declared here, in front of the declaration headers and in this
 * order; it is the order of the entries of the overlay. */
void far victory_controls_draw(void);
void far victory_empty(void);
void far victory_controls_key(int key);

#include "g_data.h"
#include "g_flow.h"
#include "g_widget.h"
#include "g_mentat.h"
#include "e_data.h"
#include "e_text.h"
#include "e_input.h"

/* [32A7:0000] Draw the captions and, for each of the four conditions, two
 * switches: does it end the mission (win_flags), and does it make that a
 * win (lose_flags). The member text of these widgets is the bit of the
 * condition.
 *
 * DEFECT: the widgets 18 to 25 are not in the list of the player's
 * widgets, so the search gives a null pointer, which is used without a
 * test (original-defects-notes.txt). */
void far victory_controls_draw(void)
{
    int i;
    Widget far *widget;

    window_select(WINDOW_MAP);
    mouse_hide();
    CAPTION("Victory Controls for Player", 6, 42);
    CAPTION("Imm.", 156, 52);
    CAPTION("End", 156, 60);
    CAPTION("To Win", 200, 60);
    CAPTION("Only friendly units remain:", 6, 73);
    CAPTION("No friendly units remain:", 6, 82);
    CAPTION("Spice quota reached:", 6, 91);
    CAPTION("Timed out:", 6, 100);
    for (i = 0; i < 4; i++) {
        widget = ui_widget_find(player_ui_list, i + WIDGETS_END);
        if (widget->text & scenario.win_flags)
            ui_widget_select(widget, 0);
        else
            ui_widget_deselect(widget, 0);
        ui_widget_draw(widget);
        widget = ui_widget_find(player_ui_list, i + WIDGETS_WIN);
        if (widget->text & scenario.lose_flags)
            ui_widget_select(widget, 0);
        else
            ui_widget_deselect(widget, 0);
        ui_widget_draw(widget);
    }
    mouse_show();
}

/* [32A7:01E2] Empty in the original. Nothing in the program calls it. */
void far victory_empty(void)
{
}

/* [32A7:01E7] A key was pressed: number 120 (F9) leaves the screen for
 * UI_MODE_EDITOR. Nothing in the program calls it. */
void far victory_controls_key(int key)
{
    switch (key) {
    case 120: ui_state_transition(UI_MODE_EDITOR); break;
    default: break; /* EXACT */
    }
}
