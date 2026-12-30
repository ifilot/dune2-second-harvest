/* The video mode of the BIOS (interrupt 10h): reading and setting it.
 *
 * Resident segment 23CD (directory row 71), 0004..006F. One original source
 * file; the names are assigned, not historical.
 *
 * Main data
 *   bios_mode_table    the BIOS mode of each display kind, the numbers of
 *                      graphics_initialize
 *   bios_mode_default  the mode found at start-up
 *
 * Build: bcc -ml.
 */
#include <dos.h>
#include "dune2.h"

/* The number of display kinds in bios_mode_table. */
#define DISPLAY_KINDS 9

/* [DS:90E4] and [DS:90D4], the registers of the interrupt calls. */
union REGS bios_mode_input, bios_mode_output;

unsigned int bios_mode_default = 0; /* [DS:6522] */
/* [DS:6524] Nine entries in use, and a tenth word of 0 that is read only
 * when the argument of bios_mode_select is 9. */
unsigned int bios_mode_table[10] = {
    0x04, 0x09, 0x0d, 0x13, 0x13, 0x0e, 0x09, 0x07, 0x02, 0x00
};

#include "e_video.h"

/* [23CD:0004] The current video mode (service 0Fh). */
int far bios_mode_query(void)
{
    bios_mode_input.x.ax = 0x0F00;
    int86(0x10, &bios_mode_input, &bios_mode_output);
    return bios_mode_output.x.ax & 0xFF;
}

/* [23CD:002D] Set the video mode of a display kind (service 0, mode in AL).
 *
 *   index    0..8; 9 or more stands for the mode found at start-up
 *
 * Nothing is done if the table entry at index equals bios_mode_default.
 *
 * ORIGINAL: that test reads the table also for an index of 9 or more, and
 * a negative index is not checked.
 */
void far bios_mode_select(int index)
{
    bios_mode_input.x.ax =
        index < DISPLAY_KINDS ? bios_mode_table[index] : bios_mode_default;
    if (bios_mode_table[index] != bios_mode_default)
        int86(0x10, &bios_mode_input, &bios_mode_output);
}
