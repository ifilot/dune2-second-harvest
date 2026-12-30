/* The command widgets of the game screen: initialize_widgets of
 * gameinit.c builds a widget from each Button record (gui.h), up to an
 * id of -1.
 *
 * Far segment 2CEA (directory row 163), [2CEA:0000] to [2CEA:01C7]: 18
 * records and the end mark. scenname.c includes this file. The names
 * are assigned, not historical.
 *
 * Main data: widget_descriptors.
 *
 * Build: -ml -d. */

/* The four sets of Widget.flags in the table. */
#define FLAGS_BUTTON (WIDGET_CLICKS_ONLY | WIDGET_SHOWS_PRESS | WIDGET_0080)
#define FLAGS_BAR                                                             \
    (WIDGET_LEFT_RELEASE | WIDGET_KEEPS_CAPTURE | WIDGET_STIPPLED |           \
     FLAGS_BUTTON)
#define FLAGS_PANEL                                                           \
    (WIDGET_RIGHT_RELEASE | WIDGET_LEFT_RELEASE | WIDGET_KEEPS_CAPTURE |      \
     FLAGS_BUTTON)
#define FLAGS_SCROLL (WIDGET_RIGHT_RELEASE | WIDGET_LEFT)
#define FLAGS_VIEW (FLAGS_SCROLL | WIDGET_KEEPS_CAPTURE)

/* A widget with a sprite takes its size from the sprite; the width and
 * height here count only where image is below 0. The keys 113 and 114 are
 * F2 and F3. */
/* clang-format off */
Button far widget_descriptors[] = {     /* [2CEA:0000] */
/*   id, click, key, flags, image, x, y, width, height, text, unused_16 */

    /* Help and menu, on the top bar. */
    {1, help_run,
        KEY_F1, FLAGS_BAR, 101, 16, 1, 78, 16, 0, 1},
    {2, menu_run,
        113, FLAGS_BAR, 103, 104, 1, 78, 16, 0, 1},

    /* The side panel: the title of the selection, its picture, the
     * repair, build and cancel buttons. */
    {PANEL_BUTTON_CENTER, ui_selection_center,
        0, FLAGS_PANEL, WIDGET_IMAGE_NONE, 256, 42, 64, 6, 0, 0},
    {PANEL_BUTTON_ICON, ui_selection_icon_button,
        114, FLAGS_PANEL, WIDGET_IMAGE_SELECTION_ICON, 258, 51, 32, 24, 0, 0},
    {PANEL_BUTTON_REPAIR, ui_repair_button,
        0, FLAGS_PANEL, WIDGET_IMAGE_TEXT_BUTTON, 258, 76, 60, 10, 0, 0},
    {PANEL_BUTTON_BUILD, ui_build_button,
        0, FLAGS_PANEL, WIDGET_IMAGE_BUILD_BUTTON, 258, 87, 60, 35, 0, 0},
    {PANEL_BUTTON_CANCEL, ui_cancel_button,
        KEY_ESCAPE, FLAGS_PANEL, WIDGET_IMAGE_TEXT_BUTTON, 258, 110, 58, 11,
        STR_CANCEL, 1},

    /* The four order buttons of a unit. The keys here are A, G, H and R.
     * panel_draw gives a button the first letter of its order as well,
     * but these stay as second keys (widget_create stores the key in
     * shortcut and alternate, panel_draw changes only shortcut).
     * ORIGINAL: so G is the second button, Move for most units, and not
     * Guard, and R the last one unless an order above begins with R. */
    {PANEL_BUTTON_ORDER, unit_action_button,
        31, FLAGS_PANEL, WIDGET_IMAGE_TEXT_BUTTON, 258, 77, 60, 10, 0, 0},
    {PANEL_BUTTON_ORDER + 1, unit_action_button,
        35, FLAGS_PANEL, WIDGET_IMAGE_TEXT_BUTTON, 258, 88, 60, 10, 0, 0},
    {PANEL_BUTTON_ORDER + 2, unit_action_button,
        36, FLAGS_PANEL, WIDGET_IMAGE_TEXT_BUTTON, 258, 99, 60, 10, 0, 0},
    {PANEL_BUTTON_ORDER + 3, unit_action_button,
        20, FLAGS_PANEL, WIDGET_IMAGE_TEXT_BUTTON, 258, 110, 60, 10, 0, 0},

    /* The areas of the map that ui_map_input handles. The first four
     * are the strips that scroll: top, right, left, bottom. */
    {39, ui_map_input,
        0, FLAGS_SCROLL, WIDGET_IMAGE_NONE, 0, 24, 240, 16, 0, 0},
    {40, ui_map_input,
        0, FLAGS_SCROLL, WIDGET_IMAGE_NONE, 240, 40, 10, 160, 0, 0},
    {41, ui_map_input,
        0, FLAGS_SCROLL, WIDGET_IMAGE_NONE, 0, 40, 2, 160, 0, 0},
    {42, ui_map_input,
        0, FLAGS_SCROLL, WIDGET_IMAGE_NONE, 0, 198, 240, 2, 0, 0},
    {43, ui_map_input,                  /* the map view */
        0, FLAGS_SCROLL, WIDGET_IMAGE_NONE, 0, 40, 240, 160, 0, 0},
    {44, ui_map_input,                  /* the minimap */
        0, FLAGS_VIEW, WIDGET_IMAGE_NONE, 256, 136, 64, 64, 0, 0},
    {45, ui_map_input,                  /* the whole screen */
        0, FLAGS_SCROLL, WIDGET_IMAGE_NONE, 0, 0, 320, 200, 0, 0},
    {-1}
};
/* clang-format on */
