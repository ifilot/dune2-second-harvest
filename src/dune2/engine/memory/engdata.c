/* The shared variables of the engine library.
 *
 * Directory row 58 (image segment 229C, no code). One original source file
 * with data only: DS:6350..647A initialized, DS:8F5A..90D0 not. The names
 * are assigned, not historical; a name with an address ("unused_636e") stands
 * for a variable that nothing reads. SETUP.EXE has the same variables, 5A94h
 * lower, and says more about some of them.
 *
 * Main data
 *   the screen pages     page_selected, page_segments, page_sizes
 *   the font             font_current, font_default, width_table and the
 *                        sizes beside it
 *   the text window      window_...
 *   the error callbacks  file_error_handler, memory_retry, cleanup_hook
 *
 * Build: bcc -ml.
 */

#include "dune2.h"

#define SCREEN_BUFFERS 32 /* entries of the page tables; 16 are used */
#define PATH_BUFFER    95 /* the space up to the next variable */
#define TEXT_BUFFER    81 /* the space up to the next variable */

/* clang-format off */

/* The variables without an initializer.
 * EXACT: defined in front of the declaration headers, highest address first;
 * the compiler lays them out in the reverse order of their first declaration
 * (dune2.h). */
unsigned char far *font_current;        /* [DS:90CD] the font in use */
unsigned char far *font_default;        /* [DS:90C9] loaded at start-up */
int disk_error_code;                    /* [DS:90C7] set by the disk error
                                         * handler (diskerr.c) */
char startup_source_directory[PATH_BUFFER]; /* [DS:9068] the directory the
                                         * program file was found in
                                         * (startup.c); no reader */
unsigned char far *graphics_palette;    /* [DS:9064] 256 colours of 3
                                         * bytes, set up by gfxinit.c */
char text_buffer[TEXT_BUFFER];          /* [DS:9013] for any formatting */
int retrace_status;                     /* [DS:9011] the common state of the
                                         * retrace bit (retrchk.c) */
int window_cursor_x;                    /* [DS:900F] text cursor, pixels */
int window_cursor_row;                  /* [DS:900D] text cursor, row */
int window_height;                      /* [DS:900B] the selected text */
int window_width;                       /* [DS:9009] window; x and width */
int window_x;                           /* [DS:9007] count 8 pixels */
int window_y;                           /* [DS:9005] */
unsigned int page_alloc_flags[SCREEN_BUFFERS]; /* [DS:8FC5] MEMORY_ bits
                                         * added when a page is allocated */
Config game_config;                     /* [DS:8FBB] DUNE.CFG */
char startup_path[PATH_BUFFER];         /* [DS:8F5C] full path of the
                                         * program file */
int unused_8f5a;                  /* [DS:8F5A] no reader, nor in SETUP */

#include "e_data.h"
#include "e_text.h"
#include "e_files.h"
#include "e_memory.h"

/* The initialized variables, in the order of their addresses. */
void (far *cleanup_hook)(void) = 0;     /* [DS:6350] called by game_cleanup */
int error_window = 1;                   /* [DS:6354] window of the file
                                         * error screen */
int width_base = 0;                     /* [DS:6356] added to each character
                                         * width */
int font_line_spacing = 0;              /* [DS:6358] added to each line */
signed char font_width = 8;             /* [DS:635A] of the current font */
signed char font_height = 8;            /* [DS:635B] */
unsigned char far *width_table = 0;     /* [DS:635C] width of each character */
int graphics_mode = -1;                 /* [DS:6360] display kind */
int mouse_x_step = 0;                   /* [DS:6362] grid the pointer snaps */
int mouse_y_step = 0;                   /* [DS:6364] to, step 0 for none, */
int mouse_x_origin = 0;                 /* [DS:6366] and its origin */
int mouse_y_origin = 0;                 /* [DS:6368] (mousedrv.asm) */
/* [DS:636A] called with an error number and a file name */
int (far *file_error_handler)(int kind, const char far *filename) =
    error_io_failure;
int unused_636e = -1;             /* [DS:636E] no reader, nor in SETUP */
/* [DS:6370] called when an allocation fails */
int (far *memory_retry)(void) = memory_alloc_failure_exit;
int memory_allocation_count = 0;        /* [DS:6374] blocks in use */
char window_paging = 1;                 /* [DS:6376] wait at a full page */
/* [DS:6377] The same for a file that cannot be opened: SETUP sets it so
 * (src/setup/main.c), but neither program calls it. */
int (far *file_open_error_handler)(int kind, const char far *filename) = 0;
int page_selected = 0;                  /* [DS:637B] the page drawn to */
unsigned int page_segments[SCREEN_BUFFERS] = {0}; /* [DS:637D] */
unsigned long page_sizes[SCREEN_BUFFERS] = {0};   /* [DS:63BD] bytes */
int widget_stipple_color = 12;          /* [DS:643D] for disabled widgets */
/* [DS:643F] waits at a full page of text */
void (far *window_prompt_callback)(const char far *text, int length, int a,
                                   int b) = window_prompt_wait;
int window_paper = 12;                  /* [DS:6443] text colours */
int window_ink = 15;                    /* [DS:6445] */
int window_index = 0;                   /* [DS:6447] the selected window */
unsigned int window_text_rows = 25;     /* [DS:6449] text rows and columns */
int window_text_columns = 40;           /* [DS:644B] of that window */
int window_pixel_width = 200;           /* [DS:644D] its width in pixels */
long unused_644f = 0;             /* [DS:644F] no reader, nor in SETUP */
int unused_6453 = -1;             /* [DS:6453] no reader, nor in SETUP */
int unused_6455 = -1;             /* [DS:6455] no reader, nor in SETUP */
long unused_6457 = 0;             /* [DS:6457] no reader, nor in SETUP */
long unused_645b = 0;             /* [DS:645B] no reader, nor in SETUP */
int ui_list_dirty = 0;                  /* [DS:645F] a widget list changed */
/* [DS:6461] the languages, for the names of the text files; read only by
 * SETUP (src/setup/ui.c) */
char language_codes[5][4] = {"ENG", "FRE", "GER", "ITA", "SPA"};
int driver_selected_effects = 0;        /* [DS:6475] what installing the */
int driver_selected_music = 0;          /* [DS:6477] effects, music and */
int driver_selected_sample = 0;         /* [DS:6479] voice driver returned */

/* clang-format on */
