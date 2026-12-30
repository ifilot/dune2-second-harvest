/* ALFX.DRV, the FM driver, behind the entry points of drivers.h. Its code
 * comes from the player's file and is interpreted (src/native/sound/alfx.c);
 * the game thread runs it, and what it writes to the chip goes to output.c.
 *
 * The driver reads the bank through a copy, so it can go on after the
 * program has released the bank (in DOS it then reads freed memory). */
#include "drivers.h"
#include "output.h"
#include "sound/alfx.h"
#include <string.h>

enum { ALFX_SIZE = 6517 };
#define ALFX_FNV 0xf1fad02au /* FNV-1a of the file; alfx.c knows its instructions and entries */

static Alfx alfx;
static uint8_t *live_bank; /* the bank of the last command 04h, or null */
static uint32_t live_size;

static void write_register(void *context, uint8_t reg, uint8_t value)
{
    (void)context;
    output_opl(reg, value);
}

bool callable_load(const void *image, uint32_t size)
{
    const uint8_t *bytes = image;
    uint32_t hash = 2166136261u;
    uint32_t i;

    for (i = 0; i < size; i++) hash = (hash ^ bytes[i]) * 16777619u;
    if (size != ALFX_SIZE || hash != ALFX_FNV) return false;
    memset(&alfx, 0, sizeof alfx);
    memcpy(alfx.image, image, size);
    alfx.write = write_register;
    live_bank = 0;
    return true;
}

/* A failure of the driver (an access outside its three segments)
 * comes back as -1. Every later call fails too, so the music is silent and
 * no bit of the flags may keep a caller waiting: the answer is 0. */
static int16_t answer(int result)
{
    return alfx.failed || result < 0 ? 0 : (int16_t)result;
}

/* The channel of a sequence, its first byte. */
static unsigned channel_of(uint16_t sequence)
{
    unsigned at = (uint16_t)(2 * sequence);
    if (at + 1 >= sizeof alfx.bank) return 0;
    at = alfx.bank[at] | alfx.bank[at + 1] << 8;
    return at < sizeof alfx.bank ? alfx.bank[at] : 0;
}

/* Entries 61, 65 and 94 of DUNE7.ADL and DUNE16.ADL name a sequence that
 * begins with channel 232. DOS then takes its own code for the record of
 * the channel and writes into it; here such a sequence is not started. */
int16_t callable_command(uint16_t bx, uint16_t ax, uint16_t cx, uint16_t dx)
{
    int16_t result;

    if (bx == 6 && channel_of(ax) > 9) return 0;
    result = answer(alfx_command(&alfx, bx, ax, cx, dx));
    /* 0Ah: byte DX of the data of sequence AX = CX. */
    if (bx == 0x0a && live_bank) {
        unsigned at = 2u * ax;
        if (at + 1 < live_size) {
            at = live_bank[at] | live_bank[at + 1] << 8;
            at = (uint16_t)(at + dx);
            if (at < live_size) live_bank[at] = (uint8_t)cx;
        }
    }
    return result;
}

void callable_bank(void *bank, uint32_t size)
{
    if (size > sizeof alfx.bank) size = sizeof alfx.bank;
    memcpy(alfx.bank, bank, size);
    memset(alfx.bank + size, 0, sizeof alfx.bank - size);
    alfx.bank_length = sizeof alfx.bank; /* what lies behind reads as 0 */
    live_bank = bank;
    live_size = size;
    answer(alfx_command(&alfx, 4, 0, 0, ALFX_BANK));
}

void callable_bank_forget(const void *bank)
{
    if (bank == live_bank) live_bank = 0;
}

void callable_service(void)
{
    answer(alfx_tick(&alfx));
}
