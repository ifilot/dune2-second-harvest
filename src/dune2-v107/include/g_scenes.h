/* Cut scenes, animations and pictures.
 * One section a source file: its routines, then its shared variables.
 * Include it as dune2.h says. */
#ifndef DUNE2_G_SCENES_H
#define DUNE2_G_SCENES_H

/* titles.c: opening titles and introduction */
void far intro(void);
void far intro_logos(void);

/* sequence.c: sequence player of the cut scenes */
void far sequence_start(const void far *scenes, const void far *events,
    int text_base, const void far *audio, const void far *unused);
void far sequence_free(void);
void far sequence_run(void);
void far sequence_frame_advance(unsigned char scene);
int far sequence_tick(int force);
void far sequence_ramp_to_palette(unsigned char far *palette);
void far sequence_caption_draw(char far *text, int y);
extern int sequence_voice_base;
extern void far *sequence_font;
extern int sequence_frame;
extern int sequence_delay;
extern long sequence_deadline;
extern int sequence_audio_index;
extern int sequence_event_index;
extern int sequence_caption_shown;
extern char sequence_ramp_step[18];
extern char sequence_ramp_colors[18];
extern char sequence_ramp_target[18];
extern int sequence_ramp_count;
extern int sequence_ramp_state;

/* meanwhil.c: the "meanwhile" scenes at campaign levels 4 and 8 */
void far meanwhile_show(void);
void far meanwhile_play(const void far *scenes, const void far *events,
    const void far *audio, const void far *extra, int track);
extern unsigned char extra_4_atreides[2];
extern unsigned char extra_8_atreides[2];
extern unsigned char extra_4_ordos[2];
extern unsigned char extra_8_ordos[2];
extern unsigned char extra_4_harkonnen[2];
extern unsigned char extra_8_harkonnen[2];

/* finale.c: finale of the three houses */
void far finale_show(void);
extern unsigned char extra_atreides[2];
extern unsigned char extra_harkonnen[2];
extern unsigned char extra_ordos[2];

/* credits.c: end credits */
void far credits_play(void);
void far credits_load(void);
void far credits_release(void);
void far credits_drop(int tag, void far *pointer);
extern unsigned char far *credits_shadow;
extern char far *credits_buffer;
extern int credits_stage;
extern int credits_timer;
extern int credits_unused;

/* wsa.c: player of WSA animations */
/* v1.07: a file can begin with a palette: palette, wsa_has_palette,
 * palette_size. wsa_width and wsa_height are new too. */
void far *far wsa_open(const char far *name, unsigned char far *buffer,
    long capacity, int buffered, unsigned char far *palette);
void far wsa_close(void far *opaque_record);
int far wsa_display(void far *opaque_record, int frame, int x, int y, int page,
    int effect);
int far wsa_frame_count(void far *opaque_record);
int far wsa_width(void far *opaque_record);
int far wsa_height(void far *opaque_record);
int far wsa_has_palette(void far *opaque_record);
void far *far wsa_add_far_offset(const void far *pointer, long amount);
unsigned long far wsa_frame_offset(const void far *offset_table,
    unsigned frame);
unsigned long far wsa_read_frame_offset(int handle, unsigned frame,
    int palette_size);

/* wsaframe.asm: animation picture drawn clipped to a window */
void far wsa_frame_placement(int x, int y, unsigned width, unsigned height,
    unsigned window_number, unsigned flags, unsigned image_offset,
    unsigned image_segment, unsigned threshold);

/* delta.asm: far block moves, decoders of animation frames */
void far wsa_delta_xor(void far *destination, void far *source);
void far wsa_delta_page(void far *destination, void far *source,
    unsigned width, int copy);

/* picture.c: loading of pictures (ILBM and PBM) */
void far picture_interleave(int source_slot, int target_slot, int planes);
void far picture_deinterleave(int source_slot, int target_slot, int planes);
int far picture_load(const char far *name, int source_slot, int target_slot,
    void far *palette, int mode);

/* dissolve.c: dissolve of a rectangle, pixel by pixel */
void far page_rect_dissolve(int sx, int sy, unsigned width, unsigned height,
    int source_page, int dest_page, unsigned delay, int transparent);
extern unsigned dissolve_orders[520];

/* shuffle.c: copy of a rectangle in shuffled pieces */
void far graphics_shuffled_copy(int sx, int sy, int dx, int dy, unsigned width,
    int height, int source_page, int dest_page);

#endif
