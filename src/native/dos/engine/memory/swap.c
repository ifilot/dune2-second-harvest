/* Three routines that change the order of the bytes or words of a value,
 * used for numbers stored high byte first in files and scripts.
 *
 * Replaces src/dune2/engine/memory/swap.asm (segment 29EC, directory row 96):
 *   [29EC:0006] long_swap_bytes   all four bytes in reverse order
 *   [29EC:0015] word_swap_bytes   the two bytes exchanged
 *   [29EC:001F] long_swap_words   the two words exchanged (nothing calls it)
 */
#include <stdint.h>

uint32_t long_swap_bytes(uint32_t value)
{
#ifdef MUTATE
    return (value >> 24) | ((value >> 8) & 0xff00u) | ((value << 8) & 0xff00u) | (value << 24);
#else
    return (value >> 24) | ((value >> 8) & 0xff00u) | ((value << 8) & 0xff0000u) | (value << 24);
#endif
}

uint16_t word_swap_bytes(uint16_t value)
{
    return (uint16_t)((value >> 8) | (value << 8));
}

/* The original returns the high word in AX and the low word in DX of the
 * input swapped: as a long, the words of the value exchanged. */
int32_t long_swap_words(int32_t value)
{
    uint32_t v = (uint32_t)value;
    return (int32_t)((v << 16) | (v >> 16));
}
