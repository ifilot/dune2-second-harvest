/* Recording of the player's input to a file, and its replay.
 *
 * Resident segment 22DA (directory row 61), 0008..01DA. One original source
 * file; the names are assigned, not historical.
 *
 * Main data (keyboard.asm, clock.asm)
 *   recording_mode, recording_file  what is going on and the open file
 *   recording_ticks                 timer ticks since the last record
 *   replay_key, _delay, _x, _y      the record that is to be replayed next
 *   replay_empty                    set while there is no such record
 *
 * A record is a key word and the ticks that passed before it; the record of
 * a pointer event also holds the pointer position, two words. This file
 * takes the key words 41h..44h (41h and 42h are the mouse buttons) and 2Dh
 * (pointer moved) for those. The keyboard code writes the records, and reads
 * all but the first one of a replay.
 *
 * Build: bcc -ml.
 */

#include <stdlib.h>
#include "dune2.h"
#include "e_files.h"
#include "e_input.h"
#include "e_time.h"

/* The seeds of rand() and of the random generator (random.asm), the same
 * for a recording and for its replay. */
#define RANDOM_SEED    0x1234
#define GENERATOR_SEED 0x12344321L

/* [22DA:0008] Stop, start recording into a file, or start replaying one.
 *
 *   mode     RECORDING_OFF, _RECORD or _REPLAY
 *   name     the file; not used to stop
 *
 * Recording writes a new file. Input flag 0800h is set while it runs and
 * a first record with the pointer position is posted. A replay call opens
 * the file if none is open, reads one record from it and, if that record
 * has a position, moves the pointer there. Both seed the two random
 * generators with fixed values when they open the file.
 *
 * ORIGINAL: a replay does not check that the file opened, and it checks
 * the read of the delay word only, not that of the key word before it.
 */
void far recording_control(int mode, const char far *name)
{
    int drives;

    switch (mode) {
    case RECORDING_OFF:
        recording_mode = mode;
        if (recording_file != -1) {
            input_flags_remove(INPUT_RELEASES);
            file_close(recording_file);
        }
        recording_file = -1;
        replay_empty = 1;
        break;
    case RECORDING_RECORD:
        if (recording_file == -1) {
            /* no search of other drives for this file */
            drives = file_set_search_drives(0);
            file_remove(name);
            file_create(name);
            srand(RANDOM_SEED);
            random_generator_state = GENERATOR_SEED;
            recording_file = file_open(name, FILE_READ_WRITE);
            file_set_search_drives(drives);
            recording_mode = mode;
            input_flags_add(INPUT_RELEASES);
            input_event_helper(KEY_NONE); /* pointer position */
        }
        break;
    case RECORDING_REPLAY:
        if (recording_file == -1) {
            recording_file = file_open(name, FILE_READ);
            srand(RANDOM_SEED);
            random_generator_state = GENERATOR_SEED;
        }
        replay_empty = 1;
        file_read(recording_file, &replay_key, 2L);
        if (file_read(recording_file, &replay_delay, 2L) == 2L) {
            /* the codes with a pointer position */
            if ((replay_key >= KEY_MOUSE_LEFT &&
                 replay_key <= KEY_BUTTON_LAST) ||
                replay_key == KEY_NONE) {
                file_read(recording_file, &replay_x, 2L);
                if (file_read(recording_file, &replay_y, 2L) == 2L) {
                    mouse_x = replay_x;
                    mouse_y = replay_y;
                    mouse_buttons = 0;
                    mouse_hide();
                    mouse_show();
                    replay_empty = 0;
                } else {
                    replay_empty = 1;
                }
            } else {
                replay_empty = 0;
            }
        }
        break;
    }
    recording_ticks = 0;
    recording_mode = mode;
}
