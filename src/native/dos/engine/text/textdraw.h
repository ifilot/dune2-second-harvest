/* Host replacement of src/dune2/engine/text/textdraw.asm. */
#ifndef DUNE2_PORT_TEXTDRAW_H
#define DUNE2_PORT_TEXTDRAW_H

#include <stdint.h>

/* [29EE:000A] background, foreground of the text being drawn. */
extern uint8_t text_draw_colors[2];

void text_draw_backend(const char *text, int16_t x, int16_t y,
                       int16_t foreground, int16_t background);

#endif
