/* Making a loaded font the current one.
 *
 * Resident segment 2365 (directory row 66), 0007..00A8. One original source
 * file; the names are assigned, not historical.
 *
 * Build: bcc -ml.
 */

#include "dune2.h"
#include "e_data.h"
#include "e_video.h"
#include "e_text.h"

/* [2365:0007] Make a font the current one: take its sizes and its width
 * table, tell the graphics library and work out how many text rows and
 * columns the selected window holds.
 *
 *   font     as loaded by font_load; a null pointer changes nothing
 *   returns  the font that was current before, also for a null pointer
 *
 * The header of a font holds at offset 4 the offset of a block of sizes
 * (height at its byte 4, width at byte 5) and at offset 8 the offset of
 * the width table.
 *
 * ORIGINAL: these offsets are added to the offset part of the pointer only.
 */
unsigned char far *far font_bind(unsigned char far *font)
{
    unsigned char far *previous = font_current;
    unsigned char far *metadata;

    if (font != 0) {
        font_current = font;
        width_table = font + *(unsigned int far *)(font + 8);
        metadata = font + *(unsigned int far *)(font + 4);
        font_height = metadata[4];
        font_width = metadata[5];
        glyph_font_set();
        window_text_rows = (unsigned)window_height / font_height;
        window_pixel_width = window_width << 3; /* 8 pixels each */
        window_text_columns = window_pixel_width / font_width;
    }
    return previous;
}
