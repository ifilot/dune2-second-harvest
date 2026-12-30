/* Widths of text in the current font.
 *
 * Resident segment 2281 (directory row 52), 000A..006E. One original source
 * file; the names are assigned, not historical.
 *
 * Main data
 *   width_table   the width of each character, in the current font
 *   width_base    pixels added to every character
 *
 * Build: bcc -ml.
 */
#include <string.h>
#include "dune2.h"
#include "e_data.h"
#include "e_text.h"

/* [2281:000A] The width in pixels that a character takes. */
int far character_width(unsigned char character)
{
    int result; /* EXACT: the sum goes through a local */

    result = width_table[character] + width_base;
    return result;
}

/* [2281:0030] The width in pixels of a string: the sum of the widths of its
 * characters. The length is compared as a signed 16-bit number.
 */
int far string_width(const char far *text)
{
    int length; /* EXACT: strlen is stored before the loop */
    register int total = 0;
    register int i;

    length = strlen(text);
    for (i = 0; i < length; i++)
        total += character_width(*text++);
    return total;
}
