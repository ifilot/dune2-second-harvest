#include "speaker.h"
#include <AL/al.h>
#include <AL/alc.h>

enum { EFFECTS = 16, VOICE = EFFECTS, ANSWER, COUNTER, COUNTERS = 4, SOURCES = COUNTER + COUNTERS };
static const float effect_gain = .6f, voice_gain = 1, answer_gain = .8f; // the voice is heard above a battle

static ALCdevice *device;
static ALCcontext *context;
static ALuint sources[SOURCES], buffers[SOUNDS];
static bool open, good;
static float loud = 1, gains[SOURCES]; // the second without the first
// The music: blocks that wait their turn, half a second of them.
enum { BLOCKS = 12, BLOCK = 2048, AT_ONCE = 3 };
static ALuint stream, blocks[BLOCKS], idle[BLOCKS];
static int idle_count;
static float music_loud;
static int counter; // the source of the last tick

static void check(void) { good &= alGetError() == AL_NO_ERROR; }

static bool busy(int source) {
    ALint state = AL_STOPPED;
    alGetSourcei(sources[source], AL_SOURCE_STATE, &state);
    return state == AL_PLAYING;
}

static void play(int source, SoundId sound, float gain, float side) {
    if (!buffers[sound])
        return;
    alSourceStop(sources[source]);
    alSourcei(sources[source], AL_BUFFER, (ALint)buffers[sound]);
    gains[source] = gain;
    alSourcef(sources[source], AL_GAIN, gain * loud);
    alSource3f(sources[source], AL_POSITION, side, 0, -1);
    alSourcePlay(sources[source]);
}

void speaker_close(void) {
    if (open) {
        alDeleteSources(SOURCES, sources);
        alDeleteSources(1, &stream);
        alDeleteBuffers(BLOCKS, blocks);
        for (int i = 0; i < SOUNDS; i++)
            if (buffers[i])
                alDeleteBuffers(1, buffers + i);
    }
    if (context) {
        alcMakeContextCurrent(NULL);
        alcDestroyContext(context);
    }
    if (device)
        alcCloseDevice(device);
    for (int i = 0; i < SOUNDS; i++)
        buffers[i] = 0;
    device = NULL;
    context = NULL;
    open = false;
}

bool speaker_open(const Sound *sounds) {
    speaker_close();
    device = alcOpenDevice(NULL);
    context = device ? alcCreateContext(device, NULL) : NULL;
    if (context && alcMakeContextCurrent(context)) {
        alGetError();
        alGenSources(SOURCES, sources);
        alGenSources(1, &stream);
        alGenBuffers(BLOCKS, blocks);
        for (idle_count = 0; idle_count < BLOCKS; idle_count++)
            idle[idle_count] = blocks[idle_count];
        open = alGetError() == AL_NO_ERROR;
    }
    if (!open) {
        speaker_close();
        return false;
    }
    good = true;
    for (int i = 0; i < SOURCES; i++) { // the side is all that its place says
        alSourcei(sources[i], AL_SOURCE_RELATIVE, AL_TRUE);
        alSourcef(sources[i], AL_ROLLOFF_FACTOR, 0);
    }
    alSourcei(stream, AL_SOURCE_RELATIVE, AL_TRUE);
    alSourcef(stream, AL_GAIN, music_loud);
    for (int i = 0; i < SOUNDS; i++)
        if (sounds[i].size) {
            alGenBuffers(1, buffers + i);
            alBufferData(buffers[i], AL_FORMAT_MONO8, sounds[i].samples, (ALsizei)sounds[i].size, sounds[i].rate);
        }
    check();
    return true;
}

// By the square, so that each step is heard as much as the others.
void speaker_volume(int music, int sound) {
    loud = (float)(sound * sound) / 100;
    music_loud = (float)(music * music) / 100;
    if (open)
        alSourcef(stream, AL_GAIN, music_loud);
    for (int i = 0; open && i < SOURCES; i++)
        alSourcef(sources[i], AL_GAIN, gains[i] * loud);
}

static void take_back(void) {
    ALint done = 0;
    alGetSourcei(stream, AL_BUFFERS_PROCESSED, &done);
    if (done > 0 && done <= BLOCKS - idle_count) {
        alSourceUnqueueBuffers(stream, done, idle + idle_count);
        idle_count += done;
    }
}

void speaker_music(bool fresh) {
    static int16_t samples[BLOCK];
    if (!open)
        return;
    ALint state = AL_INITIAL;
    alGetSourcei(stream, AL_SOURCE_STATE, &state);
    if (fresh) { // what waits is of the tune before
        alSourceStop(stream);
        take_back();
        state = AL_STOPPED;
    }
    if (!music_loud) { // no work for nothing
        if (state == AL_PLAYING)
            alSourcePause(stream);
        return;
    }
    take_back();
    // A few at a time: a frame of the picture does not wait for all of them.
    for (int i = 0; i < AT_ONCE && idle_count; i++) {
        const ALuint block = idle[--idle_count];
        music_render(samples, BLOCK);
        alBufferData(block, AL_FORMAT_MONO16, samples, sizeof samples, MUSIC_RATE);
        alSourceQueueBuffers(stream, 1, &block);
    }
    if (state != AL_PLAYING)
        alSourcePlay(stream);
    check();
}

bool speaker_speaking(void) { return open && busy(VOICE); }
bool speaker_good(void) { return good; }

void speaker_play(const Heard *h) {
    if (!open)
        return;
    for (int i = 0, source = 0; i < h->effect_count; i++) {
        while (source < EFFECTS && busy(source)) source++;
        if (source == EFFECTS)
            break; // enough noise already
        play(source++, h->effects[i].sound, effect_gain * h->effects[i].volume, h->effects[i].side);
    }
    // While the counter runs, the ticks ring on over each other, but there are not
    // more of them than can be told apart.
    float since = 1;
    if (h->tick && busy(COUNTER + counter))
        alGetSourcef(sources[COUNTER + counter], AL_SEC_OFFSET, &since);
    if (h->tick && since > .07f) {
        counter = (counter + 1) % COUNTERS;
        play(COUNTER + counter, h->tick, h->tick == SOUND_CREDIT_UP ? .08f : h->tick == SOUND_CREDIT_DOWN ? .27f : .24f, 0); // all are heard alike
    }
    if (h->answer)
        play(ANSWER, h->answer, answer_gain, 0);
    if (h->word) {
        alSourceStop(sources[ANSWER]);
        play(VOICE, h->word, voice_gain, 0);
    }
    check();
}
