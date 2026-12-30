/* Positions and tiles: taking them apart and putting them together,
 * distance, heading, and steps along a heading.
 *
 * Resident segment 0D17 (directory row 14), 000B..0395. One original
 * source file; the names are assigned, not historical.
 *
 * Main data
 *   Position   a place on the map in 1/256 tile, types.h: x in the low
 *              word, y in the high word. In each word the high byte is
 *              the tile and the low byte the fraction. The asm
 *              statements reach the words as "word ptr pos" and
 *              "word ptr pos+2".
 *   a tile     a tile number, y * 64 + x
 *   a heading  0..255 for a full turn: 0 is up on the map (y falls), 64
 *              is right (x grows)
 *   random_move_x_direction, random_move_y_direction (globals.c)
 *              the step for each heading, 127 for a whole one; y counts
 *              upwards, against the y of a position
 *
 * A routine that ends in asm statements leaves its result in AX, or in
 * DX:AX for a long.
 *
 * Build: bcc -ml -B, through the assembler because of the asm
 * statements. */
/* No warning for a routine that ends without a return statement. */
/* clang-format off */
#pragma warn -rvl
/* clang-format on */

#include "dune2.h"
#include "g_data.h"
#include "g_tiles.h"
#include "e_time.h"

/* [0D17:000B] Whether a position is on the map: both words are below
 * MAP_EDGE. */
int far position_on_map(Position pos)
{
    return (pos & 0xc000c000UL) == 0;
}

/* clang-format off */
/* [0D17:002A] Make a position from its two words. */
Position far position_make(unsigned x, unsigned y)
{
    asm mov ax,x;
    asm mov dx,y;
}

/* [0D17:0035] Make a position from two words with their bytes swapped: from
 * two tile coordinates it makes the upper left corner of the tile. */
Position far position_swap_bytes(unsigned x, unsigned y)
{
    asm mov ax,x;
    asm xchg ah,al;
    asm mov dx,y;
    asm xchg dh,dl;
}

/* [0D17:0044] The tile coordinate x of a position. */
unsigned far position_tile_x(Position pos)
{
    asm mov ax,word ptr pos;
    asm xchg ah,al;
    asm xor ah,ah;
}

/* [0D17:0050] The tile coordinate y of a position. */
unsigned far position_tile_y(Position pos)
{
    asm mov ax,word ptr pos+2;
    asm xchg ah,al;
    asm xor ah,ah;
}

/* [0D17:005C] The x of a position in 1/16 tile. Nothing in the program calls
 * it. */
unsigned far position_pixel_x(Position pos)
{
    asm mov ax,word ptr pos;
    asm mov cl,4;
    asm shr ax,cl;
}

/* [0D17:0068] The y of a position in 1/16 tile. Nothing in the program calls
 * it. */
unsigned far position_pixel_y(Position pos)
{
    asm mov ax,word ptr pos+2;
    asm mov cl,4;
    asm shr ax,cl;
}

/* [0D17:0074] The x word of a position. */
unsigned far position_x(Position pos)
{
    asm mov ax,word ptr pos;
}

/* [0D17:007C] The y word of a position. */
unsigned far position_y(Position pos)
{
    asm mov ax,word ptr pos+2;
}

/* [0D17:0084] The tile number of a position.
 *
 * ORIGINAL: nothing is masked. An x of MAP_EDGE or more spills into the y
 * of the tile number. */
unsigned far position_tile(Position pos)
{
    asm push bx;
    asm mov bx,word ptr pos;
    asm xor bl,bl;
    asm mov ax,word ptr pos+2;
    asm xor al,al;
    asm shr ax,1;
    asm shr ax,1;
    asm or al,bh;
    asm pop bx;
}

/* [0D17:009B] The position of the center of a tile.
 *
 * ORIGINAL: the tile number is not masked; one above the map gives a y
 * outside the map. */
Position far tile_center(unsigned tile)
{
    asm mov ax,tile;
    asm mov dx,ax;
    asm shl dx,1;
    asm shl dx,1;
    asm mov dl,80h;
    asm and ax,3fh;
    asm xchg ah,al;
    asm mov al,80h;
}

/* [0D17:00B2] The approximate distance of two positions, in 1/256 tile: the
 * larger of the two differences plus half the smaller. */
unsigned far position_distance(Position a, Position b)
{
    asm push bx;
    asm push cx;
    asm mov ax,word ptr a;
    asm mov bx,word ptr b;
    asm sub ax,bx;
    asm jns x_positive;
    asm neg ax;
x_positive:
    asm mov bx,word ptr a+2;
    asm mov cx,word ptr b+2;
    asm sub bx,cx;
    asm jns y_positive;
    asm neg bx;
y_positive:
    asm cmp ax,bx;
    asm jg x_larger;
    asm xchg ax,bx;
x_larger:
    asm shr bx,1;
    asm add ax,bx;
    asm pop cx;
    asm pop bx;
}

/* [0D17:00DC] The point halfway between two positions. Nothing in the program
 * calls it.
 *
 * ORIGINAL: the carry of each sum is lost; no two positions on the map
 * have one. */
Position far position_midpoint(Position a, Position b)
{
    asm mov ax,word ptr a;
    asm add ax,word ptr b;
    asm shr ax,1;
    asm mov dx,word ptr a+2;
    asm add dx,word ptr b+2;
    asm shr dx,1;
}

/* [0D17:00F1] Add two positions, x and y each on its own. */
Position far position_add(Position a, Position b)
{
    asm mov ax,word ptr a;
    asm add ax,word ptr b;
    asm mov dx,word ptr a+2;
    asm add dx,word ptr b+2;
}

/* clang-format on */

/* [0D17:0102] The distance of two positions in tiles, rounded.
 *
 * ORIGINAL: the shift keeps the sign, so a distance of 7F80h or more comes
 * out negative. On the map the distance stays below 6000h. */
int far position_tile_distance(Position a, Position b)
{
    return (int)(position_distance(a, b) + 0x80) >> 8;
}

/* [0D17:0123] The heading 0..255 from one position to another. */
unsigned far position_heading(Position from, Position to)
{
    return Desired_Facing256(position_x(from), position_y(from),
                             position_x(to), position_y(to));
}

/* [0D17:0166] The heading from one tile to another, rounded to one of eight
 * directions: 0, 32, 64 .. 224. */
int far tile_heading(unsigned from, unsigned to)
{
    return coarse_heading(tile_x(from), tile_y(from), tile_x(to), tile_y(to));
}

/* [0D17:019F] A random point near a position.
 *
 *   radius   the largest distance, in 1/16 tile
 *   center   not 0: move the point to the center of its tile
 *   returns  the point, or pos itself when the radius is 0 or a
 *            coordinate would be above MAP_EDGE
 *
 * The heading is random. The length is a random number 0..255, halved
 * until it is not above the radius.
 *
 * ORIGINAL: MAP_EDGE itself is accepted although it is off the map. */
Position far random_move(Position pos, unsigned radius, int center)
{
    unsigned x, y;
    Position result;
    unsigned direction, length;

    if (radius == 0) return pos;
    x = position_x(pos);
    y = position_y(pos);
    length = random_next() & 0xff;
    while (length > radius)
        length >>= 1;
    radius = length; /* EXACT: back into the argument */
    direction = random_next() & 0xff;
    /* EXACT: the casts, and no +=. */
    x = x + (((int)(random_move_x_direction[direction] * radius) >> 7) << 4);
    y = y + (((int)(-random_move_y_direction[direction] * radius) >> 7) << 4);
    if (x > MAP_EDGE || y > MAP_EDGE) return pos;
    result = position_make(x, y); /* EXACT: through a local */
    if (center) result = position_center(result);
    return result;
}

/* clang-format off */
/* [0D17:0273] Move a position to the center of its tile. */
Position far position_center(Position pos)
{
    asm mov ax,word ptr pos;
    asm and ax,0ff00h;
    asm add ax,80h;
    asm mov dx,word ptr pos+2;
    asm and dx,0ff00h;
    asm add dx,80h;
}

/* clang-format on */

/* [0D17:028C] Move a position along a heading.
 *
 *   step  in 1/256 tile; more than 255 counts as 255
 *
 * The result is not tested against the map. */
Position far move_heading(Position pos, int heading, unsigned step)
{
    unsigned x, y;
    int dx, dy;

    /* EXACT: an if gives other bytes. */
    step = step < 0xff ? step : 0xff;
    if (step == 0) return pos;
    x = position_x(pos);
    y = position_y(pos);
    dx = random_move_x_direction[heading & 0xff] * step;
    dx += 64; /* EXACT: two statements, and for dy */
    dx >>= 7;
    dy = -random_move_y_direction[heading & 0xff] * step;
    dy += 64;
    dy >>= 7;
    x += dx;
    y += dy;
    return position_make(x, y);
}

/* [0D17:0320] The x of a tile.
 * EXACT: here and in the next two routines the argument has to stay in
 * its place on the stack and take the result; volatile does that. */
unsigned far tile_x(volatile unsigned tile)
{
    tile = tile & 0x3f;
    return tile;
}

/* [0D17:0333] The y of a tile. */
unsigned far tile_y(volatile unsigned tile)
{
    tile = (tile >> 6) & 0x3f;
    return tile;
}

/* [0D17:034A] The tile number of two tile coordinates.
 *
 * ORIGINAL: neither coordinate is masked. */
unsigned far tile_pack(volatile unsigned x, unsigned y)
{
    x |= y << 6;
    return x;
}

/* clang-format off */
/* [0D17:035E] The approximate distance of two tiles, in tiles: the larger of
 * the two differences plus half the smaller, rounded down.
 *
 * ORIGINAL: x is masked to 0..63, y is not. */
unsigned far tile_distance(unsigned a, unsigned b)
{
    asm push dx;
    asm push bx;
    asm push cx;
    asm mov ax,a;
    asm mov bx,b;
    asm and ax,3fh;
    asm and bx,3fh;
    asm sub ax,bx;
    asm jns x_positive;
    asm neg ax;
x_positive:
    asm mov bx,a;
    asm mov dx,b;
    asm mov cl,6;
    asm shr bx,cl;
    asm shr dx,cl;
    asm sub bx,dx;
    asm jns y_positive;
    asm neg bx;
y_positive:
    asm cmp ax,bx;
    asm jg x_larger;
    asm xchg ax,bx;
x_larger:
    asm shr bx,1;
    asm add ax,bx;
    asm pop cx;
    asm pop bx;
    asm pop dx;
}
/* clang-format on */
