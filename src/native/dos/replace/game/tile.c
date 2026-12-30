/* Replacements of the functions of src/dune2/game/tile.c that contain
 * inline assembly. The other functions of tile.c are translated by the
 * tool and are not here.
 *
 * Position is uint32_t: x in the low word, y in the high word (types.h).
 * A long result is DX:AX in the original; here the whole value is returned.
 * Arithmetic is 16-bit as in Borland's code: every intermediate result is
 * cast to uint16_t or int16_t.
 *
 * Replaced (original address in resident segment 0D17, src/dune2/game/tile.c):
 *   [0D17:002A] position_make            (Position, x, y)
 *   [0D17:0035] position_swap_bytes      (Position, x, y with bytes swapped)
 *   [0D17:0044] position_tile_x          (uint16_t)
 *   [0D17:0050] position_tile_y          (uint16_t)
 *   [0D17:005C] position_pixel_x         (uint16_t)
 *   [0D17:0068] position_pixel_y         (uint16_t)
 *   [0D17:0074] position_x               (uint16_t)
 *   [0D17:007C] position_y               (uint16_t)
 *   [0D17:0084] position_tile            (uint16_t)
 *   [0D17:009B] tile_center              (Position)
 *   [0D17:00B2] position_distance        (uint16_t)
 *   [0D17:00DC] position_midpoint        (Position)
 *   [0D17:00F1] position_add             (Position)
 *   [0D17:0273] position_center          (Position)
 *   [0D17:035E] tile_distance            (uint16_t)
 */
#include <stdint.h>

typedef uint32_t Position;

/* The sign test of the original: a difference whose bit 15 is set is
 * negated (jns, then neg). */
static uint16_t abs16(uint16_t v)
{
    return (v & 0x8000u) ? (uint16_t)(0u - v) : v;
}

/* The approximate distance of two differences: the larger of the two
 * absolute values plus half the smaller. The compare is signed (jg). */
static uint16_t approx_distance(uint16_t dx, uint16_t dy)
{
    uint16_t ax = abs16(dx);
    uint16_t bx = abs16(dy);
    uint16_t larger, smaller;

#ifdef MUTATE
    /* MUTATE: the compare is unsigned. */
    if (ax > bx) {
#else
    if ((int16_t)ax > (int16_t)bx) {
#endif
        larger = ax;
        smaller = bx;
    } else {
        larger = bx;
        smaller = ax;
    }
    return (uint16_t)(larger + (uint16_t)(smaller >> 1));
}

/* [0D17:002A] Make a position from its two words. */
Position position_make(uint16_t x, uint16_t y)
{
    return ((uint32_t)y << 16) | x;
}

/* [0D17:0035] Make a position from two words with their bytes swapped: from
 * two tile coordinates it makes the upper left corner of the tile. */
Position position_swap_bytes(uint16_t x, uint16_t y)
{
    uint16_t sx = (uint16_t)((x >> 8) | (x << 8));
    uint16_t sy = (uint16_t)((y >> 8) | (y << 8));
    return position_make(sx, sy);
}

/* [0D17:0044] The tile coordinate x of a position. */
uint16_t position_tile_x(Position pos)
{
    return (uint16_t)((pos & 0xffffu) >> 8);
}

/* [0D17:0050] The tile coordinate y of a position. */
uint16_t position_tile_y(Position pos)
{
    return (uint16_t)((pos >> 16) >> 8);
}

/* [0D17:005C] The x of a position in 1/16 tile. Nothing in the program calls
 * it. */
uint16_t position_pixel_x(Position pos)
{
    return (uint16_t)((pos & 0xffffu) >> 4);
}

/* [0D17:0068] The y of a position in 1/16 tile. Nothing in the program calls
 * it. */
uint16_t position_pixel_y(Position pos)
{
    return (uint16_t)((pos >> 16) >> 4);
}

/* [0D17:0074] The x word of a position. */
uint16_t position_x(Position pos)
{
    return (uint16_t)(pos & 0xffffu);
}

/* [0D17:007C] The y word of a position. */
uint16_t position_y(Position pos)
{
    return (uint16_t)(pos >> 16);
}

/* [0D17:0084] The tile number of a position.
 *
 * ORIGINAL: nothing is masked. An x of MAP_EDGE or more spills into the y
 * of the tile number: the y is shifted left by 6 and the x tile (its high
 * byte) is or-ed into the low byte. */
uint16_t position_tile(Position pos)
{
    uint16_t xw = (uint16_t)(pos & 0xffffu);
    uint16_t yw = (uint16_t)(pos >> 16);
    uint16_t yshift = (uint16_t)((yw & 0xff00u) >> 2);

    return (uint16_t)(yshift | (xw >> 8));
}

/* [0D17:009B] The position of the center of a tile.
 *
 * ORIGINAL: the tile number is not masked; one above the map gives a y
 * outside the map. */
Position tile_center(uint16_t tile)
{
    uint16_t x = (uint16_t)(((tile & 0x3fu) << 8) | 0x80u);
    uint16_t y = (uint16_t)((((tile << 2) & 0xff00u)) | 0x80u);

    return position_make(x, y);
}

/* [0D17:00B2] The approximate distance of two positions, in 1/256 tile: the
 * larger of the two differences plus half the smaller. */
uint16_t position_distance(Position a, Position b)
{
    uint16_t dx = (uint16_t)((uint16_t)(a & 0xffffu) - (uint16_t)(b & 0xffffu));
    uint16_t dy = (uint16_t)((uint16_t)(a >> 16) - (uint16_t)(b >> 16));

    return approx_distance(dx, dy);
}

/* [0D17:00DC] The point halfway between two positions. Nothing in the program
 * calls it.
 *
 * ORIGINAL: the carry of each sum is lost; no two positions on the map
 * have one. */
Position position_midpoint(Position a, Position b)
{
    uint16_t x = (uint16_t)((uint16_t)(a & 0xffffu) + (uint16_t)(b & 0xffffu));
    uint16_t y = (uint16_t)((uint16_t)(a >> 16) + (uint16_t)(b >> 16));

    return position_make((uint16_t)(x >> 1), (uint16_t)(y >> 1));
}

/* [0D17:00F1] Add two positions, x and y each on its own. */
Position position_add(Position a, Position b)
{
    uint16_t x = (uint16_t)((uint16_t)(a & 0xffffu) + (uint16_t)(b & 0xffffu));
    uint16_t y = (uint16_t)((uint16_t)(a >> 16) + (uint16_t)(b >> 16));

    return position_make(x, y);
}

/* [0D17:0273] Move a position to the center of its tile. */
Position position_center(Position pos)
{
    uint16_t x = (uint16_t)(((pos & 0xff00u)) + 0x80u);
    uint16_t y = (uint16_t)((((pos >> 16) & 0xff00u)) + 0x80u);

    return position_make(x, y);
}

/* [0D17:035E] The approximate distance of two tiles, in tiles: the larger of
 * the two differences plus half the smaller, rounded down.
 *
 * ORIGINAL: x is masked to 0..63, y is not. */
uint16_t tile_distance(uint16_t a, uint16_t b)
{
    uint16_t dx = (uint16_t)((a & 0x3fu) - (b & 0x3fu));
    uint16_t dy = (uint16_t)((a >> 6) - (b >> 6));

    return approx_distance(dx, dy);
}
