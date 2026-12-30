/* The main program: reads the configuration, checks the memory, starts the
 * engine, the drivers and the graphics, runs the game, and prints how much
 * memory was used.
 *
 * Overlay with the stub segment 327F (directory row 179), 0000..03C5, with
 * the two switch tables. One original source file; the names are assigned,
 * not historical.
 *
 * Main data
 *   game_config  the file DUNE.CFG, written by the setup program (Config,
 *                file.h); main corrects its music and voice members
 *   page_sizes   the sizes of the screen pages and resource slots, in
 *                pairs; graphics_initialize allocates them
 *   memory_...   the counts of the report at the end
 *
 * Build: bcc -ml -d. */
#include <dos.h>
#include <stdio.h>
#include <stdlib.h>
#include "dune2.h"
#include "g_data.h"
#include "g_flow.h"
#include "g_menus.h"
#include "g_sounds.h"
#include "e_data.h"
#include "e_video.h"
#include "e_text.h"
#include "e_files.h"
#include "e_memory.h"
#include "e_input.h"

/* Bytes of conventional memory the game needs without sound, the program
 * itself included, and the size of its pool in extended memory. */
#define MEMORY_NEEDED 542000L
#define EXTENDED_POOL 910000L

/* The initialized data of this file, DS:0094..01A9; the strings come
 * last. */
char *font_name = "new8p.fnt";  /* [DS:0094] */
char *image_name = "DUNE2.EXE"; /* [DS:0098] for ovrint.c */
long memory_conventional = 0;   /* [DS:009C] the size of the program */
long memory_total = 0;          /* [DS:00A0] that and the free memory */
long memory_buffers = 0;        /* [DS:00A4] only read here, always 0 */

/* [327F:0000] The main program.
 *
 *   returns  0 at the end of the game, or without a game when
 *            graphics_initialize fails; 1 when the engine does not start.
 *            The other errors leave through exit
 *
 * DEFECT: the size of the program is a signed word of paragraphs, so a
 * block of 512 KB or more would count as negative.
 * ORIGINAL: the memory for the music depends on the music driver of the
 * configuration, before drivers 8..12 are replaced by number 1.
 * DEFECT: extra is signed. With a voice driver and any music it passes
 * 32767 and counts as negative, so 65536 bytes too few are asked for; in
 * v1.0 that took a voice driver and a music driver other than 1.
 * ORIGINAL: the test of debug_mode guards nothing. */
int main(int argc, char **argv)
{
    long value; /* a number of bytes, once a pointer */
    char text[200];
    int extra;
    int i;

    /* v1.07: the configuration is read before the memory is measured, and
     * the memory for the drivers counts in the test below. In v1.0 the
     * test left them out. */
    if (!config_read("DUNE.CFG", &game_config)) {
        printf("\r\nThe setup program must be run first.\r\n\r\n");
        exit(0);
    }

    /* More memory for the drivers. v1.07: other figures; v1.0 had 6000 for
     * every voice driver and 24000 for music driver 1. */
    extra = 0;
    if (game_config.voice) {
        extra += 16000;
        if (game_config.voice == 4) extra += 2000; /* ALGDIG.ADV */
    }
    if (game_config.music == 1)
        extra += 23000;
    else if (game_config.music)
        extra += 30000;

    /* The word at offset 3 of the DOS memory control block, one paragraph
     * in front of the program: the size of the block. */
    memory_conventional = (long)peek(_psp - 1, 3) << 4;
    memory_total = memory_largest_free() + memory_conventional;
    value = memory_total - (extra + MEMORY_NEEDED);
    if (value < 0) {
        printf("Insufficient memory by %ld bytes.\r\n", -value);
        exit(1);
    }

    /* Start the engine: with extended memory it gets a pool there and the
     * overlays may use it. */
    if (game_config.extended) {
        if (startup_initialize("DUNE2.EXE",
                               extra + MEMORY_NEEDED - memory_conventional,
                               EXTENDED_POOL, 1))
            return 1;
    } else {
        if (startup_initialize("DUNE2.EXE",
                               extra + MEMORY_NEEDED - memory_conventional,
                               0, 0))
            return 1;
    }

    /* Voices need extended memory: see whether one byte can be had. */
    if (game_config.extended) {
        value = (long)memory_allocate(1, MEMORY_EXTENDED);
        if (!value)
            game_config.voice = 0;
        else
            memory_release((void far *)value);
    } else
        game_config.voice = 0;

    /* Without a mouse, keys move the pointer and click (keyboard.asm). */
    if (!game_config.mouse)
        input_flags_add(INPUT_KEYPAD_MOUSE | INPUT_ENTER_CLICKS);

    /* The five kinds of display the setup program may name are run alike. */
    graphics_mode = GRAPHICS_MGA;
    switch (game_config.video) {
    case 7:
    case 8:
    case 10:
    case 11:
    case 12:
        graphics_mode = GRAPHICS_MGA;
        break;
    default:
        printf("Unrecognized graphic mode!\r\n");
        game_cleanup();
        exit(1);
    }

    /* The music drivers 8..12, ADLIB.ADV to SBP1FM.ADV, are replaced by
     * number 1, ALFX.DRV (driver_choices_b, sounddrv.c). */
    switch (game_config.music) {
    case 8:
    case 9:
    case 10:
    case 11:
    case 12:
        game_config.music = 1;
        break;
    default: break; /* EXACT */
    }

    /* The page buffers: an even slot and the odd one behind it are the same
     * memory. Slots 0 and 1 are the screen itself. */
    page_sizes[PAGE_SCREEN] = page_sizes[SLOT_SCREEN] = 64000L;
    page_sizes[PAGE_BACK] = page_sizes[SLOT_BACK] = 64500L;
    page_sizes[PAGE_WORK] = page_sizes[SLOT_WORK] = 64000L;
    /* v1.07: v1.0 had 63390. */
    page_sizes[SLOT_SPRITES - 1] = page_sizes[SLOT_SPRITES] = 64781L;
    /* v1.07: v1.0 had 40818. The 210 bytes more are two structures and two
     * stamps, by which the pools in slot 9 have grown (initialize_game). */
    page_sizes[SLOT_GAME - 1] = page_sizes[SLOT_GAME] = GAME_BUFFER_BYTES;

    /* Start the sound and the screen, and run the game. */
    if (!game_config.extended) game_config.voice = 0;

    driver_initialize(game_config.sound, game_config.music, game_config.voice);
    if (graphics_initialize(graphics_mode, font_name, 1)) {
        file_error_handler = error_handler;
        memory_retry = memory_failure_exit;
        mouse_disabled = 0;
        game_run(argc, argv);
    }

    game_cleanup();
    printf(text_string(STR_THANK_YOU_FOR_PLAYING_DUNE));

    if (!debug_mode) { /* EXACT */
    }

    /* The memory report. */
    value = 0;
    for (i = SLOT_BACK; i <= SLOT_GAME; i += 2)
        value += page_sizes[i];

    sprintf(text,
            "Program in memory: %ld\r"
            "Buffer allocations: %ld\r"
            "Misc allocations: %ld\r"
            "Spare RAM: %ld\r"
            "DOS prompt memory free must be %ld.\r",
            memory_conventional, value,
            memory_peak_used - (value + memory_buffers),
            memory_total -
                (memory_conventional + memory_peak_used - memory_buffers),
            memory_conventional + memory_peak_used - memory_buffers);
    console_print_at(text, 0, 18, 2); /* on a monochrome display */
    return 0;
}
