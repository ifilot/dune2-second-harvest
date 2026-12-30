#pragma once
#include "audio_stats.h"
#include <AL/al.h>
#include <stdint.h>

enum { FM_BLOCKS = 4, FM_BLOCK_FRAMES = 1024 };
typedef bool (*RenderFM)(int16_t *stereo, int frames);

bool fm_refill(ALuint stream, const ALuint blocks[FM_BLOCKS], AudioStats *stats, RenderFM render);
