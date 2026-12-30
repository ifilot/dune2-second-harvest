/* Host form of audiodrv.asm: the timers and the sound driver slots, and
 * what a sound driver is here. */
#ifndef PORT_AUDIODRV_H
#define PORT_AUDIODRV_H
#include <stdint.h>

/* One IRQ 0, for the machine layer: calls timer_irq and keeps the clock of
 * the sound output. To be called every timer_get_divisor() periods (0 for
 * 65536) of a clock of TIMER_HZ. */
enum { TIMER_HZ = 1193182 };
void timer_interrupt(void);
extern uint64_t timer_clock;           /* periods of TIMER_HZ since the start,
                                        * at the last IRQ 0 */
uint64_t timer_now(void);              /* the same at this moment */
extern int16_t timer_irq_installed;    /* 1 while timer_irq has IRQ 0 */
extern void (*timer_old_irq0)(void);   /* the BIOS handler; may be null */

/* The handler itself, [258B:0519]. */
void timer_irq(void);

/* Timers. */
void timer_initialize(void);
int16_t timer_register(void *callback);
void timer_release(int16_t timer);
void timer_release_all(void);
void timer_start(int16_t timer);
void timer_start_all(void);
void timer_pause(int16_t timer);
void timer_pause_all(void);
void timer_set_period_raw(int16_t timer, uint32_t microseconds);
void timer_set_frequency(int16_t timer, int32_t rate);
void timer_set_interval(int16_t timer, uint16_t pit_count);
uint16_t timer_get_divisor(void);

/* An engine driver. Its file begins with the distance to its command
 * table and "Copy"; the host record begins with the same six bytes, and
 * the table holds functions. The first argument of each is the slot. */
typedef void (*driver_routine)(void);
struct driver_command {
    int16_t number; /* -1 ends the table */
    driver_routine routine;
};
struct driver_image {
    uint16_t table_at;
    char signature[14];
    const struct driver_command *commands;
};

/* The description that an engine driver gives of itself. */
struct engine_info {
    uint16_t version;
    int16_t kind;       /* 2 for samples, 3 for music; no reader */
    char identifier[4]; /* suffix of its timbre files */
    const char *device_names;
    int16_t port; /* the default settings of the device */
    int16_t irq;
    int16_t dma;
    int16_t irq_copy;
    int16_t rate; /* calls of command 67h in a second, or -1 */
};

enum {
    COMMAND_DESCRIBE = 0x64,
    COMMAND_DETECT = 0x65,
    COMMAND_OPEN = 0x66,
    COMMAND_SERVICE = 0x67,
    COMMAND_CLOSE = 0x68,
    COMMAND_VOC_SELECT = 0x7b,
    COMMAND_PLAY_STATE = 0x7c,
    COMMAND_PLAY_START = 0x7d,
    COMMAND_PLAY_STOP = 0x7e,
    COMMAND_SET_VOLUME = 0x81,
    COMMAND_GET_VOLUME = 0x82,
    COMMAND_VOC_CONVERT = 0x85,
    COMMAND_STATE_SIZE = 0x96,
    COMMAND_SEQUENCE_REGISTER = 0x97,
    COMMAND_SEQUENCE_RELEASE = 0x98,
    COMMAND_AUXILIARY_SIZE = 0x99,
    COMMAND_AUXILIARY_SET = 0x9a,
    COMMAND_TIMBRE_REQUEST = 0x9b,
    COMMAND_TIMBRE_INSTALL = 0x9c,
    COMMAND_SEQUENCE_START = 0xaa,
    COMMAND_SEQUENCE_STOP = 0xab,
    COMMAND_SEQUENCE_STATE = 0xae,
    COMMAND_SEQUENCE_VOLUME = 0xb1,
    COMMAND_CHANNEL_UNLOCK = 0xc1
};

driver_routine audio_engine_lookup(int16_t slot, int16_t command);
struct engine_info *audio_engine_info(int16_t handle);
int16_t audio_driver_register(void *image);
void audio_driver_unregister(int16_t handle);
int16_t audio_driver_detect(int16_t handle, int16_t port, int16_t irq,
                            int16_t dma, int16_t irq_copy);
void audio_driver_initialize(int16_t handle, int16_t port, int16_t irq,
                             int16_t dma, int16_t irq_copy);
void audio_driver_stop(int16_t handle, void *text);
void audio_engine_shutdown(void *text);

/* One command of the driver each. */
void audio_voc_select(int16_t handle, void *sample, int16_t marker);
void audio_voc_convert(int16_t handle, void *sample, int16_t marker);
int16_t audio_play_get_state(int16_t handle);
void audio_play_start(int16_t handle);
void audio_play_stop(int16_t handle);
void audio_play_set_volume(int16_t handle, int16_t volume);
int16_t audio_sequence_state_size(int16_t handle);
int16_t audio_sequence_register(int16_t handle, void *bank, int16_t sequence,
                                void *buffer, void *controls);
void audio_sequence_release(int16_t handle, int16_t sequence);
int16_t audio_auxiliary_size(int16_t handle);
void audio_auxiliary_set(int16_t handle, void *cache, int16_t size);
uint16_t audio_timbre_request(int16_t handle, int16_t sequence);
void audio_timbre_install(int16_t handle, int16_t high, int16_t low,
                          void *record);
void audio_sequence_start(int16_t handle, int16_t sequence);
void audio_sequence_stop(int16_t handle, int16_t sequence);
int16_t audio_sequence_get_state(int16_t handle, int16_t sequence);
void audio_sequence_set_volume(int16_t handle, int16_t sequence,
                               int16_t percent, int16_t milliseconds);
void audio_channel_unlock(int16_t handle, int16_t channel);

/* From the machine layer. */
void dos_outportb(uint16_t port, uint8_t value);
uint32_t dos_timer_counts(void);       /* counts of TIMER_HZ since the last
                                        * IRQ 0, less than its period */
#endif
