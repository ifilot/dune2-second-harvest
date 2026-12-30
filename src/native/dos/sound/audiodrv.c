/* Timers and sound drivers: the host form of sound/audiodrv.asm (resident
 * segment 258B, 000E..18EA).
 *
 * The timers are as in DOS: sixteen slots for the program and one for the
 * handler of IRQ 0 that was there before; the shortest period of the slots
 * in use is the period of the interrupt. What calls timer_interrupt is the
 * machine layer; there is no interrupt, so CLI and the flags have no
 * counterpart, nor has the stack of the handler with its guard. The data
 * segment kept for each callback is not needed either.
 *
 * The driver slots are as in DOS too, but a command table holds host
 * functions (struct driver_image). The built-in driver for a DIGPAK player
 * (digi_...) is not here: its player is a DOS program, and v1.0 has none.
 * An image of one is refused. The 29 command entries that nothing in the
 * program calls are not here.
 *
 * A slot number outside the tables is not checked for in DOS and reads or
 * writes next to them; here the call does nothing. */
#include "audiodrv.h"
#include "output.h"
#include "sbdig.h"
#include <string.h>

enum {
    SLOTS = 16, /* timer slots, and also driver slots */
    CHAIN_SLOT = 16,
    BIOS_PERIOD = 54925, /* microseconds for 65536 counts */
    NO_TIMER = -1,
    TIMER_FREE = 0,
    TIMER_STOPPED = 1,
    TIMER_RUNNING = 2,
    PIC_COMMAND = 0x20,
    PIC_END_INTERRUPT = 0x20,
    PIT_CHANNEL0 = 0x40,
    PIT_CONTROL = 0x43,
    PIT_CHANNEL0_MODE3 = 0x36,
    DRIVER_VERSION = 0xd3, /* digi_version: the newest driver accepted */
    NO_SERVICE = -1
};

typedef void (*timer_callback)(void);

/* The state of the timers, [258B:000E..0131]. */
static uint16_t timer_count;
static uint16_t timer_irq_busy;
static timer_callback timer_callbacks[SLOTS + 1];
static uint16_t timer_states[SLOTS + 1];
static uint32_t timer_elapsed[SLOTS + 1]; /* microseconds */
static uint32_t timer_periods[SLOTS + 1];
static uint32_t tick_period;
static uint16_t timer_current;
static uint16_t pit_divisor;

uint64_t timer_clock;
int16_t timer_irq_installed;
void (*timer_old_irq0)(void);

/* The state of the drivers, [258B:0132..01BD]. */
static const struct driver_command *driver_tables[SLOTS];
static int16_t driver_timers[SLOTS];
static uint16_t driver_ready[SLOTS];

/*--------------------------------------------------------------------------
 * The timers. */

uint64_t timer_now(void)
{
    return timer_clock + dos_timer_counts();
}

/* One IRQ 0. The sound output gets its clock here, and a sample that has
 * ended since the last call is noted before the callbacks run. */
void timer_interrupt(void)
{
    timer_clock += pit_divisor ? pit_divisor : 65536;
    sbdig_service(timer_clock);
    timer_irq();
    output_mark();
}

/* [258B:0519] Add the period of the interrupt to the elapsed time of every
 * running slot and call the slots that are due, each once. What is left
 * over stays. A callback that changes the period of the interrupt sets
 * timer_current to -1, and the loop starts over with slot 0. A call while
 * the handler is active only acknowledges the interrupt. */
void timer_irq(void)
{
    if (!timer_irq_busy) {
        timer_irq_busy = 1;
        timer_current = 0;
        do {
            unsigned slot = timer_current;
            if (timer_states[slot] == TIMER_RUNNING) {
                uint32_t elapsed = timer_elapsed[slot] + tick_period;
                if (elapsed >= timer_periods[slot]) {
                    timer_elapsed[slot] = elapsed - timer_periods[slot];
                    if (timer_callbacks[slot]) timer_callbacks[slot]();
                } else
                    timer_elapsed[slot] = elapsed;
            }
            timer_current++;
        } while (timer_current <= CHAIN_SLOT);
        timer_irq_busy = 0;
    }
    dos_outportb(PIC_COMMAND, PIC_END_INTERRUPT);
}

/* [258B:05F0] Free all slots. No slot has the period -1, so that
 * timer_recompute sees a change. */
static void timer_reset(void)
{
    tick_period = 0xffffffff;
    memset(timer_states, 0, sizeof timer_states);
    memset(timer_elapsed, 0, sizeof timer_elapsed);
    memset(timer_periods, 0, sizeof timer_periods);
}

/* [258B:062C] The callback of slot 16. */
static void timer_chain(void)
{
    if (timer_old_irq0) timer_old_irq0();
}

/* [258B:0633] */
static void timer_install_irq(void)
{
    timer_callbacks[CHAIN_SLOT] = timer_chain;
    timer_irq_installed = 1;
}

/* [258B:0681] A handler that is active goes on with slot 0. */
static void timer_restore_irq(void)
{
    timer_current = 0xffff;
    timer_irq_installed = 0;
}

/* [258B:06B3] */
static void timer_program_pit(uint16_t divisor)
{
    timer_clock = timer_now(); /* the counter begins anew */
    dos_outportb(PIT_CONTROL, PIT_CHANNEL0_MODE3);
    pit_divisor = divisor;
    dos_outportb(PIT_CHANNEL0, (uint8_t)divisor);
    dos_outportb(PIT_CHANNEL0, (uint8_t)(divisor >> 8));
}

/* [258B:06DC] Set the time between two interrupts. */
static void timer_set_tick(uint16_t microseconds)
{
    uint16_t divisor = 0;
    if (microseconds < BIOS_PERIOD)
        divisor = (uint16_t)((uint32_t)microseconds * 10000 / 8380);
    timer_program_pit(divisor);
}

/* [258B:0750] Make the shortest period of all slots in use the period of
 * the interrupt.
 *
 * DEFECT: a change clears the elapsed time of all slots, and a slot that
 * has no period yet counts with 0. */
static void timer_recompute(void)
{
    uint32_t shortest = 0xffffffff;
    int slot;

    for (slot = 0; slot <= CHAIN_SLOT; slot++)
        if (timer_states[slot] != TIMER_FREE && timer_periods[slot] < shortest)
            shortest = timer_periods[slot];
    if (shortest == tick_period) return;
    timer_current = 0xffff;
    tick_period = shortest;
    timer_set_tick((uint16_t)shortest);
    memset(timer_elapsed, 0, sizeof timer_elapsed);
}

/* [258B:07E4] Empty the driver slots and set the count of timers to 0. The
 * timer slots are cleared when the first timer is registered. */
void timer_initialize(void)
{
    int slot;

    timer_count = 0;
    timer_irq_busy = 0;
    for (slot = 0; slot < SLOTS; slot++) {
        driver_tables[slot] = 0;
        driver_timers[slot] = NO_TIMER;
        driver_ready[slot] = 0;
    }
}

/* [258B:0831] Free a timer slot; -1 and a free slot are ignored. With the
 * last timer the interval timer goes back to 65536 counts and IRQ 0 to its
 * old handler.
 *
 * ORIGINAL: the period of the interrupt is not computed again when other
 * timers remain. */
void timer_release(int16_t timer)
{
    if (timer < 0 || timer > CHAIN_SLOT) return;
    if (timer_states[timer] == TIMER_FREE) return;
    timer_states[timer] = TIMER_FREE;
    if (--timer_count) return;
    timer_program_pit(0);
    timer_restore_irq();
}

/* [258B:0892] The divisor of the interval timer, 0 for 65536. */
uint16_t timer_get_divisor(void)
{
    return pit_divisor;
}

/* [258B:098C] */
void timer_release_all(void)
{
    int16_t slot;
    for (slot = SLOTS - 1; slot >= 0; slot--) timer_release(slot);
}

/* [258B:0A0F] Set the period of a timer. Its elapsed time starts from 0;
 * the slot counts as stopped while the period of the interrupt is computed
 * again. */
void timer_set_period_raw(int16_t timer, uint32_t microseconds)
{
    uint16_t state;

    if (timer < 0 || timer > CHAIN_SLOT) return;
    state = timer_states[timer];
    timer_states[timer] = TIMER_STOPPED;
    timer_periods[timer] = microseconds;
    timer_elapsed[timer] = 0;
    timer_recompute();
    timer_states[timer] = state;
}

/* [258B:0A63] Let a stopped timer run. A free slot stays free. */
void timer_start(int16_t timer)
{
    if (timer < 0 || timer > CHAIN_SLOT) return;
    if (timer_states[timer] == TIMER_STOPPED)
        timer_states[timer] = TIMER_RUNNING;
}

/* [258B:0A8B] Take a free timer slot, in the stopped state. The first timer
 * also takes IRQ 0 and starts slot 16, which keeps the old handler at its
 * rate.
 *
 *   returns  the slot, 0 to 15, or -1 when none is free */
int16_t timer_register(void *callback)
{
    int16_t slot;

    for (slot = 0; timer_states[slot] != TIMER_FREE;)
        if (++slot == SLOTS) return NO_TIMER;
    timer_states[slot] = TIMER_STOPPED;
    timer_callbacks[slot] = (timer_callback)callback;
    if (++timer_count == 1) {
        /* timer_reset frees the new slot too. */
        timer_reset();
        timer_states[CHAIN_SLOT] = TIMER_STOPPED;
        timer_install_irq();
        timer_set_period_raw(CHAIN_SLOT, BIOS_PERIOD);
        timer_start(CHAIN_SLOT);
        timer_states[slot] = TIMER_STOPPED;
    }
    return slot;
}

/* [258B:0B35] */
void timer_start_all(void)
{
    int16_t slot;
    for (slot = SLOTS - 1; slot >= 0; slot--) timer_start(slot);
}

/* [258B:0B53] Stop a running timer. Its elapsed time is kept. */
void timer_pause(int16_t timer)
{
    if (timer < 0 || timer > CHAIN_SLOT) return;
    if (timer_states[timer] == TIMER_RUNNING)
        timer_states[timer] = TIMER_STOPPED;
}

/* [258B:0B7B] */
void timer_pause_all(void)
{
    int16_t slot;
    for (slot = SLOTS - 1; slot >= 0; slot--) timer_pause(slot);
}

/* [258B:0B99] Set the period of a timer from a rate in hertz. The rate is
 * taken as unsigned; 0 is a divide error in DOS and ignored here. */
void timer_set_frequency(int16_t timer, int32_t rate)
{
    if (rate) timer_set_period_raw(timer, 1000000 / (uint32_t)rate);
}

/* [258B:0BD9] Set the period of a timer from a divisor of the interval
 * timer; 0 stands for 65536. */
void timer_set_interval(int16_t timer, uint16_t pit_count)
{
    timer_set_period_raw(timer, pit_count ? (uint32_t)pit_count * 10000 / 11932
                                          : BIOS_PERIOD);
}

/*--------------------------------------------------------------------------
 * The drivers. */

/* [258B:04C6] The routine of a driver for a command, or null. In DOS a
 * command of -1 finds the end of the table; no caller sends it. */
driver_routine audio_engine_lookup(int16_t slot, int16_t command)
{
    const struct driver_command *entry;

    if (slot < 0 || slot >= SLOTS) return 0;
    entry = driver_tables[slot];
    if (!entry) return 0;
    for (; entry->number != -1; entry++)
        if (entry->number == command) return entry->routine;
    return 0;
}

/* [258B:0C15] Command 64h: ask a driver for its description. It also gets
 * the address of timer_get_divisor. */
struct engine_info *audio_engine_info(int16_t handle)
{
    driver_routine routine = audio_engine_lookup(handle, COMMAND_DESCRIBE);
    if (!routine) return 0;
    return ((struct engine_info * (*)(int16_t, uint16_t (*)(void))) routine)(
        handle, timer_get_divisor);
}

/* [258B:0C3B] Take a driver slot for a driver.
 *
 *   returns  the slot, or -1 when none is free or the image is refused
 *
 * DEFECT: a driver that is refused because it is newer than DRIVER_VERSION
 * or gives no description stays in its slot. */
int16_t audio_driver_register(void *image)
{
    const struct driver_image *driver = image;
    struct engine_info *info;
    int16_t slot;

    for (slot = 0; driver_tables[slot];)
        if (++slot == SLOTS) return -1;
    if (memcmp(driver->signature, "Copy", 4) != 0) return -1;
    driver_tables[slot] = driver->commands;
    info = audio_engine_info(slot);
    if (!info || info->version > DRIVER_VERSION) return -1;
    return slot;
}

/* [258B:0D1C] Empty a driver slot. */
void audio_driver_unregister(int16_t handle)
{
    if (handle >= 0 && handle < SLOTS) driver_tables[handle] = 0;
}

/* [258B:0D69] Send command 66h with the same arguments to a driver. When the
 * description gives a service rate and the driver has command 67h, that
 * routine becomes a timer callback, which starts after command 66h.
 *
 * DEFECT: in DOS a null description is read all the same; here it means no
 * service. */
void audio_driver_initialize(int16_t handle, int16_t port, int16_t irq,
                             int16_t dma, int16_t irq_copy)
{
    int16_t timer = NO_TIMER;
    struct engine_info *info;
    driver_routine routine;

    if (handle < 0 || handle >= SLOTS) return;
    info = audio_engine_info(handle);
    if (info && info->rate != NO_SERVICE) {
        routine = audio_engine_lookup(handle, COMMAND_SERVICE);
        if (routine) {
            timer = timer_register((void *)routine);
            driver_timers[handle] = timer;
            timer_set_frequency(timer, (uint16_t)info->rate);
        }
    }
    routine = audio_engine_lookup(handle, COMMAND_OPEN);
    if (routine)
        ((void (*)(int16_t, int16_t, int16_t, int16_t, int16_t))routine)(
            handle, port, irq, dma, irq_copy);
    driver_ready[handle] = 1;
    if (timer != NO_TIMER) timer_start(timer);
}

/* [258B:0959] Release the service timer of an initialized driver and send
 * it command 68h. Nothing happens for a driver that is not initialized. */
void audio_driver_stop(int16_t handle, void *text)
{
    uint16_t ready;
    driver_routine routine;

    if (handle < 0 || handle >= SLOTS) return;
    ready = driver_ready[handle];
    driver_ready[handle] = 0;
    if (!ready) return;
    timer_release(driver_timers[handle]);
    routine = audio_engine_lookup(handle, COMMAND_CLOSE);
    if (routine) ((void (*)(int16_t, void *))routine)(handle, text);
}

/* [258B:09AA] Stop every registered driver and release all timers.
 *
 * ORIGINAL: the service timer of a driver is released here and then again
 * by audio_driver_stop, where the slot is already free. */
void audio_engine_shutdown(void *text)
{
    int16_t slot;

    for (slot = 0; slot < SLOTS; slot++) {
        if (!driver_tables[slot]) continue;
        timer_release(driver_timers[slot]);
        audio_driver_stop(slot, text);
    }
    timer_release_all();
}

/* [258B:0D63, 0E1C..0F36] Routines that send one command to the driver in
 * the slot given as the first argument. They return 0 when the driver does
 * not have it. */
#define SEND(result, number, types, arguments)                              \
    driver_routine routine = audio_engine_lookup(handle, number);           \
    if (routine) return ((result(*) types)routine)arguments
#define H int16_t

int16_t audio_driver_detect(int16_t handle, int16_t port, int16_t irq,
                            int16_t dma, int16_t irq_copy)
{
    SEND(H, COMMAND_DETECT, (H, H, H, H, H), (handle, port, irq, dma, irq_copy));
    return 0;
}

void audio_voc_select(int16_t handle, void *sample, int16_t marker)
{
    SEND(void, COMMAND_VOC_SELECT, (H, void *, H), (handle, sample, marker));
}

void audio_voc_convert(int16_t handle, void *sample, int16_t marker)
{
    SEND(void, COMMAND_VOC_CONVERT, (H, void *, H), (handle, sample, marker));
}

int16_t audio_play_get_state(int16_t handle)
{
    SEND(H, COMMAND_PLAY_STATE, (H), (handle));
    return 0;
}

void audio_play_start(int16_t handle)
{
    SEND(void, COMMAND_PLAY_START, (H), (handle));
}

void audio_play_stop(int16_t handle)
{
    SEND(void, COMMAND_PLAY_STOP, (H), (handle));
}

void audio_play_set_volume(int16_t handle, int16_t volume)
{
    SEND(void, COMMAND_SET_VOLUME, (H, H), (handle, volume));
}

int16_t audio_sequence_state_size(int16_t handle)
{
    SEND(H, COMMAND_STATE_SIZE, (H), (handle));
    return 0;
}

int16_t audio_sequence_register(int16_t handle, void *bank, int16_t sequence,
                                void *buffer, void *controls)
{
    SEND(H, COMMAND_SEQUENCE_REGISTER, (H, void *, H, void *, void *),
         (handle, bank, sequence, buffer, controls));
    return 0;
}

void audio_sequence_release(int16_t handle, int16_t sequence)
{
    SEND(void, COMMAND_SEQUENCE_RELEASE, (H, H), (handle, sequence));
}

int16_t audio_auxiliary_size(int16_t handle)
{
    SEND(H, COMMAND_AUXILIARY_SIZE, (H), (handle));
    return 0;
}

void audio_auxiliary_set(int16_t handle, void *cache, int16_t size)
{
    SEND(void, COMMAND_AUXILIARY_SET, (H, void *, H), (handle, cache, size));
}

uint16_t audio_timbre_request(int16_t handle, int16_t sequence)
{
    SEND(uint16_t, COMMAND_TIMBRE_REQUEST, (H, H), (handle, sequence));
    return 0;
}

void audio_timbre_install(int16_t handle, int16_t high, int16_t low,
                          void *record)
{
    SEND(void, COMMAND_TIMBRE_INSTALL, (H, H, H, void *),
         (handle, high, low, record));
}

void audio_sequence_start(int16_t handle, int16_t sequence)
{
    SEND(void, COMMAND_SEQUENCE_START, (H, H), (handle, sequence));
}

void audio_sequence_stop(int16_t handle, int16_t sequence)
{
    SEND(void, COMMAND_SEQUENCE_STOP, (H, H), (handle, sequence));
}

int16_t audio_sequence_get_state(int16_t handle, int16_t sequence)
{
    SEND(H, COMMAND_SEQUENCE_STATE, (H, H), (handle, sequence));
    return 0;
}

void audio_sequence_set_volume(int16_t handle, int16_t sequence,
                               int16_t percent, int16_t milliseconds)
{
    SEND(void, COMMAND_SEQUENCE_VOLUME, (H, H, H, H),
         (handle, sequence, percent, milliseconds));
}

void audio_channel_unlock(int16_t handle, int16_t channel)
{
    SEND(void, COMMAND_CHANNEL_UNLOCK, (H, H), (handle, channel));
}
