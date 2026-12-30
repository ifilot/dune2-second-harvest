/* File errors: the window that shows one and waits for a key, and the
 * plain forms for the time before graphics are on.
 *
 * Resident segment 2378 (directory row 68), 0003..0325. One original
 * source file; the names are assigned, not historical.
 *
 * file_retry and file_fatal (file.c) call the handler in
 * file_error_handler: at first error_io_failure (engdata.c), and
 * error_handler once main has started the graphics. A handler gets the
 * number of the error, which is the index of its text in error_formats
 * (messages.c), and the name of the file.
 *
 * Build: bcc -ml -y -i64. */
#include <stdio.h>
#include <stdlib.h>
#include "dune2.h"

/* The initialized data of this file, DS:650E..651F. The two literals
 * stand behind the three pointers. */
char far *error_text_cr_space = "\r "; /* [DS:650E] no reader, */
char far *error_text_crlf = "\r\n";    /* [DS:6512] nor in SETUP */
void far *error_backing = 0; /* [DS:6516] what is under the window, while
                              * it is open */

/* [DS:90D2] The disk of the file, as file_archive_drive gives it. The
 * uninitialized data of this file. EXACT: in front of the declaration
 * headers. */
int error_drive;

#include "g_data.h"
#include "g_flow.h"
#include "e_data.h"
#include "e_video.h"
#include "e_text.h"
#include "e_files.h"
#include "e_memory.h"
#include "e_input.h"

/* The code of the Esc key as input_key_read returns it. */
#define ESCAPE 27

/* [2378:0003] Make the current window larger by `amount` times 8 pixels on
 * each of its four sides, or smaller if `amount` is negative, and put the
 * text cursor at its top left. */
static void far error_adjust(int amount)
{
    screen_windows[window_index].x -= amount;
    screen_windows[window_index].y -= amount << 3;
    screen_windows[window_index].width += amount << 1;
    screen_windows[window_index].height += amount << 4;
    window_select(window_index);
    window_cursor_x = window_cursor_row = 0;
}

/* [2378:005F] Show an error and wait for a key: Esc ends the program, any
 * other key returns 1. The part of the screen under the window is saved
 * if there is memory for it and restored at the end.
 *
 * ORIGINAL: without that memory the window stays on the screen.
 * ORIGINAL: for a file that is not listed in the catalogue
 * file_archive_drive gives -1, and the user is asked for disk 0. */
int far error_display(int kind, const char far *filename)
{
    int old_window, key, x, y, width, right, bottom;
    const char far *format;
    unsigned char far *old_font;
    char drive[4];
    int old_page;
    unsigned int height, allocated = 0;

    /* Draw to the screen, in the window for errors, with the default
     * font. */
    mouse_hide();
    format = error_formats[kind];
    old_page = page_select(PAGE_SCREEN);
    old_window = window_select(error_window);
    old_font = font_bind(font_default);
    x = window_x << 3;
    y = window_y;
    width = window_width << 3;
    height = window_height;
    right = x + width - 1;
    bottom = y + height - 1;

    /* Save what is under the window. */
    if (!error_backing) {
        allocated = rectangle_size(window_width, height);
        if (memory_largest_free() >= allocated)
            error_backing = memory_allocate(allocated, 0);
        else
            allocated = 0;
    }
    if (error_backing)
        rectangle_from_page(window_x, window_y, window_width, height,
                            error_backing);

    /* Print the error and, for a file that is missing or cannot be made,
     * which disk to insert. */
    window_clear();
    border_draw(x, y, right, bottom, 15);
    error_adjust(-1); /* the text stays inside the border */
    error_drive = file_archive_drive(filename);
    window_print(format, filename);
    if (kind == ERROR_FILE_NOT_FOUND || kind == ERROR_FILE_CREATE) {
        drive[0] = error_drive + '1';
        drive[1] = 0;
        window_print(error_drive_format, drive, filename);
    }

    /* Wait for a key; Esc ends the program. */
    input_queue_reset();
    key = input_key_read();
    if (key == ESCAPE) {
        window_clear();
        window_print(error_formats[ERROR_FATAL_DISK]);
        input_key_read();
        game_cleanup();
        exit(5);
    }

    /* Put everything back. */
    error_adjust(1);
    if (error_backing)
        rectangle_to_page(window_x, window_y, window_width, height,
                          error_backing);
    window_select(old_window);
    font_bind(old_font);
    page_select(old_page);
    if (allocated) {
        memory_release(error_backing);
        error_backing = 0;
    }
    mouse_show();
    return 1;
}

/* [2378:028C] The handler for a program with graphics: error_display, with
 * page_selected set to the screen for that time. Returns 1, so the
 * caller tries again. */
int far error_handler(int kind, const char far *filename)
{
    int old_page = page_selected;
    page_selected = PAGE_SCREEN;
    error_display(kind, filename);
    page_selected = old_page;
    return 1;
}

/* [2378:02BD] Print that a file cannot be opened and end the program.
 * Nothing in the program calls it. */
int far error_open_failure(int kind, const char far *filename)
{
    printf(error_open_failure_format, filename);
    file_system_started = 0;
    game_cleanup();
    exit(5);
    return 0;
}

/* [2378:02F0] Print the name of the file and the number of the error and
 * end the program. The first value of file_error_handler. */
int far error_io_failure(int kind, const char far *filename)
{
    printf(error_io_failure_format, filename, kind);
    file_system_started = 0;
    game_cleanup();
    exit(5);
    return 0;
}
