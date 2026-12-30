/* Finds which state of the display retrace bit is the common one.
 *
 * Resident segment 2293 (directory row 56), 0008..0046. One original source
 * file; the names are assigned, not historical.
 *
 * Build: bcc -ml.
 */

#include "dune2.h"
#include "e_data.h"
#include "e_time.h"

/* [2293:0008] Read the retrace bit over and over for 15 timer ticks and
 * count how often it is set. retrace_status becomes 1 if it was set more
 * often than clear, else 0.
 *
 * ORIGINAL: both counts are signed 16-bit numbers and are not guarded
 * against wrapping.
 */
void far retrace_classify(void)
{
    register int times_clear;
    register int times_set;

    times_clear = times_set = 0; /* EXACT: one chained assignment */
    /* the timer counts it down to 0 */
    clock_countdown = 15L;
    do {
        if (retrace_read())
            times_set++;
        else
            times_clear++;
    } while (clock_countdown);
    retrace_status = times_set > times_clear;
}
