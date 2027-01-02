#include "cursors.h"
#include <string.h>

// '#' and 'o': the colour of the sign and a lighter one. The dark edge around
// them comes by itself.
enum { SIGN = 17 };
typedef const char *Sign[SIGN];

static const Sign move_sign = {"....ooooooooo....",
                               ".....o#####o.....",
                               "......o###o......",
                               ".......o#o.......",
                               "o.......#.......o",
                               "oo.............oo",
                               "o#o...........o#o",
                               "o##o.........o##o",
                               "o####...o...####o",
                               "o##o.........o##o",
                               "o#o...........o#o",
                               "oo.............oo",
                               "o.......#.......o",
                               ".......o#o.......",
                               "......o###o......",
                               ".....o#####o.....",
                               "....ooooooooo...."};
static const Sign attack_sign = {"........o........",
                                 ".......#o#.......",
                                 ".....#######.....",
                                 "...####.#.####...",
                                 "...##...#...##...",
                                 "..##.........##..",
                                 "..##.........##..",
                                 ".##...........##.",
                                 "oo###...o...###oo",
                                 ".##...........##.",
                                 "..##.........##..",
                                 "..##.........##..",
                                 "...##...#...##...",
                                 "...####.#.####...",
                                 ".....#######.....",
                                 ".......#o#.......",
                                 "........o........"};
static const Sign advance_sign = {".....ooooooo.....",
                                  "......o###o......",
                                  ".......o#o.......",
                                  "........#........",
                                  ".................",
                                  "o.....#####.....o",
                                  "oo...##...##...oo",
                                  "o#o..#.....#..o#o",
                                  "o###.#..o..#.###o",
                                  "o#o..#.....#..o#o",
                                  "oo...##...##...oo",
                                  "o.....#####.....o",
                                  ".................",
                                  "........#........",
                                  ".......o#o.......",
                                  "......o###o......",
                                  ".....ooooooo....."};
static const Sign drag_sign = {"........o........",
                               ".......o#o.......",
                               "......o###o......",
                               ".....o#####o.....",
                               "........#........",
                               "...o....#....o...",
                               "..o#....#....#o..",
                               ".o##.........##o.",
                               "o#######.#######o",
                               ".o##.........##o.",
                               "..o#....#....#o..",
                               "...o....#....o...",
                               "........#........",
                               ".....o#####o.....",
                               "......o###o......",
                               ".......o#o.......",
                               "........o........"};
// Down onto a heap of spice.
static const Sign harvest_sign = {".......ooo.......",
                                  ".......o#o.......",
                                  ".......o#o.......",
                                  ".......o#o.......",
                                  "....ooo###ooo....",
                                  ".....o#####o.....",
                                  "......o###o......",
                                  ".......o#o.......",
                                  "........o........",
                                  ".................",
                                  "........#........",
                                  "......#.o.#......",
                                  "....#.##o##.#....",
                                  "...##o##o##o##...",
                                  "..###o#####o###..",
                                  ".####o##o##o####.",
                                  "................."};
// Down into a building.
static const Sign enter_sign = {".......ooo.......",
                                ".......o#o.......",
                                ".......o#o.......",
                                ".......o#o.......",
                                "##..ooo###ooo..##",
                                "##...o#####o...##",
                                "##....o###o....##",
                                "##.....o#o.....##",
                                "##......o......##",
                                "##.............##",
                                "##.............##",
                                "##.............##",
                                "#################",
                                "#################",
                                ".................",
                                ".................",
                                "................."};
static const Sign rally_sign = {"...oo............",
                                "...o####.........",
                                "...o#######......",
                                "...o#########....",
                                "...o###########..",
                                "...o#########....",
                                "...o#######......",
                                "...o####.........",
                                "...oo............",
                                "...oo............",
                                "...oo............",
                                "...oo............",
                                "...oo............",
                                "...oo............",
                                "...oo............",
                                ".oooooo..........",
                                "................."};
static const Sign repair_sign = {"........oooo.....",
                                 ".......o###......",
                                 "......o##........",
                                 "......o##......o#",
                                 "......o##.....o##",
                                 "......o###...o###",
                                 "......o##########",
                                 "......o#########.",
                                 ".....o#########..",
                                 "....o####........",
                                 "...o####.........",
                                 "..o####..........",
                                 ".o####...........",
                                 "o####............",
                                 "o###.............",
                                 ".##..............",
                                 "................."};
static const Sign north_sign = {"........o........",
                                ".......o#o.......",
                                "......o###o......",
                                ".....o#####o.....",
                                "....o#######o....",
                                "...o####o####o...",
                                "..o####...####o..",
                                ".o####.....####o.",
                                ".####.......####.",
                                ".................",
                                ".................",
                                ".................",
                                ".................",
                                ".................",
                                ".................",
                                ".................",
                                "................."};
static const Sign north_east_sign = {"...ooooooooooooo.",
                                     "...o###########o.",
                                     "...############o.",
                                     "...........####o.",
                                     "...........####o.",
                                     "...........####o.",
                                     "...........####o.",
                                     "...........####o.",
                                     "...........####o.",
                                     "...........####o.",
                                     "...........####o.",
                                     "...........####o.",
                                     "...........####o.",
                                     "...........###oo.",
                                     ".................",
                                     ".................",
                                     "................."};
enum { ARROW_WIDTH = 13, ARROW_HEIGHT = 20 };
static const char *const arrow[ARROW_HEIGHT] = {"o............", "oo...........", "o#o..........", "o##o.........",
                                                "o###o........", "o####o.......", "o#####o......", "o######o.....",
                                                "o#######o....", "o########o...", "o#########o..", "o##########o.",
                                                "o######ooooo.", "o###o##o.....", "o##oo##o.....", "o#o..o##o....",
                                                "oo...o##o....", "......o##o...", "......o##o...", ".......oo...."};

typedef struct {
    const Sign *sign;
    uint8_t color[2][3]; // of '#' and 'o'
    Point spot;
} Look;
#define GREEN {{96, 226, 74}, {214, 255, 190}}
#define YELLOW {{250, 200, 52}, {255, 240, 170}}
#define RED {{246, 60, 40}, {255, 214, 120}}
#define GREY {{140, 140, 140}, {206, 206, 206}}
#define ORANGE {{244, 140, 40}, {255, 218, 140}}
#define SAND {{236, 184, 92}, {255, 240, 196}}
static const Look looks[CURSORS] = {
    [CURSOR_ARROW] = {NULL, {{255, 250, 236}, {240, 186, 84}}, {0, 0}},
    [CURSOR_MOVE] = {&move_sign, GREEN, {8, 8}},
    [CURSOR_NEAR] = {&move_sign, YELLOW, {8, 8}},
    [CURSOR_ATTACK] = {&attack_sign, RED, {8, 8}},
    [CURSOR_ADVANCE] = {&advance_sign, RED, {8, 8}},
    [CURSOR_HARVEST] = {&harvest_sign, ORANGE, {8, 8}},
    [CURSOR_ENTER] = {&enter_sign, GREEN, {8, 8}},
    [CURSOR_CAPTURE] = {&enter_sign, RED, {8, 8}},
    [CURSOR_NO_CAPTURE] = {&enter_sign, GREY, {8, 8}},
    [CURSOR_RALLY] = {&rally_sign, YELLOW, {3, 15}},
    [CURSOR_REPAIR] = {&repair_sign, SAND, {8, 8}},
    [CURSOR_DRAG] = {&drag_sign, SAND, {8, 8}},
    [CURSOR_SCROLL] = {&north_sign, SAND, {8, 0}},
};

static void put(CursorPicture *p, int x, int y, const uint8_t color[3]) {
    if (x < 0 || y < 0 || x >= CURSOR_SIDE || y >= CURSOR_SIDE)
        return;
    uint8_t *to = p->dots[y * CURSOR_SIDE + x];
    memcpy(to, color, 3);
    to[3] = 255;
}

// All that is not drawn on beside what is becomes dark, and what lies to the
// lower right of that gets a shadow.
static void edge(CursorPicture *p) {
    enum { DARK = 254, SHADOW = 96 };
    for (int pass = 0; pass < 2; pass++)
        for (int y = 0; y < CURSOR_SIDE; y++)
            for (int x = 0; x < CURSOR_SIDE; x++) {
                uint8_t *to = p->dots[y * CURSOR_SIDE + x];
                bool beside = false;
                for (int j = -1; j <= (pass ? 0 : 1); j++)
                    for (int i = -1; i <= (pass ? 0 : 1); i++) {
                        const int fx = x + i, fy = y + j;
                        if (fx >= 0 && fy >= 0 && fx < CURSOR_SIDE && fy < CURSOR_SIDE)
                            beside |= p->dots[fy * CURSOR_SIDE + fx][3] >= (pass ? DARK : 255);
                    }
                if (beside && !to[3])
                    to[3] = pass ? SHADOW : DARK;
            }
}

void cursor_picture(Cursor cursor, CursorPicture *p) {
    enum { MARGIN = 1 };
    *p = (CursorPicture){.spot = {MARGIN, MARGIN}};
    const int turned = cursor > CURSOR_SCROLL ? cursor - CURSOR_SCROLL : 0; // eighths
    const Look *look = looks + (turned ? CURSOR_SCROLL : cursor);
    const Sign *sign = turned & 1 ? &north_east_sign : look->sign;
    if (!sign)
        for (int y = 0; y < ARROW_HEIGHT; y++)
            for (int x = 0; arrow[y][x]; x++)
                if (arrow[y][x] != '.')
                    put(p, MARGIN + x, MARGIN + y, looks[CURSOR_ARROW].color[arrow[y][x] == 'o']);
    if (sign) {
        Point spot = turned & 1 ? (Point){SIGN - 2, 0} : look->spot;
        for (int y = 0; y < SIGN; y++)
            for (int x = 0; (*sign)[y][x]; x++) {
                if ((*sign)[y][x] == '.')
                    continue;
                int to_x = x, to_y = y;
                for (int i = 0; i < turned / 2; i++) { // a quarter, clockwise
                    const int old = to_x;
                    to_x = SIGN - 1 - to_y;
                    to_y = old;
                }
                put(p, MARGIN + to_x, MARGIN + to_y, look->color[(*sign)[y][x] == 'o']);
            }
        for (int i = 0; i < turned / 2; i++)
            spot = (Point){SIGN - 1 - spot.y, spot.x};
        p->spot = (Point){MARGIN + spot.x, MARGIN + spot.y};
    }
    edge(p);
}

int cursor_image(Cursor cursor, int halves, uint8_t dots[CURSOR_ROOM][4], Point *spot) {
    CursorPicture p;
    cursor_picture(cursor, &p);
    const int side = CURSOR_SIDE * halves / 2;
    for (int y = 0; y < side; y++)
        for (int x = 0; x < side; x++) {
            // The mean of four, each by how much it covers.
            int color[3] = {0}, covers = 0;
            for (int i = 0; i < 4; i++) {
                const uint8_t *from = p.dots[(2 * y + i / 2) / halves * CURSOR_SIDE + (2 * x + i % 2) / halves];
                for (int k = 0; k < 3; k++)
                    color[k] += from[k] * from[3];
                covers += from[3];
            }
            uint8_t *to = dots[y * side + x];
            for (int k = 0; k < 3; k++)
                to[k] = (uint8_t)(covers ? color[k] / covers : 0);
            to[3] = (uint8_t)(covers / 4);
        }
    *spot = (Point){(2 * p.spot.x + 1) * halves / 4, (2 * p.spot.y + 1) * halves / 4};
    return side;
}
