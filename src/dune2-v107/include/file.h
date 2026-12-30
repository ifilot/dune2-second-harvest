/* Files: the configuration, the catalogue of known file names and the
 * open files. */
#ifndef DUNE2_FILE_H
#define DUNE2_FILE_H

#include "types.h"

/* The file DUNE.CFG, 10 bytes. */
typedef struct Config {
    unsigned char video;            /* +00 main takes 7, 8, 10, 11, 12 */
    unsigned char music;            /* +01 row of driver_choices_b */
    unsigned char sound;            /* +02 row of driver_choices_a */
    unsigned char voice;            /* +03 row of driver_sample_names */
    unsigned char mouse;            /* +04 0: keys move the pointer */
    unsigned char extended;         /* +05 use extended memory */
    unsigned char unused_06[2];     /* +06 encoded with the rest; no reader
                                     * here or in SETUP, which writes 0 */
    unsigned char language;         /* +08 v1.07: 0 English, 1 French,
                                     * 2 German; not encoded */
    unsigned char checksum;         /* +09 sum of bytes 0..7, xor A5h */
} Config;

/* A file name, for a member of a .PAK archive with its place there;
 * the archives have rows of their own. 19 bytes. */
typedef struct FileEntry {
    char far *name;
    unsigned long size;             /* +04 */
    unsigned char far *buffer;      /* +08 the file when held in memory; for
                                     * a member that of its archive */
    unsigned long position;         /* +0C in the archive */
    char archive;                   /* +10 row of its archive (PACKED),
                                     * else the number of its disk */
    unsigned char unused_11;        /* +11 0 in all rows, no reader */
    unsigned char flags;            /* +12 */
} FileEntry;

/* The second argument of file_open (file.c). Bit 0 asks for reading,
 * bit 1 for writing; writing alone creates or empties the file. */
#define FILE_READ           1
#define FILE_WRITE          2
#define FILE_READ_WRITE     3

/* The third argument of file_seek: where the offset counts from. */
#define FILE_SEEK_START     0
#define FILE_SEEK_CURRENT   1
#define FILE_SEEK_END       2

/* FileEntry.flags. */
#define FILE_ENTRY_INDEXED  0x01    /* an archive whose list of
                                     * members has been read */
#define FILE_ENTRY_PRELOAD  0x02    /* as FILE_ENTRY_KEEP, and opened once
                                     * at start-up when extended memory is
                                     * used */
#define FILE_ENTRY_KEEP     0x04    /* held in pool memory once opened, if
                                     * there is room */
#define FILE_ENTRY_DISCARD  0x08    /* file_close releases its buffer */
#define FILE_ENTRY_PACKED   0x10    /* a member of an archive: read
                                     * there when no loose file exists */

/* Error numbers of the file routines: the index of error_formats
 * (messages.c), the argument of the file error handler. */
enum {
    ERROR_FILE_CREATE = 0,
    ERROR_FILE_MODE = 1,
    ERROR_FILE_NOT_FOUND = 2,
    ERROR_FILE_SLOTS = 3,
    ERROR_CLOSE_UNOPENED = 4,
    ERROR_READ_UNOPENED = 5,
    ERROR_WRITE_UNOPENED = 6,
    ERROR_SEEK_UNOPENED = 7,
    ERROR_SEEK_ORIGIN = 8,
    ERROR_WRITE_RESIDENT = 9,
    ERROR_FATAL_DISK = 12
};

/* Tags of the chunks of an IFF file (saved games, the help texts of the
 * mentat, pictures): four letters, the first in the low byte. */
#define CHUNK_FORM  0x4d524f46UL
#define CHUNK_SCEN  0x4e454353UL
#define CHUNK_NAME  0x454d414eUL
#define CHUNK_INFO  0x4f464e49UL
#define CHUNK_MAP   0x2050414dUL
#define CHUNK_PLYR  0x52594c50UL
#define CHUNK_UNIT  0x54494e55UL
#define CHUNK_BLDG  0x47444c42UL
#define CHUNK_TEAM  0x4d414554UL

/* An open file, 16 bytes. */
typedef struct FileSlot {
    int available;
    int descriptor;                 /* +02 DOS handle, 0: read from memory */
    long position;                  /* +04 from the start of the file, or of
                                     * the member of an archive */
    int catalogue_index;            /* +08 -1: a file that is not listed */
    int mode;                       /* +0A FILE_READ... */
    char far *name;                 /* +0C */
} FileSlot;

#endif
