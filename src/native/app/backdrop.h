// The battle behind the menu (dos/host/backdrop.h), played by classic100 with
// the files of the store. To be stopped before an engine plays and before
// another folder is linked.
#pragma once
#include "dos/host/backdrop.h"

// False without the files of v1.0, or when it runs already.
bool backdrop_start(void);
// The newest picture, BACKDROP_WIDTH * BACKDROP_HEIGHT * 3 bytes; true when it
// is another one than the last. Always the same buffer: only what differs is
// written, and changed says which blocks that are (BACKDROP_BLOCKS bytes, for
// blur). Not called for a quarter of a second, as with a hidden window, the
// battle stands still.
bool backdrop_frame(uint8_t *rgb, uint8_t *changed);
// The camera: which part of the picture the window shows. Its size is that,
// 8 to 5 and 58 by 36 tiles, and its corner goes round slowly. The place has a
// fraction, to be asked for each picture of the window and to be kept by who
// draws (screen.c).
enum { CAMERA_WIDTH = 928, CAMERA_HEIGHT = 580 };
void backdrop_camera(double seconds, double *x, double *y);
// The strength of the blur on it, in its pixels.
#define BATTLE_SOFT 1.3f
// The number of the battle of the last picture, from 1: a new one has begun
// when it changes. No picture comes for a moment before that.
int backdrop_battle(void);
// At any time, as often as you like.
void backdrop_stop(void);
