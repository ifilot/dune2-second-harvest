/* The sound drivers: loading and removing them, and the services that the
 * rest of the program uses to play samples, sound effects and music.
 *
 * Resident segment 1B3C (directory row 36), 0008..1DDF. One original
 * source file; the names are assigned, not historical. The eight bytes
 * in front of 0008 are the end of row 35.
 *
 * Main data
 *   driver_state_a       the driver of the effects ("a")
 *   driver_state_b       the driver of the music ("b")
 *   driver_state_sample  the driver of the digitized samples
 *   driver_slots         up to four effects playing at a time
 *   driver_choices_a, _b, driver_sample_names
 *                        the driver files by the numbers that the
 *                        configuration file DUNE.CFG gives
 *
 * Two kinds of driver file
 *   An engine driver (.ADV, .COM) is registered with the sound driver
 *   host (audiodrv.asm) and used through its audio_ routines. Its handle
 *   is not -1.
 *   A callable driver (.DRV) is entered directly: the flags are pushed
 *   and its first byte is called, so that it can return with IRET. Its
 *   handle is -1 and its entry is not null. BX is the command, and the
 *   other registers are the operands. The commands sent here:
 *     02h  after loading
 *     03h  before the driver is released
 *     04h  DX:AX = the sequence data of a bank
 *     06h  start sequence AX
 *     07h  AX = a channel, always 0 here, the first; AX comes back
 *          nonzero while it plays
 *     09h  AX = byte DX of the data of sequence AX
 *     0Ah  byte DX of the data of sequence AX = CX
 *     0Bh  ALFX: AL = the last mark that the music has set (command
 *          C7h of a sequence). PCSOUND: as 07h
 *     10h, 11h  AX = 1 effects, 2 music, 4 way of playing: 10h to switch
 *          off, 11h to switch on. 10h sets and 11h clears these bits in
 *          the word of flags of the driver; both return the word as it
 *          was, so 10h with AX = 0 only reads it.
 *   This was read in the code of ALFX.DRV and PCSOUND.DRV (SOUND.PAK).
 *
 * How the routines relate
 *   install    driver_initialize takes the three choices of the
 *              configuration and calls driver_install_b, _a and _sample,
 *              which share driver_install; driver_shutdown undoes it all.
 *              Effects and music that name the same file share one driver.
 *   banks      driver_bank_load_a and _b load a file of sequences through
 *              driver_bank_load, or share the bank of the other side.
 *              Engine drivers also need timbres: driver_records_load
 *              installs all those of a file, driver_records_supply the
 *              missing ones of one sequence.
 *   playing    driver_sample_priority, driver_sequence_volume (effects)
 *              and driver_sequence_b_volume (music); the callable drivers
 *              get their sequences from driver_callable_play.
 *
 * Build: bcc -ml -y -d -B.
 * EXACT: the statements of assembly make the compiler hand its output to
 * the assembler (-B), which leaves an unused NOP behind some short
 * jumps, and -d joins equal string literals. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <dir.h>
#include "dune2.h"
#include "g_sounds.h"
#include "e_data.h"
#include "e_text.h"
#include "e_files.h"
#include "e_memory.h"
#include "e_input.h"
#include "e_time.h"

/* Sequences of a bank: the size of the index in front of the data of a
 * callable driver. */
#define BANK_SEQUENCES 120

/* Effects that can play at a time on an engine driver. */
#define EFFECT_SLOTS 4

/* The rows of driver_choices_a and _b, and of driver_sample_names. */
#define DRIVER_CHOICES 14
#define SAMPLE_CHOICES 7

#define PRIORITY_FULL 255 /* the highest priority a sample can have */
#define FADE_TIME 2000    /* milliseconds */

/* Results of audio_play_get_state and audio_sequence_get_state. */
#define SAMPLE_PLAYING 2
#define SEQUENCE_PLAYING 1

/* The last argument of audio_voc_select and audio_voc_convert that asks
 * for the whole file, not for the part behind a marker. */
#define VOC_FROM_START (-1)

/* What audio_timbre_request returns when no timbre is missing. */
#define TIMBRE_NONE 0xffff

typedef void (*driver_entry)(void);

/* One of the three drivers, 38 bytes. */
struct driver_state {
    int handle;         /* of an engine driver, or -1 */
    const char *name;   /* +02 the driver file */
    char tag[4];        /* +06 suffix of its sequence files */
    char identifier[4]; /* +0A suffix of its timbre files */
    driver_entry entry; /* +0E the loaded driver image */
    void *auxiliary;    /* +12 timbre cache of an engine driver */
    void *bank;         /* +16 sequence data; for the sample driver its
                         * own copy of the sample */
    char *bank_name;    /* +1A file name of the bank */
    void *bank_index;   /* +1E callable driver: the driver's number for
                         * each of the BANK_SEQUENCES, one signed byte */
    int bank_owned;     /* +22 the bank was allocated here */
    int timer;          /* +24 timer of a callable driver, or -1 */
};

/* A driver that the configuration can choose, 12 bytes. */
struct driver_choice {
    const char *name;
    const char *tag; /* +04 suffix of its sequence files */
    int rate;        /* +08 calls of its timer routine in a second;
                      * 0 for an engine driver */
    int flags;       /* +0A 1: see driver_choice_flags_a */
};

/* An effect that an engine driver plays, 6 bytes. */
struct sequence_slot {
    int handle;   /* of the sequence, or -1 */
    void *buffer; /* +02 working memory for the engine */
};

/* A row of the directory of a timbre file, 6 bytes. The timbre at the
 * offset begins with its own length in a word. */
struct timbre_record {
    signed char low;  /* the two bytes of a timbre request; */
    signed char high; /* -1 here ends the directory */
    long offset;
};

/* The description that an engine driver gives of itself. */
struct engine_info {
    int version;
    int kind;           /* +02 2 for samples, 3 for music; no reader */
    char identifier[4]; /* +04 suffix of its timbre files */
    char *device_names; /* +08 */
    int port; /* +0C the default settings of the device */
    int irq;
    int dma;
    int irq_copy; /* +12 */
};

/* A service of the sound driver host (audiodrv.asm). */
struct engine_info *audio_engine_info(int handle);

/* Routines of this file, in address order. */
void driver_records_supply(struct driver_state *state, int sequence);
int driver_records_load(const char *filename, struct driver_state *state);
int driver_install(const char *name, struct driver_state *state,
                   const char *tag, int rate);
void driver_remove(struct driver_state *state);
const char *driver_bank_file_name(const char *name,
                                  struct driver_state *state);
char *driver_records_file_name(const char *name, struct driver_state *state);
long driver_bank_load(const char *name, struct driver_state *state,
                      void *buffer, long capacity);
void driver_bank_release(struct driver_state *state);
void driver_callable_play(struct driver_state *state, int sequence,
                          int volume);

/* The first part of the initialized data of this file, DS:59EC..5A87. */
/* clang-format off */
#define EMPTY_STATE {-1, 0, {0, 0, 0, 0}, {0, 0, 0, 0}, 0, 0, 0, 0, 0, 0, -1}

/* [DS:59EC] The driver of the effects. */
struct driver_state driver_state_a = EMPTY_STATE;

/* [DS:5A12] 1 when the effects driver was chosen by a row with flags:
 * driver_callable_play then sends the way of playing first. */
int driver_choice_flags_a = 0;

/* [DS:5A14] The slot the next effect takes. */
int driver_slot_index = 0;

/* [DS:5A16] The effects that an engine driver plays, taken in turn. */
struct sequence_slot driver_slots[EFFECT_SLOTS] = {
    {-1, 0}, {-1, 0}, {-1, 0}, {-1, 0}
};

/* [DS:5A2E] The driver of the music. */
struct driver_state driver_state_b = EMPTY_STATE;

/* [DS:5A54] The flags of the chosen music row. Nothing reads them. */
int driver_choice_flags_b = 0;

/* [DS:5A56] The music that an engine driver has in work, or -1. */
int driver_sequence_b = -1;

/* [DS:5A58] The working memory of the engine for it. */
void *driver_sequence_buffer_b = 0;

/* [DS:5A5C] A channel of the music driver that driver_stop_a and
 * driver_fade_a unlock when the effects have a callable driver, or -1. It
 * is a channel, not a sequence as the name says.
 * ORIGINAL: nothing ever sets it to anything but -1. */
int driver_locked_channel = -1;

/* [DS:5A5E] The driver of the digitized samples. */
struct driver_state driver_state_sample = EMPTY_STATE;

/* [DS:5A84] The priority of the sample that plays, or -1. */
int driver_priority = -1;

/* [DS:5A86] The timer that runs the clock of the program. */
int driver_timer = -1;
/* clang-format on */

/* [1B3C:0008] Turn the effects on or off. Turning them off stops those
 * that play. A callable driver is told as well.
 *
 *   returns  the previous setting */
int driver_enable_a(int enabled)
{
    int previous = effects_enabled;
    driver_entry entry;

    effects_enabled = enabled;
    if (!enabled) driver_stop_a();
    if (driver_state_a.handle == -1 && driver_state_a.entry != 0) {
        entry = driver_state_a.entry;
        /* clang-format off */
        if (effects_enabled == 0) {
            asm { mov ax,1; mov bx,10h; pushf; call dword ptr entry }
        } else {
            asm { mov ax,1; mov bx,11h; pushf; call dword ptr entry }
        }
        /* clang-format on */
    }
    return previous;
}

/* [1B3C:0069] Turn the music on or off, as driver_enable_a does for the
 * effects.
 *
 * DEFECT: returns the previous setting of the effects, not of the music.
 * original-defects-notes.txt. */
int driver_enable_b(int enabled)
{
    int previous = effects_enabled;
    driver_entry entry;

    music_enabled = enabled;
    if (!enabled) driver_stop_b();
    if (driver_state_b.handle == -1 && driver_state_b.entry != 0) {
        entry = driver_state_b.entry;
        /* clang-format off */
        if (music_enabled == 0) {
            asm { mov ax,2; mov bx,10h; pushf; call dword ptr entry }
        } else {
            asm { mov ax,2; mov bx,11h; pushf; call dword ptr entry }
        }
        /* clang-format on */
    }
    return previous;
}

/* [1B3C:00CA] Return the answer of a callable music driver to command
 * 0Bh, or 0: the last mark that the music has set. Nothing in the program
 * calls it. */
int driver_query_b(void)
{
    int result = 0;
    driver_entry entry;

    if (driver_state_b.handle == -1 && driver_state_b.entry != 0) {
        entry = driver_state_b.entry;
        /* clang-format off */
        asm { mov bx,0bh; pushf; call dword ptr entry; mov result,ax }
        /* clang-format on */
    }
    return result;
}

/* [1B3C:0105] Read a sample file and prepare it for the device.
 *
 *   buffer   where to put it, or null for a new block in extended memory
 *   size     the most bytes to read into the buffer
 *   returns  the buffer, or null without a sample driver or the file */
void *driver_sample_load(const char *name, void *buffer, unsigned long size)
{
    if (name != 0 && driver_state_sample.handle != -1 && file_find(name)) {
        if (buffer == 0) {
            buffer = resource_load(name, MEMORY_EXTENDED);
            size = pool_block_size(buffer);
        } else
            size = resource_read_file(name, buffer, size);
        audio_voc_convert(driver_state_sample.handle, buffer, VOC_FROM_START);
        return buffer;
    } else { /* EXACT: the empty branch leaves a jump at 019B */
    }
    return 0;
}

/* [1B3C:01A5] Stop the sample and release the driver's copy of it. */
void driver_sample_stop(void)
{
    if (driver_sample_active()) audio_play_stop(driver_state_sample.handle);
    if (driver_state_sample.bank_owned) {
        memory_release(driver_state_sample.bank);
        driver_state_sample.bank_owned = 0;
    }
    driver_state_sample.bank = 0;
}

/* [1B3C:01E5] Is a sample playing? */
int driver_sample_active(void)
{
    if (driver_state_sample.handle != -1)
        return audio_play_get_state(driver_state_sample.handle) ==
               SAMPLE_PLAYING;
    return 0;
}

/* [1B3C:020D] Release a block of memory; null is ignored. */
void driver_release(void *buffer)
{
    if (buffer != 0) memory_release(buffer);
}

/* [1B3C:0227] Play a sample with full priority and volume. A null buffer
 * stops the sample that plays. */
void driver_sample_play(void *buffer)
{
    driver_sample_priority(buffer, PRIORITY_FULL, VOLUME_FULL);
}

/* [1B3C:0242] Play a sample, unless one of a higher priority is playing.
 *
 *   buffer    the sample; null only stops the one that plays
 *   priority  values above PRIORITY_FULL count as PRIORITY_FULL
 *   volume    0..VOLUME_FULL; the engine gets half of it
 *
 * A sample in the extended memory pool is copied to ordinary memory
 * first, and nothing is played when there is no room for it.
 *
 * ORIGINAL: this copy is reported with a line of text on the monochrome
 * display (monotext.asm). */
void driver_sample_priority(void *buffer, int priority, int volume)
{
    long size;

    if (!effects_enabled) return;
    if (driver_state_sample.handle == -1) return;
    /* May it take the place of the sample that plays? */
    if (buffer == 0)
        priority = PRIORITY_FULL + 1;
    else
        priority = priority < PRIORITY_FULL ? priority : PRIORITY_FULL;
    if (!driver_sample_active()) driver_priority = -1;
    if (priority < driver_priority) return;
    driver_sample_stop();
    if (buffer == 0) return;
    driver_priority = priority;
    audio_play_set_volume(driver_state_sample.handle, volume >> 1);
    /* The driver cannot reach extended memory. */
    if (pool_contains(buffer)) {
        sprintf(text_buffer, "Sound1 for %08lx", buffer);
        console_print_at(text_buffer, 0, 1, 2);
        size = pool_block_size(buffer);
        if (memory_largest_free() < size) return;
        driver_state_sample.bank = memory_allocate(size, 0);
        driver_state_sample.bank_owned = 1;
        memory_copy(buffer, driver_state_sample.bank, size);
        buffer = driver_state_sample.bank;
    }
    if (buffer != 0) {
        audio_voc_select(driver_state_sample.handle, buffer, VOC_FROM_START);
        audio_play_start(driver_state_sample.handle);
    }
}

/* [1B3C:0395] Start the timers and the clock of the program, which runs
 * 60 times a second, and install the three chosen drivers.
 *
 *   effects, music, sample  rows of driver_choices_a, driver_choices_b
 *                           and driver_sample_names; 0 is none
 *   returns                 always 1
 *
 * driver_selected_music, _effects and _sample get the choices, or 0 for a
 * driver that could not be installed. */
int driver_initialize(int effects, int music, int sample)
{
    timer_initialize();
    driver_timer = timer_register((void *)clock_advance);
    timer_set_frequency(driver_timer, 60);
    timer_start(driver_timer);
    driver_selected_music = driver_install_b(music);
    driver_selected_effects = driver_install_a(effects);
    driver_selected_sample = driver_install_sample(sample);
    return 1;
}

/* [1B3C:03F7] Stop the clock and remove the three drivers. */
void driver_shutdown(void)
{
    timer_release(driver_timer);
    driver_timer = -1;
    driver_remove_b();
    driver_remove_a();
    driver_remove_sample();
}

/* [1B3C:041B] Load a driver file at offset 0 of a segment and return its
 * address, or null when there is no such file. A .COM file is read by the
 * loader of utility.c, any other as a resource.
 *
 * DEFECT: the block of a .COM file comes from farmalloc and has no flags
 * byte in front of it, but driver_install and driver_remove hand it to
 * memory_release, which reads that byte to find the address to free. */
void *driver_file_load(const char *name)
{
    if (!file_find(name)) return 0;
    if (strstr(name, ".COM") != 0) return whole_file_load_aligned(name);
    return resource_load(name, MEMORY_ALIGNED);
}

/* [1B3C:0471] Play an effect at full volume. */
void driver_sequence_play(int sequence)
{
    driver_sequence_volume(sequence, VOLUME_FULL);
}

/* [1B3C:0484] Play an effect.
 *
 *   sequence  its number in the bank; others than 0..119 are ignored
 *   volume    0..VOLUME_FULL, which is 89 percent for the engine
 *
 * On an engine driver the effect takes the next of the four slots and
 * ends the effect that was there. With the effects turned off only
 * SEQUENCE_STOP and SEQUENCE_FADE pass. */
void driver_sequence_volume(int sequence, int volume)
{
    if (sequence < 0 || sequence >= BANK_SEQUENCES) return;
    if (!effects_enabled && sequence > SEQUENCE_FADE) return;
    if (driver_state_a.handle != -1) {
        if (driver_slots[driver_slot_index].handle != -1) {
            audio_sequence_stop(driver_state_a.handle,
                                driver_slots[driver_slot_index].handle);
            audio_sequence_release(driver_state_a.handle,
                                   driver_slots[driver_slot_index].handle);
            driver_slots[driver_slot_index].handle = -1;
        }
        driver_slots[driver_slot_index].handle = audio_sequence_register(
            driver_state_a.handle, driver_state_a.bank, sequence,
            driver_slots[driver_slot_index].buffer, 0);
        driver_records_supply(&driver_state_a,
                              driver_slots[driver_slot_index].handle);
        audio_sequence_start(driver_state_a.handle,
                             driver_slots[driver_slot_index].handle);
        audio_sequence_set_volume(driver_state_a.handle,
                                  driver_slots[driver_slot_index].handle,
                                  ((volume & 255) * 90) >> 8, 0);
        driver_slot_index++;
        if (driver_slot_index >= EFFECT_SLOTS) driver_slot_index = 0;
    } else
        driver_callable_play(&driver_state_a, sequence, volume);
}

/* [1B3C:05CA] Load the bank of the effects. When the music has the same
 * file loaded, its bank is shared.
 *
 *   name     base name of the file; null only releases the old bank
 *   buffer   where to put the bank, or null to allocate the memory (every
 *            caller passes null)
 *   size     the size of the buffer
 *   returns  the bytes loaded, 0 for a shared bank or a failure
 *
 * DEFECT: for a null name or a missing file the comparison with the
 * name of the music bank gets a null pointer. */
long driver_bank_load_a(const char *name, void *buffer, long size)
{
    long loaded;
    long total = 0;
    driver_entry entry;
    void *bank;

    driver_stop_a();
    if (driver_state_a.handle != -1 || driver_state_a.entry != 0) {
        if (driver_state_a.bank == driver_state_b.bank) {
            driver_state_a.bank = 0;
            driver_state_a.bank_index = 0;
            driver_state_a.bank_name = 0;
            driver_state_a.bank_owned = 0;
        } else
            driver_bank_release(&driver_state_a);
        if (driver_state_b.bank_name != 0) {
            if (stricmp(driver_bank_file_name(name, &driver_state_a),
                        driver_state_b.bank_name) == 0) {
                driver_state_a.bank = driver_state_b.bank;
                driver_state_a.bank_index = driver_state_b.bank_index;
                driver_state_a.bank_name = driver_state_b.bank_name;
                driver_state_a.bank_owned = driver_state_b.bank_owned;
                if (driver_state_a.handle == -1) {
                    entry = driver_state_a.entry;
                    bank = driver_state_a.bank;
                    /* clang-format off */
                    asm { push es; les ax,bank; mov dx,es; pop es }
                    asm { mov bx,4; pushf; call dword ptr entry }
                    /* clang-format on */
                }
                return total;
            }
        }
        /* EXACT: the size goes through a local. */
        loaded = driver_bank_load(name, &driver_state_a, buffer, size);
        total += loaded;
    }
    return total;
}

/* [1B3C:0713] The same as driver_bank_load_a for the music. */
long driver_bank_load_b(const char *name, void *buffer, long size)
{
    long loaded;
    long total = 0;
    driver_entry entry;
    void *bank;

    driver_stop_b();
    if (driver_state_b.handle != -1 || driver_state_b.entry != 0) {
        if (driver_state_b.bank == driver_state_a.bank) {
            driver_state_b.bank = 0;
            driver_state_b.bank_index = 0;
            driver_state_b.bank_name = 0;
            driver_state_b.bank_owned = 0;
        } else
            driver_bank_release(&driver_state_b);
        if (driver_state_a.bank_name != 0) {
            if (stricmp(driver_bank_file_name(name, &driver_state_b),
                        driver_state_a.bank_name) == 0) {
                driver_state_b.bank = driver_state_a.bank;
                driver_state_b.bank_index = driver_state_a.bank_index;
                driver_state_b.bank_name = driver_state_a.bank_name;
                driver_state_b.bank_owned = driver_state_a.bank_owned;
                if (driver_state_b.handle == -1) {
                    entry = driver_state_b.entry;
                    bank = driver_state_b.bank;
                    /* clang-format off */
                    asm { push es; les ax,bank; mov dx,es; pop es }
                    asm { mov bx,4; pushf; call dword ptr entry }
                    /* clang-format on */
                }
                return total;
            }
        }
        /* EXACT: the size goes through a local. */
        loaded = driver_bank_load(name, &driver_state_b, buffer, size);
        total += loaded;
        /* ORIGINAL: this changes the parameters only, to no effect. */
        if (buffer != 0) {
            buffer = (void *)((long)buffer + (int)loaded); /* EXACT */
            size -= loaded;
        }
    }
    return total;
}

/* [1B3C:0884] Is music playing? */
int driver_sequence_active_b(void)
{
    int result = 0;
    driver_entry entry;

    if (driver_state_b.handle != -1) {
        if (driver_sequence_b != -1)
            return audio_sequence_get_state(driver_state_b.handle,
                                            driver_sequence_b) ==
                   SEQUENCE_PLAYING;
    } else if (driver_state_b.entry != 0) {
        entry = driver_state_b.entry;
        /* clang-format off */
        asm { mov ax,0; mov bx,7; pushf; call dword ptr entry; mov result,ax }
        /* clang-format on */
    }
    return result;
}

/* [1B3C:08E8] Play a piece of music at full volume. */
void driver_sequence_b_play(int sequence)
{
    driver_sequence_b_volume(sequence, VOLUME_FULL);
}

/* [1B3C:08FB] Play a piece of music in place of the one that plays.
 *
 *   sequence  its number in the bank
 *   volume    0..VOLUME_FULL, which is 89 percent for the engine
 *
 * DEFECT: number 120 passes, but the index of a bank has the numbers
 * 0..119. original-defects-notes.txt. */
void driver_sequence_b_volume(int sequence, int volume)
{
    if (sequence < 0 || sequence > BANK_SEQUENCES || !music_enabled) return;
    if (driver_state_b.handle != -1) {
        if (driver_sequence_b != -1) {
            audio_sequence_stop(driver_state_b.handle, driver_sequence_b);
            audio_sequence_release(driver_state_b.handle, driver_sequence_b);
            driver_sequence_b = -1;
        }
        driver_sequence_b =
            audio_sequence_register(driver_state_b.handle, driver_state_b.bank,
                                    sequence, driver_sequence_buffer_b, 0);
        driver_records_supply(&driver_state_b, driver_sequence_b);
        audio_sequence_start(driver_state_b.handle, driver_sequence_b);
        audio_sequence_set_volume(driver_state_b.handle, driver_sequence_b,
                                  ((volume & 255) * 90) >> 8, 0);
    } else if (driver_state_b.entry != 0)
        driver_callable_play(&driver_state_b, sequence, volume);
}

/* [1B3C:09D4] Stop all effects. */
void driver_stop_a(void)
{
    int i;

    if (driver_state_a.handle != -1) {
        for (i = 0; i < EFFECT_SLOTS; i++)
            if (driver_slots[i].handle != -1) {
                audio_sequence_stop(driver_state_a.handle,
                                    driver_slots[i].handle);
                audio_sequence_release(driver_state_a.handle,
                                       driver_slots[i].handle);
                driver_slots[i].handle = -1;
            }
    } else if (driver_state_a.entry != 0) {
        if (driver_locked_channel != -1) {
            audio_channel_unlock(driver_state_b.handle,
                                 driver_locked_channel);
            driver_locked_channel = -1;
        }
        driver_callable_play(&driver_state_a, SEQUENCE_STOP, 0);
    }
}

/* [1B3C:0A75] Stop the music. */
void driver_stop_b(void)
{
    if (driver_state_b.handle != -1) {
        if (driver_sequence_b != -1) {
            audio_sequence_stop(driver_state_b.handle, driver_sequence_b);
            audio_sequence_release(driver_state_b.handle, driver_sequence_b);
            driver_sequence_b = -1;
        }
    } else if (driver_state_b.entry != 0)
        driver_callable_play(&driver_state_b, SEQUENCE_STOP, 0);
}

/* [1B3C:0ACA] Fade all effects out: in two seconds on an engine driver,
 * through SEQUENCE_FADE on a callable one. Nothing in the program calls
 * it. */
void driver_fade_a(void)
{
    int i;

    if (driver_state_a.handle != -1) {
        for (i = 0; i < EFFECT_SLOTS; i++)
            if (driver_slots[i].handle != -1)
                audio_sequence_set_volume(driver_state_a.handle,
                                          driver_slots[i].handle, 0,
                                          FADE_TIME);
    } else if (driver_state_a.entry != 0) {
        if (driver_locked_channel != -1) {
            audio_channel_unlock(driver_state_b.handle,
                                 driver_locked_channel);
            driver_locked_channel = -1;
        }
        driver_callable_play(&driver_state_a, SEQUENCE_FADE, 0);
    }
}

/* [1B3C:0B4D] Fade the music out, as driver_fade_a does. */
void driver_fade_b(void)
{
    if (driver_state_b.handle != -1) {
        if (driver_sequence_b != -1)
            audio_sequence_set_volume(driver_state_b.handle, driver_sequence_b,
                                      0, FADE_TIME);
    } else if (driver_state_b.entry != 0)
        driver_callable_play(&driver_state_b, SEQUENCE_FADE, 0);
}

/* [1B3C:0B96] Install the timbres that a registered sequence still needs
 * from the timbre file of the bank.
 *
 *   sequence  the handle of the sequence, or -1
 *
 * The engine asks for one timbre after the other, by a word that names
 * it, until it returns TIMBRE_NONE.
 *
 * No timbre file is among the files of v1.0, so file_find ends the
 * routine there, and the two faults below do not show.
 *
 * DEFECT: a timbre that is not in the file ends the routine; the
 * others that the sequence needs are not looked for.
 * DEFECT: the bytes of the file are compared with their sign extended,
 * so values above 7Fh never match. */
void driver_records_supply(struct driver_state *state, int sequence)
{
    register int file = -1;
    char *name;
    long position;
    int length;
    struct timbre_record record = {0, 0, 0};
    char *payload;
    unsigned int request;

    if (state == 0 || state->handle == -1 || sequence == -1) return;
    goto next; /* EXACT: not a while loop */
    do {
        if (file == -1) {
            name = driver_records_file_name(state->bank_name, state);
            if (name == 0) return;
            if (!file_find(name)) return;
            file = file_open(name, FILE_READ);
        }
        /* Look for the timbre in the directory and install it. */
        position = 0;
        while (record.high != -1) {
            file_seek(file, position, FILE_SEEK_START);
            file_read(file, &record, sizeof(record));
            position += sizeof(record);
            if (record.high == -1) continue;
            if (record.high != (request >> 8)) continue;
            if (record.low != (request & 255)) continue;
            file_seek(file, record.offset, FILE_SEEK_START);
            file_read(file, &length, sizeof(length));
            payload = memory_allocate(length, 0);
            *(int *)payload = length;
            length = length - 2U; /* EXACT */
            if (file_read(file, payload + 2, length) == length)
                audio_timbre_install(state->handle, record.high, record.low,
                                     payload);
            memory_release(payload);
            break;
        }
        if (record.high == -1) break;
    next:
        request = audio_timbre_request(state->handle, sequence);
    } while (request != TIMBRE_NONE);
    if (file != -1) file_close(file);
}

/* [1B3C:0D71] Install all timbres of a timbre file.
 *
 *   returns  1, or 0 when there is no engine driver, no such file or a
 *            timbre could not be read in full; that ends the reading */
int driver_records_load(const char *filename, struct driver_state *state)
{
    char *payload;
    unsigned int length;
    long position = 0;
    char *name;
    int result = 1;
    struct timbre_record record = {0, 0, 0};
    int file;

    if (filename == 0 || state->handle == -1) return 0;
    name = driver_records_file_name(filename, state);
    if (name == 0) return 0;
    file = file_open(name, FILE_READ);
    while (record.high != -1) {
        file_seek(file, position, FILE_SEEK_START);
        file_read(file, &record, sizeof(record));
        position += sizeof(record);
        if (record.high == -1) continue;
        file_seek(file, record.offset, FILE_SEEK_START);
        file_read(file, &length, sizeof(length));
        payload = memory_allocate(length, 0);
        *(unsigned int *)payload = length;
        length -= 2;
        if (file_read(file, payload + 2, length) == length)
            audio_timbre_install(state->handle, record.high, record.low,
                                 payload);
        else {
            result = 0;
            record.high = -1;
        }
        memory_release(payload);
    }
    file_close(file);
    return result;
}

/* [DS:5A94] The sample drivers by choice; 0 is none. */
/* clang-format off */
const char *driver_sample_names[SAMPLE_CHOICES] = {
    0,
    "SBDIG.ADV",
    "SBPDIG.ADV",
    "PASDIG.ADV",
    "ALGDIG.ADV",
    "IBMBAK.COM",
    "ADLIB.COM"
};
/* clang-format on */

/* [1B3C:0EDC] Install a sample driver.
 *
 *   index    a row of driver_sample_names
 *   returns  the row, or 0 when the driver could not be installed */
int driver_install_sample(int index)
{
    const char *name = driver_sample_names[index];

    if (name != 0 && !driver_install(name, &driver_state_sample, "VOC", 0))
        index = 0;
    return index;
}

/* [1B3C:0F2C] Remove the sample driver. */
void driver_remove_sample(void)
{
    driver_remove(&driver_state_sample);
}

/* [DS:5AB0] The music drivers by choice: file, suffix of the sequence files,
 * timer rate, flags. */
/* clang-format off */
struct driver_choice driver_choices_b[DRIVER_CHOICES] = {
    {0, 0, 0, 0},                      /*  0 */
    {"ALFX.DRV", "ADL", 72, 0},        /*  1 */
    {"PCSOUND.DRV", "PCS", 292, 0},    /*  2 */
    {"PCSOUND.DRV", "PCS", 292, 1},    /*  3 */
    {"PCSPKR.ADV", "PCS", 0, 0},       /*  4 */
    {"TANDY.ADV", "TAN", 0, 0},        /*  5 */
    {"MT32MPU.ADV", "XMI", 0, 0},      /*  6 */
    {"MT32MPU.ADV", "C55", 0, 0},      /*  7 */
    {"ADLIB.ADV", "ADL", 0, 0},        /*  8 */
    {"ADLIBG.ADV", "ADL", 0, 0},       /*  9 */
    {"PASFM.ADV", "ADL", 0, 0},        /* 10 */
    {"SBFM.ADV", "ADL", 0, 0},         /* 11 */
    {"SBP1FM.ADV", "ADL", 0, 0},       /* 12 */
    {"SBP2FM.ADV", "ADL", 0, 0}        /* 13 */
};
/* clang-format on */

/* [1B3C:0F3D] Install a music driver, or share that of the effects when
 * it is the same file.
 *
 *   index    a row of driver_choices_b
 *   returns  the row, or 0 when the driver could not be installed
 *
 * DEFECT: without an effects driver the comparison gets a null pointer.
 * driver_initialize installs the music first, so that is so at every
 * start with music. */
int driver_install_b(int index)
{
    const char *name;
    int flags = driver_choices_b[index].flags;
    int rate = driver_choices_b[index].rate;
    int size;

    name = driver_choices_b[index].name;
    if (name != 0) {
        if (stricmp(name, driver_state_a.name) == 0)
            memcpy(&driver_state_b, &driver_state_a,
                   sizeof(struct driver_state));
        else if (!driver_install(name, &driver_state_b,
                                 driver_choices_b[index].tag, rate)) {
            index = 0; /* EXACT: not "return 0" */
            return index;
        }
        driver_choice_flags_b = flags;
        if (rate == 0) {
            size = audio_sequence_state_size(driver_state_b.handle);
            driver_sequence_buffer_b = memory_allocate(size, MEMORY_CLEAR);
            driver_sequence_b = -1;
        }
    }
    return index;
}

/* [1B3C:1026] Remove the music driver. One that the effects share is only
 * forgotten here; driver_remove_a removes it. */
void driver_remove_b(void)
{
    if (driver_state_b.handle != -1) {
        if (driver_sequence_b != -1) {
            audio_sequence_stop(driver_state_b.handle, driver_sequence_b);
            audio_sequence_release(driver_state_b.handle, driver_sequence_b);
            driver_sequence_b = -1;
        }
        memory_release(driver_sequence_buffer_b);
        driver_sequence_buffer_b = 0;
    }
    if (driver_state_b.entry == driver_state_a.entry) {
        driver_state_b.entry = 0;
        driver_state_b.auxiliary = 0;
        driver_state_b.name = 0;
        driver_state_b.timer = -1;
    } else
        driver_remove(&driver_state_b);
}

/* [DS:5B58] The effects drivers by choice, the same as for the music. */
/* clang-format off */
struct driver_choice driver_choices_a[DRIVER_CHOICES] = {
    {0, 0, 0, 0},                      /*  0 */
    {"ALFX.DRV", "ADL", 72, 0},        /*  1 */
    {"PCSOUND.DRV", "PCS", 292, 0},    /*  2 */
    {"PCSOUND.DRV", "PCS", 292, 1},    /*  3 */
    {"PCSPKR.ADV", "PCS", 0, 0},       /*  4 */
    {"TANDY.ADV", "TAN", 0, 0},        /*  5 */
    {"MT32MPU.ADV", "XMI", 0, 0},      /*  6 */
    {"MT32MPU.ADV", "C55", 0, 0},      /*  7 */
    {"ADLIB.ADV", "ADL", 0, 0},        /*  8 */
    {"ADLIBG.ADV", "ADL", 0, 0},       /*  9 */
    {"PASFM.ADV", "ADL", 0, 0},        /* 10 */
    {"SBFM.ADV", "ADL", 0, 0},         /* 11 */
    {"SBP1FM.ADV", "ADL", 0, 0},       /* 12 */
    {"SBP2FM.ADV", "ADL", 0, 0}        /* 13 */
};
/* clang-format on */

/* [1B3C:10C3] Install an effects driver, or share that of the music when
 * it is the same file, and make the four slots of an engine driver.
 *
 *   index    a row of driver_choices_a
 *   returns  the row, or 0 when the driver could not be installed
 *
 * DEFECT: without a music driver the comparison gets a null pointer. */
int driver_install_a(int index)
{
    const char *name;
    int rate;
    int i;
    int size;
    int flags;

    flags = driver_choices_a[index].flags;
    rate = driver_choices_a[index].rate;
    name = driver_choices_a[index].name;
    if (name != 0) {
        if (stricmp(name, driver_state_b.name) == 0)
            memcpy(&driver_state_a, &driver_state_b,
                   sizeof(struct driver_state));
        else if (!driver_install(name, &driver_state_a,
                                 driver_choices_a[index].tag, rate)) {
            index = 0; /* EXACT: not "return 0" */
            return index;
        }
        /* An engine driver plays each effect in memory of its own. */
        if (rate == 0) {
            size = audio_sequence_state_size(driver_state_a.handle);
            for (i = 0; i < EFFECT_SLOTS; i++) {
                driver_slots[i].buffer = memory_allocate(size, MEMORY_CLEAR);
                driver_slots[i].handle = -1;
            }
            driver_slot_index = 0;
        } else { /* EXACT: the empty branch leaves a jump at 11CC */
        }
        if (flags != 0) driver_choice_flags_a = 1;
    }
    return index;
}

/* [1B3C:11E2] Remove the effects driver and its slots. One that the music
 * still has is only forgotten. */
void driver_remove_a(void)
{
    int i;

    if (driver_state_a.handle != -1) {
        for (i = 0; i < EFFECT_SLOTS; i++) {
            if (driver_slots[i].handle != -1) {
                audio_sequence_stop(driver_state_a.handle,
                                    driver_slots[i].handle);
                audio_sequence_release(driver_state_a.handle,
                                       driver_slots[i].handle);
                driver_slots[i].handle = -1;
            }
            memory_release(driver_slots[i].buffer);
            driver_slots[i].buffer = 0;
        }
    }
    if (driver_state_b.entry == driver_state_a.entry) {
        driver_state_a.entry = 0;
        driver_state_a.auxiliary = 0;
        driver_state_a.name = 0;
        driver_state_a.timer = -1;
    } else
        driver_remove(&driver_state_a);
}

/* [1B3C:12C8] Load a driver file and start the driver.
 *
 *   state    the record to fill; another driver in it is removed first,
 *            and the same driver stays as it is
 *   tag      the suffix of its sequence files, 4 bytes, or null
 *   rate     how often a second the timer calls a callable driver. The
 *            sign is dropped; a negative rate also sends command 10h with
 *            AX = 4 (no row of the tables has one). 0 for an engine driver
 *   returns  1, or 0 when the driver could not be installed
 *
 * For the two Sound Blaster sample drivers the settings A, I and D of the
 * environment variable BLASTER replace port, interrupt and DMA channel.
 *
 * DEFECT: when the device is not found the handle stays in the record
 * although the driver is no longer registered.
 * ORIGINAL: the suffix that is set from the name of the driver is always
 * overwritten at the end. */
int driver_install(const char *name, struct driver_state *state,
                   const char *tag, int rate)
{
    driver_entry entry;
    struct engine_info *info;
    char *environment;
    char *value;
    int cache_size;

    if (name == 0) return 0;
    if (!file_find(name)) return 0;
    if (state->entry != 0) {
        if (stricmp(state->name, name) == 0) return 1;
        driver_remove(state);
    }
    /* Load the file; a rate tells that it is a callable driver. */
    entry = state->entry = (driver_entry)driver_file_load(name);
    if (state->entry == 0) return 0;
    if (rate != 0) {
        /* A callable driver: start it and give its routine a timer. */
        /* clang-format off */
        asm { mov bx,2; pushf; call dword ptr entry }
        if (rate < 0) {
            asm { mov ax,4; mov bx,10h; pushf; call dword ptr entry }
        }
        /* clang-format on */
        /* The routine for the timer is at offset 3 of the image. */
        state->timer = timer_register((char *)state->entry + 3);
        if (state->timer == -1) {
            memory_release((void *)state->entry);
            state->entry = 0;
            return 0;
        }
        timer_set_frequency(state->timer, rate < 0 ? -rate : rate);
        timer_start(state->timer);
        strcpy(state->tag, stricmp(name, "ALFX.DRV") == 0 ? "ADL" : "SND");
    } else {
        /* An engine driver: register it, and take the usual settings
         * from its own description. */
        state->handle = audio_driver_register((void *)state->entry);
        if (state->handle == -1) {
            memory_release((void *)state->entry);
            state->entry = 0;
            return 0;
        }
        info = audio_engine_info(state->handle);
        memcpy(state->identifier, info->identifier, 4);
        strcpy(state->tag, "XMI");
        /* BLASTER=A220 I5 D1: address (hexadecimal), interrupt, DMA. */
        if (stricmp(name, "SBDIG.ADV") == 0 ||
            stricmp(name, "SBPDIG.ADV") == 0) {
            if ((environment = getenv("BLASTER")) != 0) {
                if ((value = strchr(environment, 'A')) != 0) {
                    value++;
                    info->port = strtol(value, 0, 16);
                }
                if ((value = strchr(environment, 'I')) != 0) {
                    value++;
                    info->irq = info->irq_copy = strtol(value, 0, 10);
                }
                if ((value = strchr(environment, 'D')) != 0) {
                    value++;
                    info->dma = strtol(value, 0, 10);
                }
            }
        }
        /* Look for the device, and start the driver if it is there. */
        if (!audio_driver_detect(state->handle, info->port, info->irq,
                                 info->dma, info->irq_copy)) {
            audio_driver_unregister(state->handle);
            memory_release((void *)state->entry);
            state->entry = 0;
            return 0;
        }
        audio_driver_initialize(state->handle, info->port, info->irq,
                                info->dma, info->irq_copy);
        /* Memory for the timbres, if the driver wants any. */
        cache_size = audio_auxiliary_size(state->handle);
        if (cache_size != 0) {
            state->auxiliary = memory_allocate(cache_size, 0);
            audio_auxiliary_set(state->handle, state->auxiliary, cache_size);
        }
    }
    state->name = name;
    state->tag[0] = 0;
    if (tag != 0) memcpy(state->tag, tag, 4);
    return 1;
}

/* [1B3C:1690] Stop a driver and release it, its timer and its timbre
 * cache. The bank stays. */
void driver_remove(struct driver_state *state)
{
    driver_entry entry;

    if (state != 0) {
        if (state->timer != -1) {
            timer_pause(state->timer);
            timer_release(state->timer);
            state->timer = -1;
        }
        if (state->handle == -1) {
            entry = state->entry;
            if (entry != 0) {
                /* clang-format off */
                asm { mov bx,3; pushf; call dword ptr entry }
                /* clang-format on */
            }
        } else {
            audio_driver_stop(state->handle, 0);
            audio_driver_unregister(state->handle);
            state->handle = -1;
        }
        memory_release((void *)state->entry);
        memory_release(state->auxiliary);
        state->auxiliary = 0;
        state->entry = 0;
        state->name = 0;
    }
}

/* [1B3C:1776] Make the name of a sequence file from the base name and the
 * suffix of the driver; an engine driver also takes a .XMI file.
 *
 *   returns  the name in a buffer of the routine, or null without a
 *            driver or such a file */
const char *driver_bank_file_name(const char *name, struct driver_state *state)
{
    static char derived[14]; /* [DS:8F24] */

    if (name == 0 || state == 0 || (state->handle == -1 && state->entry == 0))
        return 0;
    fnsplit(name, 0, 0, derived, 0);
    strcat(derived, ".");
    strcat(derived, state->tag);
    if (!file_find(derived)) {
        if (state->handle != -1) {
            fnsplit(name, 0, 0, derived, 0);
            strcat(derived, ".XMI");
            if (!file_find(derived)) return 0;
        } else
            return 0;
    }
    return derived;
}

/* [1B3C:1866] Make the name of a timbre file: the base name, or else
 * DEFAULT, with the suffix that the engine driver has given.
 *
 *   returns  the name in a buffer of the routine, or null without a
 *            driver or such a file */
char *driver_records_file_name(const char *name, struct driver_state *state)
{
    static char derived[14]; /* [DS:8F32] */

    if (name == 0 || state == 0 || (state->handle == -1 && state->entry == 0))
        return 0;
    fnsplit(name, 0, 0, derived, 0);
    strcat(derived, ".");
    strcat(derived, state->identifier);
    if (!file_find(derived)) {
        strcpy(derived, "DEFAULT.");
        strcat(derived, state->identifier);
        if (!file_find(derived)) return 0;
    }
    return derived;
}

/* [1B3C:193A] Load a file of sequences and give it to the driver. The old
 * bank is released once the file is found. The file of a callable driver
 * begins with the index; for an engine driver all timbres of the bank are
 * installed.
 *
 *   buffer    where to put the bank, or null to allocate the memory
 *   capacity  the size of the buffer
 *   returns   the bytes used, or 0 when there is no such file or not
 *             enough room */
long driver_bank_load(const char *name, struct driver_state *state,
                      void *buffer, long capacity)
{
    long size;
    long total = 0;
    const char *derived;
    driver_entry entry;
    void *bank;
    int file;

    /* The file takes the place of the bank that is there. */
    derived = driver_bank_file_name(name, state);
    if (derived == 0) return 0;
    driver_bank_release(state);
    state->bank_name = memory_allocate(strlen(derived) + 1, 0);
    strcpy(state->bank_name, derived);
    file = file_open(derived, FILE_READ);
    size = file_size(file);
    /* EXACT: the jump into the first branch; one joined condition gives
     * other code. */
    if (buffer != 0) {
        if (size > capacity) {
        failed:
            file_close(file);
            memory_release(state->bank_name);
            state->bank_name = 0;
            return 0;
        }
    } else if (memory_largest_free() < size + 16)
        goto failed;
    /* A callable driver: the file begins with the index. */
    if (state->handle == -1) {
        if (buffer != 0) {
            state->bank_index = buffer;
            buffer = (void *)((long)buffer + BANK_SEQUENCES); /* EXACT */
        } else {
            state->bank_index = memory_allocate(BANK_SEQUENCES, 0);
            state->bank_owned = 1;
        }
        total += BANK_SEQUENCES;
        size -= BANK_SEQUENCES;
        file_read(file, state->bank_index, BANK_SEQUENCES);
    }
    /* The sequences; then the driver is told, or gets its timbres. */
    if (buffer != 0) {
        state->bank = buffer;
        buffer = (void *)((long)buffer + (int)size); /* EXACT, not used */
    } else {
        state->bank = memory_allocate(size, MEMORY_ALIGNED);
        state->bank_owned = 1;
    }
    total += size;
    file_read(file, state->bank, size);
    file_close(file);
    if (state->handle == -1) {
        entry = state->entry;
        bank = state->bank;
        /* clang-format off */
        asm { push es; les ax,bank; mov dx,es; pop es }
        asm { mov bx,4; pushf; call dword ptr entry }
        /* clang-format on */
    } else
        driver_records_load(name, state);
    return total;
}

/* [1B3C:1BAE] Release a bank and its name. */
void driver_bank_release(struct driver_state *state)
{
    if (state->bank != 0 && state->bank_owned != 0) {
        memory_release(state->bank);
        memory_release(state->bank_index);
    }
    memory_release(state->bank_name);
    state->bank_owned = 0;
    state->bank_name = 0;
    state->bank = 0;
    state->bank_index = 0;
}

/* [DS:5C00] The sequence of ALFX.DRV whose bytes are changed, or -1. */
int driver_callback_sequence = -1;

/* The channel of ALFX.DRV on which every piece of music begins. */
#define MUSIC_CHANNEL 9

/* The original values of its bytes 1 and 3. */
static int driver_callback_priority;    /* [DS:8F42] */
static int driver_callback_attenuation; /* [DS:8F40] */

/* [1B3C:1C36] Start a sequence on a callable driver.
 *
 *   sequence  its number in the bank. The index gives the number the
 *             driver knows it by, a signed byte; -1 is no sequence
 *   volume    0..VOLUME_FULL, or -1 to leave the sequence alone
 *
 * ALFX.DRV has no volume. Instead bytes 1 and 3 of the sequence are
 * changed in place: byte 1, its priority (the driver does not let it
 * replace one of a higher priority), and byte 3, an attenuation of 0 to
 * 63. They are put back before the next start. Byte 0 is the channel.
 * Music begins on MUSIC_CHANNEL, which has no voice; its byte 3 is no
 * attenuation, so it is left as it is.
 *
 * For another driver a negative number is made positive. If the row of
 * the effects driver has flags, the sign also selects the way of
 * playing; the test is the same for the music. */
void driver_callable_play(struct driver_state *state, int sequence, int volume)
{
    int channel;
    driver_entry entry;
    int status;

    entry = state->entry;
    if (sequence == -1) return;
    if (entry == 0) return;
    if (state->bank == 0) return;
    sequence = ((signed char *)state->bank_index)[sequence];
    if (sequence == -1) return;
    if (memcmp(state->name, "ALFX", 4) == 0) {
        sequence &= 0xff;
        /* clang-format off */
        /* Wait until bit 3 of the flags is clear: while it is set, a
         * start still waits for the timer routine of the driver. */
        do {
            asm { xor ax,ax; mov bx,10h; pushf; call dword ptr entry; mov status,ax }
        } while (status & 8);
        /* Put back the two bytes the last start has changed. */
        if (driver_callback_sequence != -1) {
            asm { mov cx,driver_callback_priority; mov dx,1 }
            asm { mov ax,driver_callback_sequence; mov bx,0ah }
            asm { pushf; call dword ptr entry }
            asm { mov cx,driver_callback_attenuation; mov dx,3 }
            asm { mov ax,driver_callback_sequence; mov bx,0ah }
            asm { pushf; call dword ptr entry }
            driver_callback_sequence = -1;
        }
        /* The channel, the first byte of the sequence. */
        asm { mov dx,0; mov ax,sequence; mov bx,9 }
        asm { pushf; call dword ptr entry; mov channel,ax }
        driver_callback_sequence = -1;
        if (volume != -1 && channel != MUSIC_CHANNEL) {
            /* Keep bytes 1 and 3 and scale them by the volume. */
            driver_callback_sequence = sequence;
            asm { mov dx,1; mov ax,sequence; mov bx,9 }
            asm { pushf; call dword ptr entry }
            asm { mov driver_callback_priority,ax }
            asm { mov dx,3; mov ax,sequence; mov bx,9 }
            asm { pushf; call dword ptr entry }
            asm { mov driver_callback_attenuation,ax }
            /* byte 3 = 63 - (((63 - attenuation) * volume) >> 8) */
            asm { mov ax,driver_callback_attenuation; neg ax; add ax,3fh }
            asm { mul byte ptr volume; xchg ah,al; xor ah,ah }
            asm { neg ax; add ax,3fh; mov cx,ax }
            asm { mov dx,3; mov ax,sequence; mov bx,0ah }
            asm { pushf; call dword ptr entry }
            /* byte 1 = (priority * volume) >> 8 */
            asm { mov ax,driver_callback_priority; mov dx,volume; mul dl }
            asm { mov cl,ah; xor ch,ch }
            asm { mov dx,1; mov ax,sequence; mov bx,0ah }
            asm { pushf; call dword ptr entry }
        }
        asm { mov ax,sequence; mov bx,6; pushf; call dword ptr entry }
        /* Give the timer routine of the driver the time to stop. */
        if (sequence == 0) clock_wait(5);
        /* clang-format on */
    } else {
        /* clang-format off */
        /* The sign of the index byte selects 11h or 10h with AX = 4. */
        if (driver_choice_flags_a == 1) {
            if (sequence < 0) {
                asm { mov ax,4; mov bx,11h; pushf; call dword ptr entry }
            } else {
                asm { mov ax,4; mov bx,10h; pushf; call dword ptr entry }
            }
        }
        sequence = sequence < 0 ? -sequence : sequence;
        asm { mov ax,sequence; mov bx,6; pushf; call dword ptr entry }
        /* clang-format on */
    }
}
