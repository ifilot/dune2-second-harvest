/* Host replacement of src/dune2/engine/files/decode.asm. */
#ifndef DUNE2_PORT_DECODE_H
#define DUNE2_PORT_DECODE_H

#include <stdint.h>

uint16_t resource_decode4(const void *source, void *target, uint16_t limit);

/* Both buffers start at offset 0 of their segment. */
uint16_t resource_decode3(uint16_t source_segment, uint16_t target_segment);

#endif
