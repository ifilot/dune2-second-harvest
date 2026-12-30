// The sounds of Enhanced through OpenAL: effects side by side, one voice, one
// unit that answers and the ticks of the credits. The computer may have no sound; then nothing is heard,
// and nothing else changes.
#pragma once
#include "music.h"
#include "sounds.h"

bool speaker_open(const Sound *sounds); // SOUNDS of them; false when there is no sound
void speaker_close(void);
void speaker_volume(int music, int sound); // 0 to 10, also of what is heard already
// Has to come again within half a second, or the music stops until it does.
// fresh: another tune has begun, at once.
void speaker_music(bool fresh);
bool speaker_speaking(void);
void speaker_play(const Heard *heard);
bool speaker_good(void); // OpenAL has taken everything so far
