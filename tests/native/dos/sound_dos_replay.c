/* alfxdrv.c of the port for sound_dos_check.py: its writes are kept, and its
 * state can be taken and put back. */
#include "alfxdrv.c"

static uint8_t written[16384][2];
static int count;

void output_opl(uint8_t reg, uint8_t value)
{
    if (count == 16384) return;
    written[count][0] = reg;
    written[count++][1] = value;
}

/* What the driver changes in its own image, 1725 bytes; the rest is code. */
enum { DATA = 0x6bd };

void replay_get(uint8_t *data, uint8_t *bank)
{
    memcpy(data, alfx.image, DATA);
    data[DATA] = alfx.latch;
    data[DATA + 1] = alfx.failed;
    if (bank) memcpy(bank, alfx.bank, sizeof alfx.bank);
}

void replay_set(const uint8_t *data, const uint8_t *bank)
{
    memcpy(alfx.image, data, DATA);
    alfx.latch = data[DATA];
    alfx.failed = data[DATA + 1];
    if (bank) memcpy(alfx.bank, bank, sizeof alfx.bank);
}

/* The writes since the last call. */
int replay_written(void *to)
{
    int n = count;

    memcpy(to, written, 2 * (size_t)n);
    count = 0;
    return n;
}
