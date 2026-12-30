#include "fm_queue.h"

static bool prepare(ALuint block, RenderFM render) {
    int16_t pcm[FM_BLOCK_FRAMES * 2];
    if (!render(pcm, FM_BLOCK_FRAMES))
        return false;
    alBufferData(block, AL_FORMAT_STEREO16, pcm, sizeof pcm, FM_RATE);
    return alGetError() == AL_NO_ERROR;
}

static bool start_queue(ALuint stream, const ALuint blocks[FM_BLOCKS], int prepared,
                        AudioStats *stats, RenderFM render) {
    for (int i = prepared; i < FM_BLOCKS; i++)
        if (!prepare(blocks[i], render))
            return false;
    alSourceQueueBuffers(stream, FM_BLOCKS, blocks);
    alSourcePlay(stream);
    stats->blocks += FM_BLOCKS;
    return alGetError() == AL_NO_ERROR;
}

bool fm_refill(ALuint stream, const ALuint blocks[FM_BLOCKS], AudioStats *stats, RenderFM render) {
    ALint queued = 0, done = 0;
    alGetSourcei(stream, AL_BUFFERS_QUEUED, &queued);
    if (alGetError() != AL_NO_ERROR)
        return false;
    // Initial playback or a deliberate stop for a bank change.
    if (!queued)
        return start_queue(stream, blocks, 0, stats, render);

    alGetSourcei(stream, AL_BUFFERS_PROCESSED, &done);
    if (alGetError() != AL_NO_ERROR || queued != FM_BLOCKS || (unsigned)done > FM_BLOCKS)
        return false;
    for (int i = 0; i < done; i++) {
        ALuint fresh[FM_BLOCKS];
        alSourceUnqueueBuffers(stream, 1, fresh);
        if (alGetError() != AL_NO_ERROR || !prepare(fresh[0], render))
            return false;

        // The mixer can drain the tail during synthesis. A stopped
        // source starts from the head, including any played buffers
        // still attached. Keep the just-rendered block first and
        // replace every played buffer before restarting.
        ALint state = 0;
        alGetSourcei(stream, AL_SOURCE_STATE, &state);
        if (alGetError() != AL_NO_ERROR)
            return false;
        if (state == AL_STOPPED) {
            alSourceUnqueueBuffers(stream, FM_BLOCKS - 1, fresh + 1);
            if (alGetError() != AL_NO_ERROR)
                return false;
            stats->underruns++;
            return start_queue(stream, fresh, 1, stats, render);
        }
        // Submit each block as soon as possible when running low.
        alSourceQueueBuffers(stream, 1, fresh);
        if (alGetError() != AL_NO_ERROR)
            return false;
        stats->blocks++;
    }
    return true;
}
