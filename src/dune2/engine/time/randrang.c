/* A random number in a given range.
 *
 * Resident segment 2297 (directory row 57), 0007..005A. One original source
 * file; the names are assigned, not historical.
 *
 * Build: bcc -ml.
 */
#include <stdlib.h>
#include "dune2.h"
#include "e_time.h"

/* [2297:0007] A random number from low to high, both included, made from
 * one call of rand(). The bounds may be given in either order.
 *
 * ORIGINAL: for the whole 16-bit range the number of values wraps to 0 and
 * the result is always low.
 */
unsigned int far random_range(unsigned int low, unsigned int high)
{
    unsigned int result;

    if (low > high) {
        result = low;
        low = high;
        high = result;
    }
    /* rand() is below 8000h, so the scaled value cannot pass high: the
     * test is made once and the empty body of the loop is never run.
     * EXACT: the assignment stays inside the test of the loop. */
    while ((result = (long)rand() * (high - low + 1) / 0x8000L + low) > high)
        ;
    return result;
}
