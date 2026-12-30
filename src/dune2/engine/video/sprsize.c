/* The height and width in the header of a sprite.
 *
 * Resident segment 236F (directory row 67), 0009..0092. One original source
 * file; the names are assigned, not historical. All four routines accept a
 * null sprite, do nothing with it and return 0.
 *
 * Build: bcc -ml.
 */

#include "dune2.h"
#include "e_video.h"

struct sprite_header {
    unsigned char flags[2];    /* +0, one word to sprite.asm */
    unsigned char height;      /* +2 */
    unsigned int width;        /* +3, a word at an odd offset */
    unsigned char height_copy; /* +5 */
};
typedef struct sprite_header far *Sprite;

/* [236F:0009] Set the height back from the second height byte of the
 * header. Nothing in the program calls it.
 *
 *   returns  the height before
 */
unsigned int far sprite_height_apply_copy(Sprite sprite)
{
    unsigned int previous = 0;
    if (sprite != 0) {
        previous = sprite->height;
        sprite->height = sprite->height_copy;
    }
    return previous;
}

/* [236F:0035] The width of a sprite in pixels. */
unsigned int far sprite_width(void far *sprite)
{
    if (sprite != 0) return ((Sprite)sprite)->width;
    return 0;
}

/* [236F:004F] The height of a sprite in pixels. */
unsigned int far sprite_height(void far *sprite)
{
    if (sprite != 0) return ((Sprite)sprite)->height;
    return 0;
}

/* [236F:006B] Set the height of a sprite; only the low byte of value is
 * stored. Nothing in the program calls it.
 *
 *   returns  the height before
 */
unsigned int far sprite_height_set(Sprite sprite, unsigned int value)
{
    unsigned int previous = 0;
    if (sprite != 0) {
        previous = sprite->height;
        sprite->height = (unsigned char)value;
    }
    return previous;
}
