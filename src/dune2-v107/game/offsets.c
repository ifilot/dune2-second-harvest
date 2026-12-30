/* Tables of positions for the map, and the sprite pointers.
 *
 * Far segment 2C4D (directory row 162), [2C4D:0000] to [2C4D:09C7], one
 * original source file as far as is known; the names are assigned, not
 * historical.
 *
 * Main data: unit_wobble_offsets (mapview.c), area_offsets (the area
 * walk of map.c) and sprites, which gameinit.c fills and most drawing
 * code reads.
 *
 * Build: -ml -y.
 * EXACT: the three arrays are one far segment because only the first
 * has no length in its declaration, and they follow each other without
 * a gap: map.c reaches area_offsets through the first array. */
#include "dune2.h"
#include "g_tiles.h"

/* A position offset: x in the low word, y in the high word, in the units
 * of a tile position (256 per tile). */
#define AT(x, y) ((long)(y) << 16 | (x))

/* [2C4D:0000] Screen offset (x, y) of a unit, by Unit.wobble 0..7; the
 * map view adds it to the place of the unit. */
/* clang-format off */
int far unit_wobble_offsets[][2] = {
    {0, 0}, {0, -1}, {1, 0}, {0, -1}, {1, 0}, {0, 0}, {1, 0}, {0, 0}
};
/* clang-format on */

/* [2C4D:0020] The sample points of a square area, by its size less 1
 * (0..32), as offsets from one corner: the three other corners and, in
 * the rows 16 to 31, the middles of the sides and the centre (row 32 has
 * another pattern). map_area (map.c) takes the row of its extent less 1,
 * 15 at least and 31 at most: for more it walks a square of 5 by 5 tiles
 * and leaves the table alone, so row 32 is never read. It takes the
 * corner itself and then adds the entries in turn; a zero ends the
 * list. */
/* clang-format off */
long far area_offsets[33][8] = {
    { /* 0 */ 0},
    { /* 1 */ AT(0, 16), AT(16, 0), AT(16, 16)},
    { /* 2 */ AT(0, 32), AT(32, 0), AT(32, 32)},
    { /* 3 */ AT(0, 48), AT(48, 0), AT(48, 48)},
    { /* 4 */ AT(0, 64), AT(64, 0), AT(64, 64)},
    { /* 5 */ AT(0, 80), AT(80, 0), AT(80, 80)},
    { /* 6 */ AT(0, 96), AT(96, 0), AT(96, 96)},
    { /* 7 */ AT(0, 112), AT(112, 0), AT(112, 112)},
    { /* 8 */ AT(0, 128), AT(128, 0), AT(128, 128)},
    { /* 9 */ AT(0, 144), AT(144, 0), AT(144, 144)},
    { /* 10 */ AT(0, 160), AT(160, 0), AT(160, 160)},
    { /* 11 */ AT(0, 176), AT(176, 0), AT(176, 176)},
    { /* 12 */ AT(0, 192), AT(192, 0), AT(192, 192)},
    { /* 13 */ AT(0, 208), AT(208, 0), AT(208, 208)},
    { /* 14 */ AT(0, 224), AT(224, 0), AT(224, 224)},
    { /* 15 */ AT(0, 240), AT(240, 0), AT(240, 240)},
    { /* 16 */ AT(0, 256), AT(256, 0), AT(256, 256), AT(128, 0),
      AT(128, 256), AT(0, 128), AT(256, 128), AT(128, 128)},
    { /* 17 */ AT(0, 272), AT(272, 0), AT(272, 272), AT(128, 0),
      AT(128, 272), AT(0, 128), AT(272, 128), AT(128, 128)},
    { /* 18 */ AT(0, 288), AT(288, 0), AT(288, 288), AT(144, 0),
      AT(144, 288), AT(0, 144), AT(288, 144), AT(144, 144)},
    { /* 19 */ AT(0, 304), AT(304, 0), AT(304, 304), AT(144, 0),
      AT(144, 304), AT(0, 144), AT(304, 144), AT(144, 144)},
    { /* 20 */ AT(0, 320), AT(320, 0), AT(320, 320), AT(160, 0),
      AT(160, 320), AT(0, 160), AT(320, 160), AT(160, 160)},
    { /* 21 */ AT(0, 336), AT(336, 0), AT(336, 336), AT(160, 0),
      AT(160, 336), AT(0, 160), AT(336, 160), AT(160, 160)},
    { /* 22 */ AT(0, 352), AT(352, 0), AT(352, 352), AT(176, 0),
      AT(176, 352), AT(0, 176), AT(352, 176), AT(176, 176)},
    { /* 23 */ AT(0, 368), AT(368, 0), AT(368, 368), AT(176, 0),
      AT(176, 368), AT(0, 176), AT(368, 176), AT(176, 176)},
    { /* 24 */ AT(0, 384), AT(384, 0), AT(384, 384), AT(192, 0),
      AT(192, 384), AT(0, 192), AT(384, 192), AT(192, 192)},
    { /* 25 */ AT(0, 400), AT(400, 0), AT(400, 400), AT(192, 0),
      AT(192, 400), AT(0, 192), AT(400, 192), AT(192, 192)},
    { /* 26 */ AT(0, 416), AT(416, 0), AT(416, 416), AT(208, 0),
      AT(208, 416), AT(0, 208), AT(416, 208), AT(208, 208)},
    { /* 27 */ AT(0, 432), AT(432, 0), AT(432, 432), AT(208, 0),
      AT(208, 432), AT(0, 208), AT(432, 208), AT(208, 208)},
    { /* 28 */ AT(0, 448), AT(448, 0), AT(448, 448), AT(224, 0),
      AT(224, 448), AT(0, 224), AT(448, 224), AT(224, 224)},
    { /* 29 */ AT(0, 464), AT(464, 0), AT(464, 464), AT(224, 0),
      AT(224, 464), AT(0, 224), AT(464, 224), AT(224, 224)},
    { /* 30 */ AT(0, 480), AT(480, 0), AT(480, 480), AT(240, 0),
      AT(240, 480), AT(0, 240), AT(480, 240), AT(240, 240)},
    { /* 31 */ AT(0, 496), AT(496, 0), AT(496, 496), AT(240, 0),
      AT(240, 496), AT(0, 240), AT(496, 240), AT(240, 240)},
    { /* 32 */ AT(0, 768), AT(768, 0), AT(768, 768), AT(512, 0),
      AT(512, 512), AT(0, 512), AT(512, 256), AT(256, 256)}
};

/* clang-format on */

/* [2C4D:0440] The sprites of the loaded sprite files, by sprite number:
 * null in the program file and filled by sprite_files_load (gameinit.c).
 *
 * EXACT: the initializer keeps the array in this segment. */
void far *far sprites[355] = {0}; /* v1.07: v1.0 has 354 */
