/* The shared variables of the engine library.
 * One section a source file: its routines, then its shared variables.
 * Include it as dune2.h says. */
#ifndef DUNE2_E_DATA_H
#define DUNE2_E_DATA_H

/* engdata.c: variables of the engine library */
extern int page_selected;
extern int window_index;
extern int window_y;
extern int window_x;
extern int window_width;
extern int window_height;
extern char text_buffer[81];
extern Config game_config;
extern void (far *cleanup_hook)(void);
extern int error_window;
extern int width_base;
extern int font_line_spacing;
extern char font_width;
extern char font_height;
extern unsigned char far *width_table;
extern int graphics_mode;
extern int mouse_x_step;
extern int mouse_y_step;
extern int mouse_x_origin;
extern int mouse_y_origin;
extern int (far *file_error_handler)(int, const char far *);
extern int unused_636e;
extern int (far *memory_retry)(void);
extern int memory_allocation_count;
extern char window_paging;
extern int (far *file_open_error_handler)(int, const char far *);
extern unsigned page_segments[32];
extern unsigned long page_sizes[32];
extern int widget_stipple_color;
extern void (far *window_prompt_callback)(const char far *, int, int, int);
extern int window_paper;
extern int window_ink;
extern unsigned window_text_rows;
extern int window_text_columns;
extern int window_pixel_width;
extern long unused_644f;
extern int unused_6453;
extern int unused_6455;
extern long unused_6457;
extern long unused_645b;
extern int ui_list_dirty;
extern char language_codes[5][4];
extern int driver_selected_effects;
extern int driver_selected_music;
extern int driver_selected_sample;
extern int unused_8f5a;
extern char startup_path[95];
extern unsigned page_alloc_flags[32];
extern int window_cursor_row;
extern int window_cursor_x;
extern int retrace_status;
extern unsigned char far *graphics_palette;
extern char startup_source_directory[95];
extern int disk_error_code;
extern unsigned char far *font_default;
extern unsigned char far *font_current;

#endif
