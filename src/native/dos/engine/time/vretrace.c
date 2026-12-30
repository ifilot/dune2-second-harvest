/* The vertical retrace bit of the display: replaces
 * src/dune2/engine/time/vretrace.asm, [2A1B:0000] to [2A1B:0030].
 *
 * The bit comes from the machine layer. Each read of the port moves its
 * clock, runs what is due and rests when the program is early, so these
 * loops end and do not keep a processor busy. */
#include "../../machine/machine.h"

#define INPUT_STATUS 0x3da /* VGA input status register 1 */
#ifndef RETRACE_BIT
#define RETRACE_BIT 8
#endif

int16_t retrace_read(void);
void retrace_wait(int16_t status);

/* [2A1B:0000] The retrace bit as it is now: 0 or 8. */
int16_t retrace_read(void)
{
    return dos_inportb(INPUT_STATUS) & RETRACE_BIT;
}

/* [2A1B:0009] Wait for the bit to change to the state that bit 0 of status
 * gives (1: set, 0: clear): first until it has the other state, then until
 * it has the wanted one. */
void retrace_wait(int16_t status)
{
    int wanted = status & 1 ? RETRACE_BIT : 0;

    while (retrace_read() == wanted)
        ;
    while (retrace_read() != wanted)
        ;
}
