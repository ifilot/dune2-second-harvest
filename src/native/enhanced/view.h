// What the player sees of a match and does with it: the part of the map in the
// window, what is selected, and the orders that the mouse and the keys give.
// It knows no window: main.c hands the events in and brings the layers out, and
// so does the check without one (tests/native/enhanced).
#pragma once
#include "art.h"
#include "cursors.h"
#include "match.h"
#include "record.h"
#include "ui/surface.h"

// A picture of colour numbers, each dot of it scale dots of the window wide.
// Colour 0 of the upper layers is transparent.
typedef struct {
    Surface picture;
    int room;
    int scale, x, y;          // of its corner in the window
    uint8_t colors[256][4];   // the last one: how much covers what is below
} Layer;
enum { LAYER_MAP, LAYER_PANEL, LAYER_MENU, LAYERS }; // the last one has no width while the menu is closed

typedef struct {
    UnitId *ids;
    int count, room;
} Group;

typedef enum { MOUSE_LEFT, MOUSE_RIGHT, MOUSE_MIDDLE } MouseButton;
typedef enum { SCROLL_LEFT = 1, SCROLL_RIGHT = 2, SCROLL_UP = 4, SCROLL_DOWN = 8 } Scroll;
enum { ZOOM_MOST = 6, GROUPS = 10 };

typedef struct {
    const Art *art;
    Match *match;
    int player;
    bool all;          // there is no fog for who only watches
    int width, height; // of the window, in its dots
    int zoom;          // dots of the window for one of the map
    double x, y;       // the dot of the map at the upper left corner

    Point pointer;
    bool inside;       // the pointer is in the window
    unsigned scroll;   // Scroll, by the keys that are held
    enum { DRAG_NONE, DRAG_SELECT, DRAG_MAP, DRAG_SMALL_MAP } drag;
    bool add;                // to what is selected
    double from_x, from_y;   // of a drag, in dots of the map
    Point grabbed;           // DRAG_MAP: where the pointer was last

    Group selected, groups[GROUPS];
    BuildingId building; // that is selected, never together with units
    bool placing;        // what it has ready is at the pointer
    bool launching;      // the left button aims the missile of the palace
    bool aiming;         // the left button sends the selected units off to fight
    bool capturing;      // or those on foot into an enemy building
    double seconds;                         // since the start
    double clicked;                         // when, for a double click
    UnitId clicked_on;
    double ordered;                         // when, and where to, for the mark
    int32_t ordered_to;
    bool ordered_attack;
    double grouped;                         // when a numbered group was selected, and which
    int grouped_number;
    bool radar;                             // the small map shows all
    double radar_since;                     // when that changed
    // For who listens (sounds.h): what the player has just done.
    int radar_told;                         // 1 it went on, -1 off
    int counted;                            // the counter of the credits: 1 it went up, -1 down
    enum { ASK_NOTHING, ASK_WHO, ASK_MOVE, ASK_FIGHT, ASK_OTHER, ASK_PLACED } ask;
    int32_t credits;                        // as the counter shows them: it runs after what there is
    int part;                               // of the next one, in eighths
    double counting;                        // steps of it that are due
    bool text;                              // line and what is selected are shown too
    const char *line;                       // about the match
    const char *banner;                     // large, in the middle; or NULL
    const char *note;                       // what has just been done; or NULL
    bool menu;                              // the player wants the menu (pause.h), who shows it takes it back
    Layer layers[LAYERS];
} View;

void view_open(View *v, const Art *art, int player);
void view_close(View *v);
// Another match, and the tile to look at first.
void view_match(View *v, Match *m, int tile);
void view_size(View *v, int width, int height);
void view_record(View *v, Record *r); // where it looks and the numbered groups, after view_match

void view_pointer(View *v, int x, int y);
// keys: those that are held. Shift adds to what is selected, Ctrl sends units off
// to fight on their way.
enum { HELD_SHIFT = 1, HELD_CTRL = 2 };
void view_button(View *v, MouseButton button, bool down, unsigned keys);
void view_wheel(View *v, int steps); // larger with steps > 0
void view_aim(View *v); // the next click of the left button is an order to fight
void view_hit(View *v); // looks at where the player was hit last
Cursor view_cursor(const View *v); // what a click would do
void view_stop(View *v);             // the selected ones
void view_deploy(View *v);
void view_destruct(View *v);
void view_hunt(View *v); // the ornithopters of them
void view_repair(View *v); // the selected building, when it is damaged: begins or stops, as a click on its wrench
void view_capture(View *v); // the next click says which building
void view_select_all(View *v);
void view_group(View *v, int number, bool store); // twice in a row: looks at it too
bool view_clear(View *v); // nothing to place, or nothing selected; false when that was so already

void view_step(View *v, double seconds);
// fraction: how much of the next tick has gone by, 0 to 1.
void view_draw(View *v, double fraction);
// The layer of the menu, to draw into; or without a width when it is closed.
Surface view_menu(View *v, bool open);
// All layers together, three bytes for each dot of the window.
void view_compose(const View *v, uint8_t *rgb);

// The buttons of the selected building, in dots of the panel.
typedef enum { CELL_PRODUCT, CELL_REPEAT, CELL_UPGRADE, CELL_SHIP, CELL_PALACE } CellKind;
typedef struct {
    CellKind kind;
    int product;
    Rect place;
} Cell;
enum { CELLS_MOST = BUILDING_TYPES + 2 };
int panel_cells(const View *v, Cell *cells); // gives their number, 0 when it makes nothing

// For the files that show it.
void panel_paint(View *v);
bool panel_cell_at(const View *v, Cell *cell); // the one below the pointer
bool panel_covers(const View *v);              // the pointer is on something of the panel
bool small_map_at(const View *v);              // the small map
bool panel_menu_at(const View *v);             // the button of the menu is below the pointer
int whole(double value);
int color_of(const Match *m, int player);
bool is_ally(const View *v, int player); // another player in the team of the one who looks
void paint_ally(Surface s, int x, int y, int color);
Rect repair_sign(const Match *m, const Building *b); // in dots of the map; empty when undamaged
int32_t placing_tile(const View *v);                 // the upper left one at the pointer, or NOWHERE
// From the edge of the map to the starports, and away over it.
void paint_ships(const View *v, Surface s, double fraction, int left, int top);
// blasts.c; left, top: the dot of the map at the corner of the surface.
void paint_remains(const View *v, Surface s, int left, int top);
void paint_worms(const View *v, Surface s, double fraction, int left, int top);
void paint_blasts(const View *v, Surface s, double fraction, int left, int top);
int smoke_image(uint32_t tick);
int blast_late(BlastKind kind, int32_t x, int32_t y, uint32_t tick); // ticks until it is seen
// flip: 1 upside down, 2 left and right. x, y: its middle, or the corner of a tile.
void paint_sprite(Surface s, const Art *art, int number, int x, int y, unsigned flip, int house);
void paint_over(Surface s, const Art *art, int tile, int x, int y, int house);
Target target_at_pointer(const View *v); // an enemy, or a bloom for who can shoot at it
UnitId own_unit_at_pointer(const View *v);
BuildingId own_building_at_pointer(const View *v);
bool in_drag(const View *v, const Unit *u); // it would be selected
void unit_dot(const Match *m, const Unit *u, double fraction, int *x, int *y); // of the map
Rect small_map(const View *v); // in dots of the panel
bool view_sees(const View *v, int tile);           // it is not in the fog
bool view_watches(const View *v, int tile);        // nor grey
bool view_knows(const View *v, const Building *b); // it has been seen
bool view_sees_unit(const View *v, const Unit *u); // by the tile that it is above now
bool view_sees_worm(const View *v, const Worm *w);
Rect drag_rect(const View *v); // in dots of the map
bool is_dragging(const View *v);
