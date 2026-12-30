/* Prototypes of the helper routines that adaptations may call.
 *
 * tools/dune2_port_lower.py includes this file in front of every source
 * file of src/dune2 that it translates. It is written in the Borland
 * dialect, like the adaptations of src/native/dos/adaptations.json that use
 * it: int is 16 bits, pointers are far. The tool emits each prototype
 * with host types and the name unchanged; the routines themselves are
 * handwritten C in src/native/dos.
 *
 * Only prototypes of basic types here: the file is read before the
 * program's own headers. */
#ifndef PORT_HELPERS_H
#define PORT_HELPERS_H

/* defined in replace/game/mapview.c */
void far mapview_copy_house_colors(const unsigned char far *from, unsigned char far *to, int shift);

/* defined in replace/game/map.c */
void far map_refresh_mark_neighbors(int index);

/* defined in replace/game/gameinit.c */
void far gameinit_dac_load_palette(const unsigned char far *rgb);
void far row64_sync(void far *map, void far *first, void far *second);

/* defined in replace/engine/files/utility.c */
int far utility_interpolate_half(int maximum);
int far utility_text_char(const char far *text, unsigned index);

/* defined in replace/scenes/wsa.c */
void far *far wsa_far_add(const void far *pointer, long amount);
unsigned long far wsa_record_field(const void far *record, const void far *pointer);
void far *far wsa_record_pointer(const void far *record, unsigned long field);

/* defined in services.c */
void far dos_pass_time(int units, int structures);
void far dos_work_time(long cycles);
void far dos_charge(int cycles);
void far *far dos_map_room(void);
const void far *far dos_zero_record(void);
int far dos_tile_dirty(unsigned tile);
int far dos_manual_questions(void);
int far dos_repeating_reinforcements(void);
int far dos_slabs_stop_decay(void);

#endif
