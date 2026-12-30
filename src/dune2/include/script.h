/* Script programs (.EMC files) and the state of one running script. */
#ifndef DUNE2_SCRIPT_H
#define DUNE2_SCRIPT_H

#include "types.h"

struct Script;

/* A routine of the game that a script calls by number.  All of them
 * return unsigned; the script engine pushes the result. */
typedef unsigned (far *ScriptCallback)(struct Script far *script);

/* A loaded script program, 22 bytes. */
typedef struct ScriptImage {
    unsigned far *text;             /* +00 */
    unsigned far *data;             /* +04 the instruction words */
    unsigned far *order;            /* +08 entry offset of each order */
    unsigned order_word_count;      /* +0C */
    unsigned data_word_count;       /* +0E */
    ScriptCallback far *callbacks;  /* +10 table of far routines */
    unsigned owns_storage;          /* +14 */
} ScriptImage;

/* The length of Script.stack, and stack_index of an empty stack. */
#define SCRIPT_STACK 15

/* Script state of a unit, a structure or a team, 53 bytes. */
typedef struct Script {
    unsigned far *instruction;      /* +00 next word, null when idle */
    ScriptImage far *image;         /* +04 */
    unsigned result;                /* +08 what the last callback or
                                     * subroutine returned */
    char entry_marker;              /* +0A index of the first parameter
                                     * of the subroutine (script.c) */
    char stack_index;               /* +0B the stack grows downward */
    int variables[5];               /* +0C */
    int stack[SCRIPT_STACK];        /* +16 */
    char detour;                    /* +34 1 while script_interrupt has
                                     * sent it through another entry */
} Script;

/* Script variables of a unit or structure. */
#define VAR_ORDER   0               /* unit: ACTION_... that started the
                                     * script; structure: 0, and 1 from
                                     * the moment it is destroyed */
#define VAR_STATE   1               /* units: how it dies, 1 run over, -1
                                     * swallowed by a sandworm, else 0 */
#define VAR_PLAYER  3               /* units: house of the player */
#define VAR_LINK    4               /* reference of the partner object */

#endif
