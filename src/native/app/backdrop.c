#include "backdrop.h"
#include "store.h"
#include <math.h>

extern const HostBackdrop classic100_host_backdrop;

bool backdrop_start(void) {
    int count;
    const StoreFile *files = store_files(FILES_V100, &count);
    return files && classic100_host_backdrop.start(files, count, false);
}

bool backdrop_frame(uint8_t *rgb, uint8_t *changed) {
    return classic100_host_backdrop.frame(rgb, changed);
}

// An ellipse once in 30 seconds: about 8 pixels of the map a second, never
// still and with no corner. It uses the room that the picture has.
void backdrop_camera(double seconds, double *x, double *y) {
    const double angle = seconds * (2 * 3.14159265358979 / 30);
    const double across = (BACKDROP_WIDTH - CAMERA_WIDTH) / 2 - 2;
    const double down = (BACKDROP_HEIGHT - CAMERA_HEIGHT) / 2 - 2;
    *x = 2 + across * (1 + cos(angle));
    *y = 2 + down * (1 + sin(angle));
#ifdef CAMERA_WHOLE // for camera_check.py, which has to notice it
    *x = (int)*x;
    *y = (int)*y;
#endif
}

int backdrop_battle(void) { return classic100_host_backdrop.battle(); }

void backdrop_stop(void) { classic100_host_backdrop.stop(); }
