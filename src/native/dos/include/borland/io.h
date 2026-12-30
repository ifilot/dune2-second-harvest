/* <io.h>: file handles. open takes its third argument, the mode, as a
 * variable argument, as in Borland's header. */
#ifndef DOS_LOWER_IO_H
#define DOS_LOWER_IO_H
#include "_lower.h"

int chsize(int handle, long size);
int close(int handle);
long filelength(int handle);
long lseek(int handle, long offset, int fromwhere);
int open(const char far *path, int access, ...);
int read(int handle, void far *buf, unsigned len);
int unlink(const char far *path);
int write(int handle, const void far *buf, unsigned len);

#ifndef SEEK_SET
#define SEEK_CUR 1
#define SEEK_END 2
#define SEEK_SET 0
#endif

#endif
