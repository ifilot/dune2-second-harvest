/* Two waits: for a number of timer ticks and for the display retrace.
 *
 * Resident segment 2262 (directory row 48), 0004..0051. One original source
 * file; the names are assigned, not historical.
 *
 * Main data
 *   clock_ticks     the tick count, advanced by the timer (clock.asm)
 *   retrace_status  which state of the retrace bit to wait for, found by
 *                   retrace_classify
 *
 * Build: bcc -ml.
 */

#include "dune2.h"
#include "e_data.h"
#include "e_time.h"

/* [2262:0004] Wait n times until the tick count has passed the value it
 * had at the start of that turn plus one: up to 2 ticks for the first turn
 * and 2 for each one after it.
 *
 * ORIGINAL: a negative n is not refused; it counts down through the 16
 * bits and so waits about 64K times.
 */
void far clock_wait(int n)
{
    unsigned long target;

    while (n--) {
        target = clock_ticks + 1;
        while (target >= clock_ticks)
            ;
    }
}

/* [2262:0043] Wait until the retrace bit changes to the state given by
 * retrace_status.
 */
void far retrace_wait_measured(void)
{
    retrace_wait(retrace_status);
}
