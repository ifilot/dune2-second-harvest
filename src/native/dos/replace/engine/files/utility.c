/* Helpers for the two asm blocks of src/dune2/engine/files/utility.c. The
 * translated functions keep their C and call these in place of the asm lines.
 * The calls are in adaptations.json.
 *
 *   utility_interpolate_half   interpolate_step, lines 109..113: the half of
 *                              interpolate_maximum by idiv (truncates toward
 *                              zero, as C's / does)
 *   utility_text_char          number_parse, lines 155..157: the character
 *                              text[index], as a signed byte, widened to a
 *                              word (les bx, mov al, cbw). The original reads
 *                              the byte at offset index of the far pointer;
 *                              the host reads text[index].
 */
#include "../../../dos.h"

/* The asm of interpolate_step: AX = interpolate_maximum / 2, signed. */
int16_t utility_interpolate_half(int16_t maximum)
{
#ifdef MUTATE
    /* MUTATE: a shift instead of a division (differs for negative odd values). */
    return (int16_t)(maximum >> 1);
#else
    return (int16_t)(maximum / 2);
#endif
}

/* The asm of number_parse: the byte text[index], sign-extended (cbw). */
int16_t utility_text_char(const char *text, uint16_t index)
{
#ifdef MUTATE
    /* MUTATE: the byte is taken as unsigned (no cbw sign extension). */
    return (int16_t)(unsigned char)text[index];
#else
    return (int16_t)(signed char)text[index];
#endif
}
