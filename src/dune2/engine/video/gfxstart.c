/* Start of the graphics driver.
 *
 * Resident segment 2008 (directory row 39), 0007..002C. One original source
 * file; the names are assigned, not historical.
 *
 * Build: bcc -ml.
 */

#include "dune2.h"
#include "e_video.h"
#include "e_input.h"
#include "e_time.h"

/* [2008:0007] Start the graphics driver for graphics_initialize and take
 * over whether a mouse was found: mouse_disabled becomes the inverse of
 * mouse_present.
 *
 *   name     file name of the driver overlay; not used
 *   state    driver state block; not used
 *   returns  1 always
 *
 * The address of retrace_wait_measured is passed to graphics_startup_entry.
 * That entry of the graphics library (graphics.asm) goes to a routine
 * that reports the size of the module and does not use the address.
 *
 * ORIGINAL: the return value never says failure, so the "Could not load
 * overlay" path of the caller is never taken.
 */
int far graphics_driver_start(const char far *name, const void far *state)
{
    graphics_startup_entry(retrace_wait_measured);
    mouse_disabled = !mouse_present;
    return 1;
}
