/* The interpreter of src/native/sound/alfx.c for alfx_check.py, which needs
 * one instruction at a time and hashes of the writes of a whole track. */
#include "sound/alfx.c"
#include <string.h>

static uint8_t written[64];
static int writes;

static void keep(void *context, uint8_t reg, uint8_t value)
{
    (void)context;
    if (writes < 32) {
        written[2 * writes] = reg;
        written[2 * writes + 1] = value;
    }
    writes++;
}

/* registers: AX CX DX BX SP BP SI DI, ES CS SS DS, IP, and CF ZF SF OF as
 * bits 0 to 3. Returns -1 for an instruction that is not known, 1 for an
 * access outside the segments, else 0. */
int one_step(Alfx *d, uint16_t *registers, uint8_t *out, int *count)
{
    Cpu c = {.d = d, .ip = registers[12]};
    bool known;

    memcpy(c.r, registers, sizeof c.r);
    memcpy(c.segment, registers + 8, sizeof c.segment);
    c.flags = (Flags){registers[13] & 1, registers[13] >> 1 & 1, registers[13] >> 2 & 1, registers[13] >> 3 & 1};
    d->failed = false;
    d->write = keep;
    writes = 0;
    known = step(&c);
    memcpy(registers, c.r, sizeof c.r);
    memcpy(registers + 8, c.segment, sizeof c.segment);
    registers[12] = c.ip;
    registers[13] = c.flags.carry | c.flags.zero << 1 | c.flags.sign << 2 | c.flags.overflow << 3;
    memcpy(out, written, sizeof written);
    *count = writes;
    return !known ? -1 : d->failed;
}

static uint32_t hash;
static unsigned pairs_written;

static void add(void *context, uint8_t reg, uint8_t value)
{
    (void)context;
    hash = (hash ^ reg) * 16777619u;
    hash = (hash ^ value) * 16777619u;
    pairs_written++;
}

/* The hash of the writes and tick ends of a sequence; 0 when a call fails. */
uint32_t track(Alfx *d, unsigned sequence, int ticks, unsigned *count)
{
    int i;

    d->write = add;
    d->bank_length = sizeof d->bank;
    hash = 2166136261u;
    pairs_written = 0;
    if (alfx_command(d, 2, 0, 0, 0) < 0 || alfx_command(d, 4, 0, 0, ALFX_BANK) < 0
        || alfx_command(d, 6, sequence, 0, 0) < 0)
        return 0;
    for (i = 0; i < ticks; i++) {
        if (alfx_tick(d) < 0) return 0;
        hash = (hash ^ 256u) * 16777619u;
    }
    *count = pairs_written;
    return hash;
}

int size_of_alfx(void) { return sizeof(Alfx); }
