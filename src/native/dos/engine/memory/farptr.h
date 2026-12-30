/* Far pointers on the host.
 *
 * A far pointer is an ordinary host pointer. Conventional memory is one
 * array, dos_memory, standing for the real-mode address space, so that the
 * places which need a segment or an offset (memory.c, the page buffers, the
 * video routines) can have them (docs/classic.md, The machine).
 */
#ifndef DUNE2_PORT_FARPTR_H
#define DUNE2_PORT_FARPTR_H

#include <stdint.h>

/* 1 MB and the 64 KB above it that segment:offset still reaches. Aligned to
 * 16, so that offset 0 of a segment is a paragraph boundary of the host. */
#define DOS_MEMORY_BYTES 0x110000
extern uint8_t dos_memory[DOS_MEMORY_BYTES];

/* FP_SEG, FP_OFF and MK_FP. The first two give the normalized form (offset
 * below 16) and end the program for a pointer outside dos_memory. 0:0 is
 * the null pointer, both ways. */
uint16_t dos_fp_seg(const void *pointer);
uint16_t dos_fp_off(const void *pointer);
void *dos_mk_fp(uint16_t segment, uint16_t offset);

/* farptr.asm */
void *pointer_normalize(void *pointer);
void *pointer_alias(void *pointer);
void *pointer_add(void *pointer, uint32_t displacement);
int32_t pointer_difference(const void *first, const void *second);
void pointer_move(void *destination, const void *source, int32_t length);
uint32_t pointer_swap32(uint32_t value);
uint16_t pointer_swap16(uint16_t value);

#endif
