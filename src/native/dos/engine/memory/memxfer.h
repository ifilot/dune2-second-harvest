/* Host replacement of src/dune2/engine/memory/memxfer.asm. */
#ifndef DUNE2_PORT_MEMXFER_H
#define DUNE2_PORT_MEMXFER_H

#include <stdint.h>

void memory_copy(const void *source, void *destination, uint32_t size);
void *memory_normalize(void *pointer);

#endif
