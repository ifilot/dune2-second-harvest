/* The sound device: a thread that keeps the queue of an OpenAL source full
 * with what output_render gives. Only this thread uses OpenAL after the
 * start, and the game thread never waits for it but in close. */
#define _POSIX_C_SOURCE 200809L /* nanosleep, with -std=c17 */
#include "output.h"
#include "platform/fm_queue.h"
#include <AL/al.h>
#include <AL/alc.h>
#include <pthread.h>
#include <stdatomic.h>
#include <time.h>

_Static_assert((int)FM_RATE == (int)OUTPUT_RATE, "fm_refill has its own rate");

/* Four blocks of 1024 frames are queued, 85 ms; one is looked for often
 * enough that none is missed. */
enum { POLL_NANOSECONDS = 5000000 };

static ALCdevice *device;
static ALCcontext *context;
static ALuint stream, blocks[FM_BLOCKS];
static pthread_t worker;
static atomic_bool stopping;
static bool running;

static void *service(void *unused)
{
    AudioStats stats = {0};
    const struct timespec pause = {0, POLL_NANOSECONDS};

    (void)unused;
    while (!atomic_load(&stopping)) {
        /* A device that fails (it may be unplugged) ends the sound only. */
        if (!fm_refill(stream, blocks, &stats, output_render)) break;
        nanosleep(&pause, 0);
    }
    return 0;
}

/* Close the device; also after a failed open. The game keeps running. */
void sound_device_close(void)
{
    if (running) {
        atomic_store(&stopping, true);
        pthread_join(worker, 0);
        running = false;
    }
    output_close();
    if (stream) alDeleteSources(1, &stream);
    if (blocks[0]) alDeleteBuffers(FM_BLOCKS, blocks);
    if (context) {
        alcMakeContextCurrent(0);
        alcDestroyContext(context);
    }
    if (device) alcCloseDevice(device);
    stream = blocks[0] = 0;
    context = 0;
    device = 0;
}

/* Open the default device and start to play. Returns false, with nothing
 * open, if there is none: the program then runs without sound, and no
 * routine of the game behaves differently. */
bool sound_device_open(void)
{
    if (running) return false;
    device = alcOpenDevice(0);
    if (device) context = alcCreateContext(device, 0);
    if (context && alcMakeContextCurrent(context)) {
        alGenBuffers(FM_BLOCKS, blocks);
        alGenSources(1, &stream);
        atomic_store(&stopping, false);
        if (alGetError() == AL_NO_ERROR && output_open()) {
            running = pthread_create(&worker, 0, service, 0) == 0;
            if (running) return true;
        }
    }
    sound_device_close();
    return false;
}
