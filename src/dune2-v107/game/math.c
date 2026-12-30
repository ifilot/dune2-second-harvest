/* The heading between two points, and multiplication and division with
 * fractions of 256.
 *
 * Overlay, stub segment 32C0 (directory row 195), 0000..016F. One
 * original source file; the names are assigned, not historical. The
 * addresses are offsets inside the overlay.
 *
 * Build: bcc -ml -B, through the assembler because of the asm
 * statements.
 * EXACT: no public routine may get another name. The assembler orders
 * the public names by a value computed from their letters, and the
 * entries of the overlay are numbered in that order. */
#pragma inline
#include "dune2.h"

/* [DS:1E46] The heading at which each quarter of the circle begins, by the
 * quadrant number of Desired_Facing256. */
unsigned quadrants[4] = {64, 128, 0, 192};

/* [DS:1E4E] The slopes, times 256, of the headings that divide half a
 * quarter: the entry i is 256 times the longer side by the shorter one
 * for a heading of i units (of 256 to the full turn) from the axis. Entry
 * 0 stands for an endless slope. */
unsigned long slopes[32] = {16383, 10428, 5210, 3470, 2599, 2075, 1725, 1475,
                            1286,  1140,  1022, 925,  843,  774,  715,  663,
                            618,   577,   541,  508,  478,  451,  427,  404,
                            383,   363,   345,  328,  311,  296,  282,  268};

/* The public routines of this file. This block stands in front of
 * the declaration headers. */
unsigned far Desired_Facing256(int from_x, int from_y, int to_x, int to_y);
unsigned far Fixed_To_Cardinal(unsigned left, unsigned right);
unsigned far Cardinal_To_Fixed(unsigned divisor, unsigned numerator);

#include "g_tiles.h"

/* [32C0:0000] The heading from one point to another.
 *
 *   returns  0..255 for a full turn: 0 is up (y falls), 64 is right (x
 *            grows); 64 when the two points are the same
 *
 * The quadrant is 0 for right and down, 1 for left and down, 2 for right
 * and up, 3 for left and up. The search in slopes gives the number of
 * units, 0..32, between the heading and the nearer axis; counted from the
 * vertical axis that is 0..64.
 *
 * DEFECT: the search reads slopes[32], behind the table, before it tests
 * the index. The index decides, so the value read has no effect. */
unsigned far Desired_Facing256(int from_x, int from_y, int to_x, int to_y)
{
    register int dx = to_x - from_x, dy = to_y - from_y;
    int i;
    unsigned long ratio;
    int base, vertical, quadrant;
    /* v1.07: new; the two parts of a long way are halved. The result is the
     * same, or one unit off in about 1 of 400 such ways. */
    if (MAGNITUDE(dx) + MAGNITUDE(dy) > 8000) {
        dx >>= 1;
        dy >>= 1;
    }
    quadrant = 0;
    if (dy <= 0) {
        quadrant |= 2;
        dy = -dy;
    }
    if (dx < 0) {
        quadrant |= 1;
        dx = -dx;
    }
    base = quadrants[quadrant];
    vertical = 0; /* EXACT: not an initializer */
    ratio = 32767;
    if (dx >= dy) {
        if (dy) ratio = ((long)dx << 8) / dy;
    } else {
        vertical = 1;
        if (dx) ratio = ((long)dy << 8) / dx;
    }
    /* EXACT: the tests in this order. */
    for (i = 0; slopes[i] > ratio && i < 32; i++)
        ;
    if (!vertical) i = 64 - i;
    /* EXACT: the else after a return. */
    if (quadrant == 0 || quadrant == 3)
        return (base + 64 - i) & 255;
    else
        return (base + i) & 255;
}

/* [32C0:0102] Multiply by a fraction: left * right / 256, rounded, or FFFFh
 * when that does not fit in 16 bits. */
unsigned far Fixed_To_Cardinal(unsigned left, unsigned right)
{
    unsigned result;
    /* The product and 128 in DX:AX, then its middle two bytes in AX. */
    /* clang-format off */
    asm {
        mov dx,left
        mov ax,right
        mul dx
        add ax,128
        adc dx,0
        mov al,ah
        mov ah,dl
        cmp dh,0
        je fixed_multiply_done
        mov ax,0ffffh
    }
fixed_multiply_done:
    asm {
        mov result,ax
    }
    /* clang-format on */
    return result;
}

/* [32C0:012E] Divide to a fraction: numerator * 256 / divisor, rounded down,
 * or FFFFh when the divisor is 0.
 *
 * ORIGINAL: a numerator above 255 makes the product longer than 16 bits.
 * Product and divisor are then halved, rounding up, until the product
 * fits, so the result is not exact; a divisor of FFFFh becomes 0 in the
 * first halving and gives FFFFh. */
unsigned far Cardinal_To_Fixed(unsigned divisor, unsigned numerator)
{
    unsigned result;
    /* DX:AX = numerator * 256, BX = divisor. */
    /* clang-format off */
    asm {
        mov ax,numerator
        xor dh,dh
        mov dl,ah
        mov ah,al
        xor al,al
        mov bx,divisor
    }
fixed_divide_reduce:
    asm {
        cmp dx,0
        je fixed_divide_ready
        add ax,1
        adc dx,0
        shr dx,1
        rcr ax,1
        add bx,1
        shr bx,1
        jmp fixed_divide_reduce
    }
fixed_divide_ready:
    asm {
        mov result,0ffffh
        cmp bx,0
        je fixed_divide_done
        div bx
        mov result,ax
    }
fixed_divide_done:
    asm {
    }
    /* clang-format on */
    return result;
}
