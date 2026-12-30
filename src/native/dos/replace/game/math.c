/* Replacements of the functions of src/dune2/game/math.c that are assembly
 * throughout (their six asm blocks, lines 90..151, are the whole of each
 * function). Desired_Facing256 is plain C and is not here.
 *
 * Replaced (overlay, stub segment 32C0, src/dune2/game/math.c):
 *   [32C0:0102] Fixed_To_Cardinal (unsigned, unsigned left, unsigned right)
 *   [32C0:012E] Cardinal_To_Fixed (unsigned, unsigned divisor, unsigned numerator)
 *
 * The overlay is not in the resident image: each function is proved against
 * a nasm copy of its instructions (tests/native/dos/math_check.py), not
 * against the bytes of the EXE.
 *
 * Arithmetic is 16-bit as in the original: the products and the halvings are
 * computed in 32 bits as DX:AX is.
 */
#include <stdint.h>

/* left * right / 256, rounded, or FFFFh when that does not fit in 16 bits.
 * The product plus 128 is in DX:AX; its middle two bytes are the result, and
 * when the top byte is not 0 the result is FFFFh. */
uint16_t Fixed_To_Cardinal(uint16_t left, uint16_t right)
{
    uint32_t p = (uint32_t)left * (uint32_t)right + 128u;

#ifdef MUTATE
    /* MUTATE: the top byte is tested with a shift one too few. */
    if ((p >> 23) != 0)
#else
    if (((p >> 24) & 0xffu) != 0)
#endif
        return 0xffffu;
    return (uint16_t)(p >> 8);
}

/* numerator * 256 / divisor, rounded down, or FFFFh when the divisor is 0.
 * While the product (DX:AX) does not fit in 16 bits, the product and the
 * divisor are halved, rounding up. */
uint16_t Cardinal_To_Fixed(uint16_t divisor, uint16_t numerator)
{
    uint32_t v = (uint32_t)numerator << 8;
    uint16_t b = divisor;

    while ((v >> 16) != 0) {
        v = (v + 1u) >> 1;
#ifdef MUTATE
        /* MUTATE: the divisor is halved without rounding up. */
        b = (uint16_t)(b >> 1);
#else
        b = (uint16_t)((uint16_t)(b + 1u) >> 1);
#endif
    }
    if (b == 0) return 0xffffu;
    return (uint16_t)(v / b);
}
