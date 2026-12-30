/* The palette: setting it, changing one colour, fading and reading it from
 * a file.
 *
 * Resident segment 22FE (directory row 64), 0001..0268. One original source
 * file; the names are assigned, not historical.
 *
 * Main data
 *   mode3_palette_cache  the colours the hardware has now (palstep.asm)
 *   a palette            256 colours of 3 bytes: red, green, blue
 *
 * How the routines relate
 *   palette_fade calls palette_fade_between, which uploads each step with
 *   palette_set. palette_set and palette_set_color go through
 *   palette_transfer.
 *
 * Build: bcc -ml.
 */

#include <string.h>
#include "dune2.h"
#include "e_data.h"
#include "e_video.h"
#include "e_files.h"
#include "e_time.h"

/* The size of a palette. */
#define PALETTE_COLOURS 256

/* The colours a glyph of a font can have. */
#define GLYPH_COLOURS 16


/* One colour of a palette. */
typedef struct {
    unsigned char red, green, blue;
} Colour;

/* [22FE:0001] Fade from the colours now on the screen to the target palette
 * in about duration ticks.
 */
void far palette_fade(const unsigned char far *target, int duration)
{
    palette_fade_between(mode3_palette_cache, target, duration);
}

/* [22FE:001C] Set the 16 entries of the colour table of the glyph drawer:
 * the screen colour of each pixel value of a glyph.
 */
void far glyph_colors_set(const unsigned char far *source)
{
    glyph_colors_range_set(source, 0, GLYPH_COLOURS - 1);
}

/* [22FE:003B] Upload a whole palette. */
void far palette_set(const unsigned char far *palette)
{
    palette_transfer(palette, 0, PALETTE_COLOURS - 1);
}

/* [22FE:0055] Put one colour into a palette and upload that entry only. A
 * null palette changes nothing. Nothing in the program calls it.
 *
 * ORIGINAL: the index is not checked.
 */
void far palette_set_color(unsigned char far *palette, int index,
                           const Colour far *colour)
{
    Colour far *entries;

    if (!palette) return;
    entries = (Colour far *)palette;
    memcpy(&entries[index], colour, sizeof(Colour));
    palette_transfer(palette, index, index);
}

/* [22FE:00AC] Fade the screen from one palette to another. A copy of
 * initial is moved towards target in steps and each state is uploaded.
 * Nothing is written to initial here, but the uploads change it when it is
 * mode3_palette_cache, the case of palette_fade.
 *
 *   duration  in timer ticks, for the component that differs most
 *
 * Outside GRAPHICS_MGA the target is uploaded at once. The time for one
 * step of 1 is duration / largest difference, in 1/256 of a tick. Where
 * that is under 2 ticks the step is made larger until the uploads are 2
 * ticks apart.
 *
 * ORIGINAL: the times are signed 16-bit numbers, so a duration of 128
 * ticks or more does not fit.
 */
void far palette_fade_between(unsigned char far *initial,
                              const unsigned char far *target, int duration)
{
    int changed, step, increment, current;
    unsigned long deadline;
    int maximum, delay, fraction;
    unsigned char palette[PALETTE_BYTES];
    int index, desired;

    if (!target || !initial) return;
    memcpy(palette, initial, PALETTE_BYTES);
    if (graphics_mode != GRAPHICS_MGA) {
        palette_set(target);
        return;
    }

    /* The largest difference of a component. */
    maximum = 0;
    for (index = 0; index < PALETTE_BYTES; index++) {
        desired = target[index];
        current = palette[index];
        {
            /* EXACT: delta is a register variable of this block. */
            register int delta = desired - current;

            delta = delta < 0 ? -delta : delta;
            if (delta > maximum) maximum = delta;
        }
    }

    /* How far to move a component before each upload (step), and how long
     * to wait after it. delay: ticks for each upload, 8.8 fixed point. */
    delay = duration << 8;
    if (maximum != 0) delay /= maximum;
    increment = delay;
    for (step = 1; step <= maximum && delay < 512; step++)
        delay += increment;

    /* Move all components, upload, wait, until nothing changes. */
    fraction = 0; /* the part of a tick not yet waited for */
    deadline = clock_ticks;
    do {
        changed = 0;
        fraction += delay;
        deadline += fraction >> 8;
        fraction &= 255;
        for (index = 0; index < PALETTE_BYTES; index++) {
            desired = target[index];
            current = palette[index];
            if (desired == current) continue;
            if (current < desired) {
                current += step;
                current = MINIMUM(current, desired);
                changed = 1;
            }
            if (current > desired) {
                current -= step;
                current = MAXIMUM(current, desired);
                changed = 1;
            }
            palette[index] = current;
        }
        if (changed) {
            palette_set(palette);
            while (clock_ticks < deadline)
                ;
        }
    } while (changed);
}

/* [22FE:0249] Read a palette from a file. Nothing in the program calls
 * it. */
void far palette_read_file(const char far *name, void far *palette)
{
    resource_read_file(name, palette, (long)PALETTE_BYTES);
}
