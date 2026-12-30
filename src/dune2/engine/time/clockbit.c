/* Setting and clearing of the flags of the timer, clock_flags (DS:6DC8).
 *
 * Resident segment 23AA (directory row 69), 0006..0075. One original source
 * file; the names are assigned, not historical.
 *
 * Flag 0001h lets clock_ui_ticks count and flag 0002h clock_game_ticks
 * (clock.asm). The argument of the routines counts the flags from 1.
 *
 * Build: bcc -ml.
 */

#include "dune2.h"
#include "e_time.h"

/* [23AA:0006] Set flag number bit_index, counted from 1.
 *
 * DEFECT: the value returned is not the old state of that flag but that of
 * the next one (original-defects-notes.txt).
 */
int far clock_flag_set(int bit_index)
{
    int was_set = (clock_flags & (1 << bit_index)) != 0;
    clock_flags |= 1 << (bit_index - 1);
    return was_set;
}

/* [23AA:003D] Clear flag number bit_index, counted from 1.
 *
 * DEFECT: returns the old state of the next flag, as clock_flag_set does.
 */
int far clock_flag_clear(int bit_index)
{
    int was_set = (clock_flags & (1 << bit_index)) != 0;
    clock_flags &= ~(1 << (bit_index - 1));
    return was_set;
}
