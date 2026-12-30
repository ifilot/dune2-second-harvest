/* What sounddrv.c gives to the program, and what it takes from the other
 * modules: g_sounds.h, e_files.h, e_memory.h, e_data.h, e_text.h, e_input.h
 * and e_time.h with the types of the port. */
#ifndef PORT_SOUNDDRV_H
#define PORT_SOUNDDRV_H
#include <stdint.h>

#include "../dos.h"
#include "../engine/input/keyboard.h"        /* effects_enabled, ... */
#include "../engine/memory/memxfer.h"        /* memory_copy */
#include "../engine/memory/xms.h"            /* pool_contains, ... */
#include "../engine/text/monotext.h"         /* console_print_at */

void driver_sample_play(void *buffer);
void driver_sequence_play(int16_t sequence);
int16_t driver_enable_a(int16_t enabled);
int16_t driver_enable_b(int16_t enabled);
int16_t driver_query_b(void);
void *driver_sample_load(const char *name, void *buffer, uint32_t size);
void driver_sample_stop(void);
int16_t driver_sample_active(void);
void driver_release(void *buffer);
void driver_sample_priority(void *buffer, int16_t priority, int16_t volume);
int16_t driver_initialize(int16_t effects, int16_t music, int16_t sample);
void driver_shutdown(void);
void *driver_file_load(const char *name);
void driver_sequence_volume(int16_t sequence, int16_t volume);
int32_t driver_bank_load_a(const char *name, void *buffer, int32_t size);
int32_t driver_bank_load_b(const char *name, void *buffer, int32_t size);
int16_t driver_sequence_active_b(void);
void driver_sequence_b_play(int16_t sequence);
void driver_sequence_b_volume(int16_t sequence, int16_t volume);
void driver_stop_a(void);
void driver_stop_b(void);
void driver_fade_a(void);
void driver_fade_b(void);
int16_t driver_install_sample(int16_t index);
void driver_remove_sample(void);
int16_t driver_install_b(int16_t index);
void driver_remove_b(void);
int16_t driver_install_a(int16_t index);
void driver_remove_a(void);
extern int16_t driver_choice_flags_a;
extern int16_t driver_slot_index;
extern int16_t driver_choice_flags_b;
extern int16_t driver_sequence_b;
extern void *driver_sequence_buffer_b;
extern int16_t driver_locked_channel;
extern int16_t driver_priority;
extern int16_t driver_timer;
extern const char *driver_sample_names[7];
extern int16_t driver_callback_sequence;

/* Constants of file.h, types.h and sound.h. */
#define FILE_READ 1
#define FILE_SEEK_START 0
#define MEMORY_CLEAR 0x10
#define MEMORY_ALIGNED 0x20
#define MEMORY_EXTENDED 0x40
#define SEQUENCE_STOP 0
#define SEQUENCE_FADE 1
#define VOLUME_FULL 255
#endif
