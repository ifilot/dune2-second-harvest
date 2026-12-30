/* Host replacement of src/dune2/scenes/delta.asm. */
#ifndef DUNE2_PORT_DELTA_H
#define DUNE2_PORT_DELTA_H

#include <stdint.h>

/* Nothing in the program calls these two. */
void memory_swap(uint16_t first_segment, uint16_t first_off,
                 uint16_t second_segment, uint16_t second_off, uint16_t count);
void memory_move(uint16_t segment, uint16_t source, uint16_t target,
                 uint16_t count);

void wsa_delta_xor(void *destination, void *source);
void wsa_delta_page(void *destination, void *source, uint16_t width,
                    int16_t copy);

#endif
