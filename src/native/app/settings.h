// What is remembered from one start to the next: second-harvest.cfg beside the
// executable, UTF-8, a line for each version that was linked and for each
// setting that was chosen,
//   v1.0 = C:\GAMES\DUNE2
//   engine = classic107
//   questions = off
//   full screen = on
// Lines with other words are passed over, and gone when it is written again.
#pragma once
#include "store.h"

// The folder of the executable with a separator behind it, and a name in it.
// False when that is too long or not known.
bool beside(const char *executable, const char *name, char path[STORE_PATH]);
// The whole path of a file or folder that is there; else it stays.
void absolute(char path[STORE_PATH]);

typedef struct {
    char engine[24];            // the id of the one chosen last, or ""
    int questions, full_screen; // 1 and 0; -1 when it was never chosen
} Choices;
extern Choices choices;
// Writes them; false when that is not possible.
bool settings_save(void);

// Take the choices, and link the folders remembered. False when there are none, or when one is
// refused; then reason says why, and it stays remembered.
bool settings_read(const char *executable, char reason[STORE_REASON]);
// Link a folder and, with keep, remember it. True when it is linked; reason
// then is empty or says that it could not be remembered.
bool settings_link(const char *path, bool keep, char reason[STORE_REASON]);
// The folder of a version, or "".
const char *settings_folder(FileSet set);
