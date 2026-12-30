/* <dir.h>: the current drive and directory, and the parts of a path. */
#ifndef DOS_LOWER_DIR_H
#define DOS_LOWER_DIR_H
#include "_lower.h"

#define WILDCARDS 0x01
#define EXTENSION 0x02
#define FILENAME  0x04
#define DIRECTORY 0x08
#define DRIVE     0x10

#define MAXPATH   80
#define MAXDRIVE  3
#define MAXDIR    66
#define MAXFILE   9
#define MAXEXT    5

int fnsplit(const char far *path, char far *drive, char far *dir,
            char far *name, char far *ext);
char far *getcwd(char far *buf, int buflen);
int getdisk(void);
int setdisk(int drive);

#endif
