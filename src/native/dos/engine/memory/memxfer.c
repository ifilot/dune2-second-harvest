/* The copy of a far block of any length, and the normalizing of a far
 * pointer. Replaces src/dune2/engine/memory/memxfer.asm [293A:0008..010A].
 *
 * In DOS a segment of F000h or above stands for a place in the pool in
 * extended memory: memory_copy handed such a pointer to pool_copy_from,
 * pool_copy_between or pool_copy_to, and the normalizers left it as it is.
 * On the host a pool pointer is a host pointer, so neither has a case for
 * it. _normalize_axdx [293A:00F4] is memory_normalize with register
 * arguments for the decoders; it has no equal here. */
#include "memxfer.h"

#ifndef MEMXFER_CHUNK_WORDS
#define MEMXFER_CHUNK_WORDS 0x4000u
#endif

/* REP MOVSW: each word is read whole before it is written. */
static void copy_words(uint8_t **to, const uint8_t **from, uint32_t words)
{
    while (words--) {
        uint8_t low = (*from)[0], high = (*from)[1];
        (*to)[0] = low;
        (*to)[1] = high;
        *from += 2;
        *to += 2;
    }
}

/* [293A:0008] Copies size bytes upwards: first size mod 32768 by words and
 * the odd byte, then pieces of 32768. Blocks that overlap get what that
 * order gives; ui/score.c relies on it. Bit 31 of size is lost. */
void memory_copy(const void *source, void *destination, uint32_t size)
{
    const uint8_t *from = source;
    uint8_t *to = destination;
    uint32_t rest = size & 0x7fff;
    uint16_t pieces = (uint16_t)(size >> 15);

    copy_words(&to, &from, rest >> 1);
    if (rest & 1) *to++ = *from++;
    while (pieces--) copy_words(&to, &from, MEMXFER_CHUNK_WORDS);
}

/* [293A:00D2] The same address; only its DOS form changed. */
void *memory_normalize(void *pointer)
{
    return pointer;
}
