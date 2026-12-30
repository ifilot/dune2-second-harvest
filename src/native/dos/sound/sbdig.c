/* The sample driver of the Sound Blaster, SBDIG.ADV of SOUND.PAK (4685
 * bytes), as far as the program uses it: one VOC file at a time. Written
 * from its disassembly; the addresses are offsets in that file.
 *
 * In DOS the card interrupts at the end of each DMA piece, and the handler
 * (058F) starts the next piece, or goes to the next block of the file. Here
 * the end of a block is computed from its length and rate. sbdig_service
 * looks for it in each timer interrupt and before each command, so that the
 * program sees the end when it asks, as in DOS, and the next sample starts
 * then and not at an interrupt of the timer.
 *
 * Not here: sound buffers (78h to 7Ah), pause and resume (7Fh, 80h) and
 * pan (83h, 84h), which nothing in the program calls, and packed samples:
 * the bytes of a packed block are played as they are. No file has them. */
#include "sbdig.h"
#include "output.h"

/* Values of play_state. */
enum { STATE_READY = 0, STATE_PLAYING = 2, STATE_DONE = 3 };

/* Block types of a VOC file. */
enum {
    BLOCK_END = 0,
    BLOCK_SOUND = 1,
    BLOCK_CONTINUED = 2,
    BLOCK_SILENCE = 3,
    BLOCK_MARKER = 4,
    BLOCK_REPEAT = 6,
    BLOCK_REPEAT_END = 7,
    BLOCK_EXTENDED = 8
};

static int16_t play_state;          /* 014C */
static int16_t volume;              /* 0106: kept, not used by the card */
static const uint8_t *voc_block;    /* 010A */
static const uint8_t *repeat_block; /* 0126 */
static uint16_t repeat_count;       /* 012A */
static uint8_t time_constant;       /* 0116 */
static int extended;                /* 0162: block 8 gave the rate */
static uint8_t extended_constant;   /* 0164 */
static uint64_t block_end;          /* of timer_now, while it plays */
static int waiting;                 /* a block plays; its end is block_end */

static unsigned word_at(const uint8_t *p)
{
    return p[0] | p[1] << 8;
}

static uint32_t block_length(const uint8_t *block)
{
    return word_at(block + 1) | (uint32_t)block[3] << 16;
}

/* 02BA: a block 8 gives the rate of the sound block behind it. */
static void note_extended(void)
{
    if (voc_block[0] != BLOCK_EXTENDED) return;
    extended_constant = voc_block[5];
    extended = 1;
}

/* A block starts at the time start and lasts count samples. */
static void block_starts(uint64_t start, uint32_t count, uint8_t constant)
{
    uint64_t microseconds = (uint64_t)count * (256 - constant);
    block_end = start + (microseconds * TIMER_HZ + 999999) / 1000000;
    waiting = 1;
}

/* 0816 */
static void next_block(void)
{
    voc_block += 4 + block_length(voc_block);
}

/* 086B: go on from the current block to the next one that takes time. The
 * end of the file and any marker end the sound. */
static void play_block(uint64_t start)
{
    for (;;) {
        switch (voc_block[0]) {
        case BLOCK_END:
        case BLOCK_MARKER: play_state = STATE_DONE; return;
        case BLOCK_SOUND:
            time_constant = extended ? extended_constant : voc_block[4];
            extended = 0;
            block_starts(start, block_length(voc_block) - 2, time_constant);
            output_sample(start, voc_block + 6, block_length(voc_block) - 2,
                          256 - time_constant);
            return;
        case BLOCK_CONTINUED:
            block_starts(start, block_length(voc_block), time_constant);
            output_sample(start, voc_block + 4, block_length(voc_block),
                          256 - time_constant);
            return;
        case BLOCK_SILENCE:
            /* The card counts one more than the word at 4. */
            block_starts(start, word_at(voc_block + 4) + 1, voc_block[6]);
            return;
        case BLOCK_REPEAT:
            repeat_count = word_at(voc_block + 4);
            next_block();
            repeat_block = voc_block;
            continue;
        case BLOCK_REPEAT_END:
            if (repeat_count == 0) break;
            voc_block = repeat_block;
            if (repeat_count != 0xffff) repeat_count--;
            continue;
        case BLOCK_EXTENDED: note_extended(); break;
        default: break;
        }
        next_block();
    }
}

/* 058F: the end of a block. */
void sbdig_service(uint64_t now)
{
#ifdef MACHINE_MANUAL
    return; /* the driver of the machine calls sbdig_end */
#endif
    while (waiting && block_end <= now) {
        waiting = 0;
        next_block();
        play_block(block_end);
    }
}

#ifdef MACHINE_MANUAL
bool sbdig_plays(void)
{
    return play_state == STATE_PLAYING;
}

/* What plays is over. */
void sbdig_end(void)
{
    if (play_state != STATE_PLAYING) return;
    waiting = 0;
    play_state = STATE_DONE;
}
#endif

/* 0B73: the description. The card is always found, so the settings only
 * pass through; there is no periodic service. */
static struct engine_info *describe(int16_t slot, uint16_t (*divisor)(void))
{
    static struct engine_info info;
    static const struct engine_info original = {
        0xc8, 2, "VOC", "Creative Labs Sound Blaster(TM) Digital Sound",
        0x220, 7, 1, -1, -1};
    static int read;
    (void)slot;
    (void)divisor;
    if (!read) info = original;
    read = 1;
    return &info;
}

/* 0C3F */
static int16_t detect(int16_t slot, int16_t port, int16_t irq, int16_t dma,
                      int16_t irq_copy)
{
    (void)slot, (void)port, (void)irq, (void)dma, (void)irq_copy;
    extended = 0;
    return 1;
}

/* 118F: stop the sound. */
static void stop(int16_t slot)
{
    (void)slot;
    sbdig_service(timer_now());
    play_state = STATE_READY;
    waiting = 0;
    output_sample_stop();
}

/* 0DA4 */
static void open(int16_t slot, int16_t port, int16_t irq, int16_t dma,
                 int16_t irq_copy)
{
    detect(slot, port, irq, dma, irq_copy);
    volume = 127;
    repeat_count = 0;
    play_state = STATE_READY;
    waiting = 0;
}

/* 0B91 */
static void close(int16_t slot, void *text)
{
    (void)text;
    stop(slot);
}

/* 1068: stop the sound and select the first block of a VOC file, or, unless
 * marker is -1, the block behind that marker. When the marker is not in the
 * file the state stays at STATE_DONE and nothing will be started. */
static void voc_select(int16_t slot, void *sample, int16_t marker)
{
    const uint8_t *voc = sample;

    extended = 0;
    stop(slot);
    play_state = STATE_DONE;
    voc_block = voc + word_at(voc + 0x14);
    if (marker != -1) {
        int16_t found;
        do {
            if (voc_block[0] == BLOCK_END) return;
            note_extended();
            found = voc_block[0] == BLOCK_MARKER
                        ? (int16_t)word_at(voc_block + 4)
                        : -1;
            next_block();
        } while (found != marker);
    }
    play_state = STATE_READY;
}

/* 1122 */
static void play_start(int16_t slot)
{
    (void)slot;
    if (play_state != STATE_READY || !voc_block) return;
    play_state = STATE_PLAYING;
    play_block(timer_now());
}

/* 1235 */
static int16_t get_state(int16_t slot)
{
    (void)slot;
    sbdig_service(timer_now());
    return play_state;
}

/* 0C08, 0C27 */
static void set_volume(int16_t slot, int16_t value)
{
    (void)slot;
    volume = value;
}

static int16_t get_volume(int16_t slot)
{
    (void)slot;
    return volume;
}

const struct driver_command sbdig_commands[] = {
    {COMMAND_DESCRIBE, (driver_routine)describe},
    {COMMAND_DETECT, (driver_routine)detect},
    {COMMAND_OPEN, (driver_routine)open},
    {COMMAND_CLOSE, (driver_routine)close},
    {COMMAND_VOC_SELECT, (driver_routine)voc_select},
    {COMMAND_PLAY_START, (driver_routine)play_start},
    {COMMAND_PLAY_STOP, (driver_routine)stop},
    {COMMAND_PLAY_STATE, (driver_routine)get_state},
    {COMMAND_SET_VOLUME, (driver_routine)set_volume},
    {COMMAND_GET_VOLUME, (driver_routine)get_volume},
    {-1, 0},
};
