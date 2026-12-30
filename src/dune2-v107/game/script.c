/* The script engine: loads a script program (.EMC file), starts and
 * interrupts a running script, and executes its instructions.
 *
 * Resident segment 136C (directory row 28), 000F..0BB0. One original
 * source file; the names are assigned, not historical. The bytes
 * 136C:0000..000E belong to the segment before. The file defines no
 * data.
 *
 * Main data (script.h)
 *   ScriptImage  a loaded program: the text, the entry offsets, the
 *                instruction words, and the table of game routines the
 *                program may call. unit_script, build_script and
 *                team_script are the three of the game.
 *   Script       the state of one running script: the place of the
 *                next instruction, a result word, 5 variables and a
 *                stack. Every unit, structure and team has one.
 *
 * How the routines relate
 *   script_file_load (gameinit.c) loads a program with
 *   script_resource_load, script_storage_release gives it back. To
 *   start a script a caller attaches the program with
 *   script_state_initialize and picks an entry with
 *   script_state_select_entry. The update passes of units, structures
 *   and teams (unitscr.c, struscr.c, team.c) ask script_ready and then
 *   call script_step for each instruction. script_interrupt starts a
 *   detour through another entry.
 *
 * Build: bcc -ml -y. */
#include "dune2.h"
#include "g_script.h"
#include "g_saves.h"
#include "e_files.h"
#include "e_memory.h"

/* The chunks of an .EMC file: the four letters TEXT, ORDR and DATA, the
 * first one in the low byte. */
#define SCRIPT_TEXT 0x54584554UL
#define SCRIPT_ORDER 0x5244524FUL
#define SCRIPT_DATA 0x41544144UL

/* [136C:000F] Forget the three blocks of a program, and free them when
 * the program owns them. The two counts, the callback table and the flag
 * owns_storage keep their values. */
void far script_storage_release(ScriptImage far *image)
{
    if (image) {
        if (image->owns_storage) {
            if (image->text) memory_release(image->text);
            if (image->order) memory_release(image->order);
            if (image->data) memory_release(image->data);
        }
        image->text = 0;
        image->order = 0;
        image->data = 0;
    }
}

/* [136C:00B0] Load a script program from a file.
 *
 *   name       the file name, with its extension
 *   callbacks  the routines the program calls by number; kept in the
 *              image, not used here
 *   storage    where to put the chunks, one behind the other; null
 *              allocates a block for each, which the image then owns
 *   returns    the size of the chunks together (the low 16 bits); 0
 *              when image or name is null, or the file is
 *              missing or has no ORDR or no DATA chunk
 *
 * What the image held before is released first. The entry offsets (ORDR)
 * are turned to the byte order of the machine here; the instructions
 * (DATA) are turned one by one as they are executed, and the text
 * (TEXT), which may be missing, by the callbacks that read it.
 *
 * ORIGINAL: the handle of chunk_open is not tested; it is -1 for a file
 * that is not a FORM file.
 * ORIGINAL: storage advances as one 32-bit number, so a carry out of the
 * offset would add 1 to the segment. */
unsigned far script_resource_load(const char far *name, ScriptImage far *image,
                                  ScriptCallback far *callbacks,
                                  void far *storage)
{
    unsigned long size, total;
    register int handle, index;

    /* Forget the old program. The new one owns its memory when the caller
     * gives none. */
    if (!image) return 0;
    if (!name) return 0;
    script_storage_release(image);
    total = 0;
    /* image->owns_storage = !storage;
     * EXACT: in assembly, because the address of the image is loaded and
     * saved in front of the test of storage; no form in C that was tried
     * gives that order. 20 is the offset of owns_storage. */
    /* clang-format off */
    asm {
        les bx,image
        push es
        push bx
        mov ax,word ptr storage
        or ax,word ptr storage+2
        jne script_storage_present
        mov ax,1
        jmp short script_store_ownership
    }
script_storage_present:
    _AX = 0;
script_store_ownership:
    asm {
        pop bx
        pop es
        mov word ptr es:[bx+20],ax
    }
    /* clang-format on */
    image->callbacks = callbacks;
    if (file_find(name)) {
        handle = chunk_open(name);
        /* The text, if there is one. */
        size = chunk_length(handle, SCRIPT_TEXT);
        total += size;
        if (size != 0) {
            if (storage) {
                image->text = storage;
                storage = (void far *)((unsigned long)storage + size);
            } else
                image->text =
                    memory_allocate(size, MEMORY_CLEAR | MEMORY_ALIGNED);
            chunk_read(handle, SCRIPT_TEXT, image->text, size);
        }
        /* The entry offsets. */
        size = chunk_length(handle, SCRIPT_ORDER);
        total += size;
        if (size != 0) {
            if (storage) {
                image->order = storage;
                storage = (void far *)((unsigned long)storage + size);
            } else
                image->order =
                    memory_allocate(size, MEMORY_CLEAR | MEMORY_ALIGNED);
            image->order_word_count = size >> 1;
            chunk_read(handle, SCRIPT_ORDER, image->order, size);
            for (index = 0; index < (int)(size >> 1); index++)
                image->order[index] = word_swap_bytes(image->order[index]);
            /* The instructions. */
            size = chunk_length(handle, SCRIPT_DATA);
            total += size;
            if (size != 0) {
                if (storage) {
                    image->data = storage;
                    storage = (void far *)((unsigned long)storage + size);
                } else
                    image->data =
                        memory_allocate(size, MEMORY_CLEAR | MEMORY_ALIGNED);
                chunk_read(handle, SCRIPT_DATA, image->data, size);
                image->data_word_count = size >> 1;
            } else {
                script_storage_release(image);
                total = 0;
            }
        } else {
            script_storage_release(image);
            total = 0;
        }
        chunk_close(handle);
    }
    return total;
}

/* [136C:0399] Attach a program to a script and clear its state. It stands
 * still until an entry is selected. The variables, the result word and
 * the words of the stack are not cleared. */
void far script_state_initialize(Script far *state, ScriptImage far *image)
{
    if (state) {
        state->instruction = 0;
        state->detour = 0;
        state->entry_marker = SCRIPT_STACK + 2;
        state->stack_index = SCRIPT_STACK;
        state->image = image;
    }
}

/* [136C:03DD] Let a script go on at an entry of its program.
 *
 *   entry  index into the ORDR chunk: the type of a unit or structure,
 *          the action of a team
 *
 * ORIGINAL: the entry is not checked against order_word_count, here and
 * in script_interrupt. */
void far script_state_select_entry(Script far *state, unsigned entry)
{
    ScriptImage far *image;
    if (!state) return;
    image = state->image;
    if (!image) return;
    /* v1.07: new; v1.0 kept the stack and a detour under way. */
    script_state_initialize(state, state->image);
    state->instruction = image->data + image->order[entry];
}

/* [136C:0438] Send a running script on a detour through another entry.
 * Its place and its result word are pushed; the instruction OP_RESUME
 * takes them back. Nothing happens when the script stands still or is on
 * a detour already.
 *
 * Not used in play: the one caller, unit_set_action (unitscr.c), wants an
 * action with start 2, and there is none. No script of the game has an
 * OP_RESUME. */
void far script_interrupt(Script far *state, unsigned entry)
{
    ScriptImage far *image;
    if (!script_ready(state)) return;
    /* EXACT: through AX; a plain test compares the byte in memory. */
    _AX = state->detour;
    if (_AX) return;
    image = state->image;
    state->detour = 1;
    /* EXACT: the difference of the pointers as numbers, here and in
     * script_step. */
    state->stack[--state->stack_index] =
        ((long)state->instruction - (long)image->data) / 2;
    state->stack[--state->stack_index] = state->result;
    state->instruction = image->data + image->order[entry];
}

/* [136C:0512] Has this script an instruction to execute? */
int far script_ready(Script far *state)
{
    /* EXACT: three tests, each with its own return. */
    if (!state) return 0;
    if (!state->instruction) return 0;
    if (!state->image) return 0;
    return 1;
}

/* An instruction is a word with the high byte first.
 *
 *   bit 15       a jump; the other 15 bits are the target
 *   bits 8..12   otherwise the operation, OP_...
 *   bit 14       the argument is the low byte, with its sign
 *   bit 13       the argument is the next word
 *   none of them the argument is 0
 *
 * A target counts words from the start of the program. */
#define WORD_JUMP 0x8000
#define WORD_BYTE_ARGUMENT 0x4000
#define WORD_NEXT_ARGUMENT 0x2000

/* clang-format off */
enum {
    OP_JUMP = 0,            /* go to the argument */
    OP_RESULT = 1,          /* the result word is the argument */
    OP_PUSH_STATE = 2,      /* push the result word (STATE_RESULT), or
                             * begin a subroutine (STATE_FRAME) */
    OP_PUSH = 3,            /* push the argument */
    OP_PUSH_TOO = 4,        /* the same */
    OP_PUSH_VARIABLE = 5,   /* push a variable of the script */
    OP_PUSH_LOCAL = 6,      /* push a local word, numbered from 1 */
    OP_PUSH_PARAMETER = 7,  /* push a parameter, numbered from 1 */
    OP_POP_STATE = 8,       /* pop the result word (STATE_RESULT), or
                             * return from a subroutine (STATE_FRAME) */
    OP_POP_VARIABLE = 9,    /* the same places as targets */
    OP_POP_LOCAL = 10,
    OP_POP_PARAMETER = 11,
    OP_DROP = 12,           /* drop words from the stack */
    OP_RESERVE = 13,        /* make room for words on the stack */
    OP_CALLBACK = 14,       /* call a routine of the game by number */
    OP_JUMP_UNLESS = 15,    /* pop a word, go to the argument if it is 0 */
    OP_UNARY = 16,          /* replace the top word: UNARY_... */
    OP_BINARY = 17,         /* combine the two top words */
    OP_RESUME = 18          /* end of the detour of script_interrupt */
};
/* clang-format on */

/* The argument of OP_PUSH_STATE and OP_POP_STATE. */
enum { STATE_RESULT, STATE_FRAME };

/* The argument of OP_UNARY. */
enum { UNARY_NOT, UNARY_NEGATE, UNARY_COMPLEMENT };

#define STACK(i) state->stack[i]
#define POP() STACK(state->stack_index++)
#define PUSH(x) (STACK(--state->stack_index) = (x))
#define BASE state->image->data
/* The words of the frame of a subroutine. entry_marker is the index of
 * the word pushed last in front of the frame: the first parameter. Below
 * it stand the return address, the marker of the caller and the locals. */
#define LOCAL(n) STACK(state->entry_marker + (-((n) + 2)))
#define PARAMETER(n) STACK((n) + state->entry_marker - 1)
/* clang-format off */
#define STOP() { state->instruction = 0; return 0; }
/* clang-format on */

/* [136C:0545] Execute one instruction of a script.
 *
 *   returns  1; 0 when the script stands still or has been stopped: by an
 *            instruction that does not exist, or by a return or resume
 *            with an empty stack
 *
 * A subroutine call takes two instructions: STATE_FRAME pushes the
 * address behind the next word, and that next word is the jump. The
 * caller drops its parameters itself, and so does a script that has
 * called a routine of the game.
 *
 * ORIGINAL: the stack index, the number of a variable and the number of
 * a callback are not checked, nor a divisor of 0. */
int far script_step(Script far *state)
{
    unsigned word;
    int op, arg;
    /* EXACT: two tests, and the words swapped in statements of their
     * own. */
    if (!state) return 0;
    if (!state->instruction) return 0;

    /* Read the instruction and its argument. */
    word = *state->instruction++;
    word = word_swap_bytes(word);
    op = (word >> 8) & 31;
    arg = 0;
    if (word & WORD_JUMP) {
        op = OP_JUMP;
        arg = word & 0x7fff;
    } else if (word & WORD_BYTE_ARGUMENT) {
        arg = (signed char)(word & 0xff); /* EXACT: masked, then cast */
    } else if (word & WORD_NEXT_ARGUMENT) {
        arg = *state->instruction++;
        arg = word_swap_bytes(arg);
    }

    switch (op) {
    /* Jumps, the result word, and the start of a subroutine. */
    case OP_JUMP: state->instruction = BASE + arg; break;
    case OP_RESULT: state->result = arg; return 1; /* EXACT: no break */
    case OP_PUSH_STATE:
        switch (arg) {
        case STATE_RESULT: PUSH(state->result); break;
        case STATE_FRAME:
            PUSH(((long)state->instruction - (long)BASE) / 2 + 1);
            PUSH(state->entry_marker);
            state->entry_marker = state->stack_index + 2;
            break;
        default: STOP();
        }
        break;
    /* To the stack. */
    case OP_PUSH:
    case OP_PUSH_TOO: PUSH(arg); break;
    case OP_PUSH_VARIABLE: PUSH(state->variables[arg]); break;
    /* EXACT: the order of the terms in LOCAL and PARAMETER. */
    case OP_PUSH_LOCAL: PUSH(LOCAL(arg)); break;
    case OP_PUSH_PARAMETER: PUSH(PARAMETER(arg)); break;
    /* The end of a subroutine, and from the stack. */
    case OP_POP_STATE:
        switch (arg) {
        case STATE_RESULT: state->result = POP(); break;
        case STATE_FRAME:
            if (state->stack_index == SCRIPT_STACK) STOP();
            state->entry_marker = POP();
            arg = POP();
            state->instruction = BASE + arg;
            break;
        default: STOP();
        }
        break;
    case OP_POP_VARIABLE: state->variables[arg] = POP(); break;
    case OP_POP_LOCAL: LOCAL(arg) = POP(); break;
    case OP_POP_PARAMETER: PARAMETER(arg) = POP(); break;
    /* EXACT: the casts of these two. */
    case OP_DROP: state->stack_index += (signed char)arg; break;
    case OP_RESERVE: state->stack_index -= (signed char)arg; break;
    /* A routine of the game. */
    case OP_CALLBACK: {
        /* EXACT: through two locals. */
        ScriptCallback far *table = state->image->callbacks;
        ScriptCallback callback = table[arg & 255];
        state->result = callback(state);
        break;
    }
    case OP_JUMP_UNLESS:
        if (!POP()) {
            /* The files have the bit WORD_JUMP in this argument too.
             * EXACT: a statement of its own. */
            arg &= 0x7fff;
            state->instruction = BASE + arg;
        }
        break;
    /* Arithmetic. */
    case OP_UNARY: {
        register int value = POP();
        register int result;
        switch (arg) {
        case UNARY_NOT: result = !value; break;
        case UNARY_NEGATE: result = -value; break;
        case UNARY_COMPLEMENT: result = ~value; break;
        default: STOP();
        }
        PUSH(result);
        break;
    }
    case OP_BINARY: {
        /* The right operand was pushed last. All of them are signed. */
        int right = POP();
        register int left = POP();
        register int result;
        switch (arg) { /* the number of the operator */
        case 0: result = left && right; break;
        case 1: result = left || right; break;
        case 2: result = left == right; break;
        case 3: result = left != right; break;
        case 4: result = left < right; break;
        case 5: result = left <= right; break;
        case 6: result = left > right; break;
        case 7: result = left >= right; break;
        case 8: result = left + right; break;
        case 9: result = left - right; break;
        case 10: result = left * right; break;
        case 11: result = left / right; break;
        case 12: result = left >> right; break;
        case 13: result = left << right; break;
        case 14: result = left & right; break;
        case 15: result = left | right; break;
        case 16: result = left % right; break;
        case 17: result = left ^ right; break;
        default: STOP();
        }
        PUSH(result);
        break;
    }
    case OP_RESUME:
        if (state->stack_index == SCRIPT_STACK) STOP();
        state->result = POP();
        arg = POP();
        state->detour = 0;
        state->instruction = BASE + arg;
        break;
    default: STOP();
    }
    return 1;
}
