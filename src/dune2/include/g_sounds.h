/* Sound effects, voices, music, the sound drivers and the timers.
 * One section a source file: its routines, then its shared variables.
 * Include it as dune2.h says. */
#ifndef DUNE2_G_SOUNDS_H
#define DUNE2_G_SOUNDS_H

/* audio.c: effects, spoken messages, music */
void far audio_effect_play(int index, unsigned long position);
void far audio_voice_play(int index);
void far audio_voice_request(int index);
void far audio_sequence_select(int index);
int far audio_voice_pump(void);
void far audio_effect_control(int owner);
void far *far audio_effect_load(const char far *name);
extern VoiceMessage audio_voice_messages[];
extern int audio_voice_queue[5];
extern int audio_effect_samples[120];
extern int audio_effect_owner;

/* sounddrv.c: sound drivers: install, banks, playing */
void far driver_sample_play(void far *buffer);
void far driver_sequence_play(int sequence);
int far driver_enable_a(int enabled);
int far driver_enable_b(int enabled);
int far driver_query_b(void);
void *far driver_sample_load(const char *name, void *buffer,
    unsigned long size);
void far driver_sample_stop(void);
int far driver_sample_active(void);
void far driver_release(void *buffer);
void far driver_sample_priority(void *buffer, int priority, int volume);
int far driver_initialize(int effects, int music, int sample);
void far driver_shutdown(void);
void *far driver_file_load(const char *name);
void far driver_sequence_volume(int sequence, int volume);
long far driver_bank_load_a(const char *name, void *buffer, long size);
long far driver_bank_load_b(const char *name, void *buffer, long size);
int far driver_sequence_active_b(void);
void far driver_sequence_b_play(int sequence);
void far driver_sequence_b_volume(int sequence, int volume);
void far driver_stop_a(void);
void far driver_stop_b(void);
void far driver_fade_a(void);
void far driver_fade_b(void);
int far driver_install_sample(int index);
void far driver_remove_sample(void);
int far driver_install_b(int index);
void far driver_remove_b(void);
int far driver_install_a(int index);
void far driver_remove_a(void);
extern int driver_choice_flags_a;
extern int driver_slot_index;
extern int driver_choice_flags_b;
extern int driver_sequence_b;
extern void *driver_sequence_buffer_b;
extern int driver_locked_channel;
extern int driver_priority;
extern int driver_timer;
extern const char *driver_sample_names[7];
extern int driver_callback_sequence;

/* audiodrv.asm: timers, sound driver host, sample driver */
void far timer_initialize(void);
void far timer_release(int timer);
void far audio_driver_stop(int handle, void *text);
void far timer_start(int timer);
int far timer_register(void *callback);
void far timer_pause(int timer);
void far timer_set_frequency(int timer, long rate);
int far audio_driver_register(void *image);
void far audio_driver_unregister(int handle);
int far audio_driver_detect(int handle, int port, int irq, int dma,
    int irq_copy);
void far audio_driver_initialize(int handle, int port, int irq, int dma,
    int irq_copy);
void far audio_voc_select(int handle, void *sample, int marker);
void far audio_voc_convert(int handle, void *sample, int marker);
int far audio_play_get_state(int handle);
void far audio_play_start(int handle);
void far audio_play_stop(int handle);
void far audio_play_set_volume(int handle, int volume);
int far audio_sequence_state_size(int handle);
int far audio_sequence_register(int handle, void *bank, int sequence,
    void *buffer, void *controls);
void far audio_sequence_release(int handle, int sequence);
int far audio_auxiliary_size(int handle);
void far audio_auxiliary_set(int handle, void *cache, int size);
unsigned far audio_timbre_request(int handle, int sequence);
void far audio_timbre_install(int handle, int high, int low, void *record);
void far audio_sequence_start(int handle, int sequence);
void far audio_sequence_stop(int handle, int sequence);
int far audio_sequence_get_state(int handle, int sequence);
void far audio_sequence_set_volume(int handle, int sequence, int percent,
    int milliseconds);
void far audio_channel_unlock(int handle, int channel);

#endif
