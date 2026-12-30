/* Fonts, text and text windows.
 * One section a source file: its routines, then its shared variables.
 * Include it as dune2.h says. */
#ifndef DUNE2_E_TEXT_H
#define DUNE2_E_TEXT_H

/* fontload.c: font file loader */
unsigned char far *far font_load(const char far *name);

/* fontbind.c: makes a font the current one */
unsigned char far *far font_bind(unsigned char far *font);

/* fontsize.c: text widths */
int far character_width(unsigned char character);
int far string_width(const char far *text);

/* textdraw.asm: text draw, glyph by glyph */
void far text_draw_backend(const char far *, int, int, int, int);

/* window.c: text window printer */
void far window_prompt_wait(const char far *text, int length, int ink,
                            int paper);
void far window_prompt_set(const char far *text, int length, int ink,
                           int paper);
void far window_paging_enable(void);
void far window_paging_disable(void);
void far window_number_print(int value);
void far window_print(const char far *format, ...);
void far window_flush(void);
char far window_next_character(void);
extern int window_page_lines;
extern int window_cursor_column;    /* v1.07: public */
extern char window_word_wrapped;
extern int window_prompt_length;
extern int window_prompt_ink;
extern int window_prompt_paper;
extern char window_pending_text[85];

/* winselec.c: makes a window the current one, clears it (v1.07: new) */
int far window_select(int index);
int far window_select_clear(int index);
void far window_clear(void);

/* wingeom.c: place and size of a window */
void far window_geometry(int window, int x, int y, int width, int height);

/* winclip.c: keeps the mouse pointer out of a window */
void far mouse_hide_in_window(int index);
void far mouse_show_from_window(void);

/* textcode.c: text codec, string lookup */
/* v1.07: new */
void far text_unescape(const char far *source, char far *destination);
int far text_encode(const unsigned char far *source,
    unsigned char far *destination);
int far text_decode(const char far *source, char far *destination);
const char far *far text_at(const char far *resource, unsigned index);

/* textdata.c: tables of the text codec */
extern unsigned char text_first[16];
extern unsigned char text_second[128];

/* messages.c: texts of the engine library */
extern const char far *memory_heap_error;
extern const char far *file_preload_text;
extern const char far *memory_failure_message;
extern const char far *memory_alloc_message;
extern const char far *cleanup_heap_error;
extern const char far *graphics_driver_error;
extern const char far *graphics_font_error;
extern const char far *error_formats[18];
extern const char far *error_drive_format;
extern const char far *error_open_failure_format;
extern const char far *error_io_failure_format;
extern const char far *startup_manager_error;
extern const char far *startup_source_error;
extern const char far *startup_memory_error;
extern const char far *window_prompt;

/* monotext.asm: text console on a monochrome display */
void far console_print_at(char far *, int, int, int);
void far console_print(char far *);

/* dosprint.asm: text output through DOS */
void far dos_print(const char far *message);

#endif
