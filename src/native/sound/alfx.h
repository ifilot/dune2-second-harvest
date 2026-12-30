#pragma once
#include <stdbool.h>
#include <stdint.h>

// ALFX.DRV, the FM driver of the game, run from the bytes of the player's
// file. It has self-modifying data and a writable sound bank. All offsets in
// these arrays are private to the driver.
typedef void (*OplWrite)(void *context, uint8_t reg, uint8_t value);
typedef struct {
    uint8_t image[6517], bank[16384], stack[256];
    int bank_length;
    bool failed;
    uint8_t latch;
    OplWrite write;
    void *context;
} Alfx;

enum { ALFX_BANK = 0x2000, ALFX_RATE = 72 };
int alfx_command(Alfx *driver, unsigned command, uint16_t ax, uint16_t cx, uint16_t dx);
int alfx_tick(Alfx *driver);
