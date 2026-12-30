/* Text output through DOS. Replaces src/dune2/engine/text/dosprint.asm
 * [2719:000C..002B]. */
#include "dosprint.h"

#ifndef DOSPRINT_END
#define DOSPRINT_END 0
#endif

/* [2719:000C] A text that ends with a 0 byte, byte by byte to INT 21h
 * function 06h, which does not check for Ctrl-C. */
void dos_print(const char *message)
{
    const uint8_t *at = (const uint8_t *)message;

    while (*at != DOSPRINT_END) dos_direct_console(*at++);
}
