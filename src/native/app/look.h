// How the menu looks and where its items are. Another look has to bring these
// functions and nothing else; the menu itself is in menu.c.
#pragma once
#include "menu.h"
#include "ui/surface.h"

// The picture is laid out in points, for a window of this size at least. A
// point is as many screen dots wide as look_scale says, always a whole number;
// a larger window gives more points, up to its right and lower edges.
enum { LOOK_WIDTH = 640, LOOK_HEIGHT = 360 };
int look_scale(int width, int height);
Point look_size(int width, int height); // of the picture for a window
// Red, green, blue and how much covers what is behind, 0 to 255, for each of
// the 256 numbers in the picture. Set by look_draw.
extern uint8_t look_colors[1024];
// Behind the menu, where there is no battle.
extern const uint8_t look_ground[3];
void look_draw(const Menu *m, Surface screen);
// How bright the battle is behind a page, 0 to 1.
float look_light(const Menu *m);
// The item at a place of the picture, or NO_ITEM.
MenuItem look_item(const Menu *m, Point p);
// The item that an arrow key leads to.
MenuItem look_next(const Menu *m, MenuKey arrow);
