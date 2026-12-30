// The pointer: a picture for each thing that a click would do. They are drawn
// here by hand, nothing of them is from the game.
#pragma once
#include "ui/surface.h"
#include <stdbool.h>
#include <stdint.h>

typedef enum {
    CURSOR_ARROW,   // also over what the left button selects: the map marks that
    CURSOR_MOVE,    // the right button sends the selected units there
    CURSOR_NEAR,    // or as near to it as they can come
    CURSOR_ATTACK,
    CURSOR_ADVANCE, // the left button: go there and fight on the way
    CURSOR_HARVEST,
    CURSOR_ENTER,   // a harvester into a refinery, damaged units into a repair facility
    CURSOR_CAPTURE, // somebody on foot into an enemy building
    CURSOR_NO_CAPTURE, // that is looked for, but this is none
    CURSOR_RALLY,
    CURSOR_REPAIR,
    CURSOR_DRAG,    // the map, with the middle button
    CURSOR_SCROLL,  // north; the other seven directions follow, clockwise
    CURSORS = CURSOR_SCROLL + 8
} Cursor;

enum { CURSOR_SIDE = 24 };

typedef struct {
    uint8_t dots[CURSOR_SIDE * CURSOR_SIDE][4]; // red, green, blue, how much it covers
    Point spot; // the dot that points
} CursorPicture;

void cursor_picture(Cursor cursor, CursorPicture *picture);

// The same in another size, in halves: 3 is one and a half times as large. Gives
// the side, and the dot that points.
enum { HALVES_MOST = 8, CURSOR_ROOM = CURSOR_SIDE * CURSOR_SIDE * HALVES_MOST * HALVES_MOST / 4 };
int cursor_image(Cursor cursor, int halves, uint8_t dots[CURSOR_ROOM][4], Point *spot);
