/* Where the player may have the game other than the original made it: a
 * switch for each such adaptation, off until the host sets it (host/main.c).
 * A file of its own, because the host is also linked without the game, and
 * services.c needs that. */
#include "rtl/dos_rtl.h"

#include <stdbool.h>

/* for the game: port_helpers.h */
int16_t dos_manual_questions(void);
int16_t dos_repeating_reinforcements(void);
int16_t dos_slabs_stop_decay(void);

/* Whether the questions about the printed manual are asked, as the original
 * does (H1). --no-manual-questions leaves them out. */
static bool questions_left_out;

int16_t dos_manual_questions(void) { return !questions_left_out; }

void dos_leave_out_questions(void) { questions_left_out = true; }

/* The changes of 1.0.7+ to the program of v1.07 (H2, H3), off as the original
 * is: --repeating-reinforcements and --slabs-stop-decay. */
static bool reinforcements_repeat, slabs_stop_decay;

int16_t dos_repeating_reinforcements(void) { return reinforcements_repeat; }
int16_t dos_slabs_stop_decay(void) { return slabs_stop_decay; }

void dos_repeat_reinforcements(void) { reinforcements_repeat = true; }
void dos_stop_decay_on_slabs(void) { slabs_stop_decay = true; }
