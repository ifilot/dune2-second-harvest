/* Heading from one point to another in steps of one eighth of a turn, from
 * a table of octants instead of an arc tangent.
 *
 * Replaces src/dune2/game/octant.asm (directory row 5, [05B3:0018]
 * coarse_heading, [05B3:0008] heading_table).
 *
 * The index of the table is built from four bits, high to low:
 *   3  the target has the larger y (it lies to the south)
 *   2  the target has the smaller x (it lies to the west)
 *   1  the distance in y is larger than the distance in x
 *   0  the smaller distance is below (larger + 1) / 2, the direction is
 *      near one of the four main ones
 * All distances are 16-bit: a difference that overflows keeps its sign
 * bit, and the sign is taken from bit 15 of the 16-bit difference.
 */
#include <stdint.h>

const uint8_t heading_table[16] = {
    1, 2, 1, 0, 7, 6, 7, 0, 3, 2, 3, 4, 5, 6, 5, 4
};

/* The heading from (x, y) to (u, v), y growing to the south: 0, 32, 64 ...
 * 224, where 0 is north and 64 is east. Two equal points give 32. */
int16_t coarse_heading(int16_t x, int16_t y, int16_t u, int16_t v)
{
    uint16_t dy = (uint16_t)((uint16_t)y - (uint16_t)v);
    uint16_t dxd = (uint16_t)((uint16_t)u - (uint16_t)x);
    uint16_t bx = 0, large, small, half;
    uint16_t carry;
    uint16_t idx;

    if (dy & 0x8000u) {
        bx = 1;
        dy = (uint16_t)-dy;
    }
    bx = (uint16_t)(bx << 1);
    if (dxd & 0x8000u) {
        bx += 1;
        dxd = (uint16_t)-dxd;
    }

    /* Larger distance and smaller distance. The carry is set when y is the
     * larger, and becomes the next bit of the index. */
    carry = dxd < dy;
    large = carry ? dy : dxd;
    small = carry ? dxd : dy;
    bx = (uint16_t)((bx << 1) | carry);

    /* The last bit: the smaller distance is below (larger + 1) / 2. */
#ifdef MUTATE
    half = (uint16_t)(large >> 1);
#else
    half = (uint16_t)((uint16_t)(large + 1) >> 1);
#endif
    carry = small < half;
    bx = (uint16_t)((bx << 1) | carry);

    idx = bx;
    return (int16_t)((uint16_t)heading_table[idx] << 5);
}
