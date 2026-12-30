// A picture of indexed colours and what is drawn into it by hand. Nothing of
// the game is used here.
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    int x, y;
} Point;
typedef struct {
    int x, y, w, h;
} Rect;
typedef struct {
    int width, height, pitch;
    uint8_t *pixels;
} Surface;

void dot(Surface s, int x, int y, int c);
void box(Surface s, Rect b, int c);
void frame(Surface s, Rect b, int light, int dark);
bool in_rect(Rect r, Point p);
// Letters of 5 by 7 dots, 6 wide with the space between, and two rows below the
// line for what hangs down, as of a g: 10 rows or more from line to line. At
// most columns of them, of a text in UTF-8.
enum { SMALL_ROWS = 9 };
void small_text(Surface s, int x, int y, int columns, int color, const char *label);
int small_columns(const char *label);
bool small_dot(char c, int column, int row); // of the shape of an ASCII letter

// The largest whole multiple of a picture that fits into a window, and the
// place in the picture of one in the window, -1 beside it.
Rect viewport(int width, int height, int logical_w, int logical_h);
Point logical_point(Rect view, int width, int height, Point pixel);
