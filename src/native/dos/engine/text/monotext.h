/* Host replacement of src/dune2/engine/text/monotext.asm. */
#ifndef DUNE2_PORT_MONOTEXT_H
#define DUNE2_PORT_MONOTEXT_H

#include <stdint.h>

/* None of console_clear and console_box is called by the program. */
void console_clear(void);
void console_box(int16_t column, int16_t row, int16_t width, int16_t height,
                 int16_t attribute, int16_t style);
void console_print_at(const char *text, int16_t column, int16_t row,
                      int16_t attribute);
void console_print(char *text);

#endif
