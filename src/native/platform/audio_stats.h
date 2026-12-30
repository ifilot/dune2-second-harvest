#pragma once
#include <stdbool.h>

enum { FM_RATE = 48000 };
typedef struct {
    unsigned blocks, underruns, music_starts;
    int music_track;
    bool streaming;
} AudioStats;
