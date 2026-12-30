/* One routine: a duration or a rate adapted to the game speed that the
 * player has chosen.
 *
 * Resident segment 05B8 (directory row 6), 000D..00AE, with the jump
 * table of its switch at 00A4. One original source file; the names are
 * assigned, not historical.
 *
 * Build: bcc -ml -y. */
#include "dune2.h"
#include "g_data.h"
#include "g_flow.h"

/* [05B8:000D] Scale a value by game_speed (0..4; 2 changes nothing).
 *
 *   minimum, maximum  the limits of the result; they are narrowed to half
 *                     and twice the value where that is less wide
 *   forward           nonzero: a higher setting gives a greater value (a
 *                     speed); 0: a smaller one (a delay)
 *
 * The settings 0 and 4 go to the two limits, 1 and 3 half the way there.
 *
 * ORIGINAL: the way is halved and then gone twice, so an odd one ends 1
 * short of the limit. With setting 2 the value is not even held to the
 * limits. */
int far speed_scale(int value, int minimum, int maximum, int forward)
{
    int down;
    int high = maximum;
    int up;

    if (game_speed != 2) {
        if ((value << 1) < high) high = value << 1;
        if ((value >> 1) > minimum) minimum = value >> 1;
        down = (value - minimum) >> 1;
        up = (high - value) >> 1;
        switch (forward ? game_speed : 4 - game_speed) {
        case 0: /* EXACT: down, and below up, are applied twice */
            value -= down;
            /* fall through */
        case 1: value -= down; break;
        case 4:
            value += up;
            /* fall through */
        case 3: value += up; break;
        default: break; /* EXACT */
        }
        value = value < high ? value : high;
        value = value > minimum ? value : minimum;
    }
    return value;
}
