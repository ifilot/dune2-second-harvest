/* Scalar types shared by all source files of the game.
 *
 * Borland C++ 3.1, large model: int is 16 bits, long 32, data and code
 * pointers are far unless declared near, structures are packed (no -a).
 * Plain char is signed (the game is built without -K); the records use
 * char where the code extends the sign and unsigned char where it does
 * not. This file and the other record headers declare types and
 * constants only, never a variable or a function: see dune2.h. */
#ifndef DUNE2_TYPES_H
#define DUNE2_TYPES_H

typedef unsigned char Byte;
typedef unsigned Word;
typedef unsigned long Dword;
typedef char far *Text;
typedef unsigned char far *Bytes;

/* A place on the map in 1/256 tile: x in the low word, y in the high.
 * The map is 64 by 64 tiles; a tile number is y * 64 + x. */
typedef unsigned long Position;

/* The position given for a unit that is not on the map yet. */
#define POSITION_NONE 0xffffffffUL

/* An object reference in one word: kind in the top two bits, the number
 * below; for a tile x in bits 1..6 and y in bits 8..13, with bits 0
 * and 7 set (refer.c). 0 is none. */
typedef unsigned Reference;

/* The kinds of a reference, as the routines of refer.c number them:
 * reference_kind returns one, reference_make takes one. */
enum {
    REFERENCE_NONE, REFERENCE_TILE, REFERENCE_UNIT, REFERENCE_STRUCTURE
};

/* The second argument of memory_allocate (memory.c), a set of bits.
 * The routine keeps them in the byte in front of the block. */
#define MEMORY_CLEAR    0x10        /* fill the block with zeros */
#define MEMORY_ALIGNED  0x20        /* the block starts at offset 0 of
                                     * its segment */
#define MEMORY_EXTENDED 0x40        /* take it from the pool in extended
                                     * memory (xmspool.c) */

/* The bits of a Reference: the kind in the top two; in the rest the
 * number of the unit or structure, or the place of the tile (above). */
#define REFERENCE_KIND_BITS         0xc000
#define REFERENCE_UNIT_BITS         0x4000
#define REFERENCE_STRUCTURE_BITS    0x8000
#define REFERENCE_TILE_BITS         0xc000
#define REFERENCE_INDEX_BITS        0x3fff

/* The pools of extended memory (xmspool.c): the first argument of the
 * pool routines. */
#define POOL_BLOCKS     0           /* blocks of memory_allocate */
#define POOL_FILES      1           /* files held in memory (file.c) */

/* The segment word of a far pointer that stands for a place in a pool:
 * F0h and the pool number in its top byte. */
#define POOL_TOKEN_SEGMENT 0xf000

/* The argument of clock_flag_set and clock_flag_clear: which of the two
 * tick counters runs. */
#define CLOCK_FLAG_UI   1           /* clock_ui_ticks */
#define CLOCK_FLAG_GAME 2           /* clock_game_ticks */

/* The smaller and the larger of two values, and a value without its
 * sign. An argument is evaluated twice. */
#define MINIMUM(a, b) (((a) < (b)) ? (a) : (b))
#define MAXIMUM(a, b) (((a) > (b)) ? (a) : (b))
#define MAGNITUDE(v) ((v) < 0 ? -(v) : (v))

/* Pairs of screen or map numbers. */
typedef struct Offset { int x, y; } Offset;
typedef struct Size { int width, height; } Size;

#endif
