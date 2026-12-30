/* The inline assembly of game/mapview.c that needs a helper.  The other block
 * of that file (position_view_pixel) is replaced by plain C
 * in adaptations.json. */
#include "../../dos.h"
#include "../../cost.h"

#ifdef MUTATE
#define LAST_HOUSE_COLOR 0x97
#else
#define LAST_HOUSE_COLOR 0x98
#endif

/* [05C2:1910] In image_for_house: copy the 16 colours of an image, the house
 * colours 90h..98h raised by the low byte of shift.  Forward, byte by byte.
 * The compare is signed, so 99h..FFh and 00h..8Fh stay as they are; the end
 * mark FFh that the assembly looks for is never reached. */
void mapview_copy_house_colors(const uint8_t *from, uint8_t *to, int16_t shift)
{
    int i;

    /* 9 a colour, and the C code that finds an image and its place */
    dos_cycles += 144 + 300;
    for (i = 0; i < 16; i++) {
        uint8_t color = from[i];
        if (color >= 0x90 && color <= LAST_HOUSE_COLOR)
            color = (uint8_t)(color + shift);
        to[i] = color;
    }
}
