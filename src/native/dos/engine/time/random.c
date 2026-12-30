/* The random number generator of the game and its seed.
 *
 * Replaces src/dune2/engine/time/random.asm (directory row 94,
 * [29E0:0006] random_next, [332F:6DB2] random_generator_state).
 *
 * The state is a 24-bit shift register in bytes 0 to 2 of the long; byte 3
 * is never read or written. The routine returns byte 0 XOR byte 1 of the
 * new state, 0 to 255, in AX.
 */
#include <stdint.h>

int32_t random_generator_state = 0x12349876;

uint16_t random_next(void)
{
    uint8_t *s = (uint8_t *)&random_generator_state;
    uint8_t b0 = s[0], b1 = s[1], b2 = s[2];
    uint8_t carry, top, a;

    /* The carry starts as bit 1 of byte 0 and goes up through bytes 2
     * and 1, which shift left. */
    carry = (uint8_t)((b0 >> 1) & 1);
    a = (uint8_t)(b0 >> 2);
    top = (uint8_t)(b2 >> 7);
    b2 = (uint8_t)((b2 << 1) | carry);
    carry = top;
    top = (uint8_t)(b1 >> 7);
    b1 = (uint8_t)((b1 << 1) | carry);
    carry = top;

    /* The new top bit of byte 0 is bit 0 of (byte 0 / 4) - byte 0, less 1
     * more if the bit that left byte 1 is 0. Byte 0 shifts right. */
#ifdef MUTATE
    /* MUTATE: the cmc is left out. */
#else
    carry ^= 1;
#endif
    a = (uint8_t)(a - b0 - carry);
    carry = (uint8_t)(a & 1);
    a = (uint8_t)(a >> 1);
    b0 = (uint8_t)((b0 >> 1) | (carry << 7));

    s[0] = b0;
    s[1] = b1;
    s[2] = b2;
    return (uint16_t)(b0 ^ b1);
}
