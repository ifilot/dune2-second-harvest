/* The file system: files on disk, members of .PAK archives and copies
 * held in extended memory, all read and written through one set of
 * handles.
 *
 * Resident segment 1D19 (directory row 37), 000F..1CA3. One original
 * source file; the names are assigned, not historical. The bytes
 * 1D19:0000..000E are the end of the last routine of row 36.
 *
 * Main data
 *   file_catalogue   the files the program knows (FileEntry, file.h;
 *                    the table stands in globals.c): size, archive,
 *                    place in the archive, copy in memory. A file that
 *                    is not listed can be opened as well; its index in
 *                    the catalogue is -1.
 *   file_slots       the open files (FileSlot, file.h). A handle is an
 *                    index into this table. A slot whose descriptor is
 *                    0 reads from memory.
 *   file_activity    counts the DOS calls and services under way
 *
 * How the routines relate
 *   file_open looks for the name in three places: a loose file on disk
 *   goes before the member of an archive, but a copy in memory is read
 *   in place of either. file_read, file_write and file_seek work on the
 *   slot. The file_dos_ routines are the calls of the C library, each
 *   counted in file_activity. file_find tells whether a file can be
 *   opened and looks on other drives; file_retry and file_fatal report
 *   an error through file_error_handler (engdata.c). file_initialize,
 *   file_force_preload and file_release bring files into extended
 *   memory (xmspool.c) and drop them, by changing the flags of the row
 *   and then opening and closing the file.
 *
 * Build: bcc -ml -y. */
#include <io.h>
#include <dir.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <sys/stat.h>
#include "dune2.h"

/* The uninitialized data of this file, DS:8F44..8F48.
 * EXACT: defined in front of the declaration headers, highest address first;
 * the compiler lays these out in the reverse order of their first
 * declaration (dune2.h). Drives count from 0 for A:. */
char file_highest_drive; /* [DS:8F48] set by drive_initialize */
char file_current_drive; /* [DS:8F47] set there too; no reader */
char file_activity;      /* [DS:8F46] not 0 while a file is worked on;
                          * the keyboard and mouse handlers then ignore
                          * input if input is being recorded */
int file_found_drive;    /* [DS:8F44] the drive plus one where file_find
                          * found a file by its search, -1 if there was
                          * none; no reader outside file_find */

/* [DS:5D06] Not 0: file_find looks on all drives for a missing file. */
char file_search_drives = 1;

#define FILE_SLOTS 20

/* [31DF:0000] The open files. file_initialize marks them all free. */
FileSlot far file_slots[FILE_SLOTS];

#include "g_data.h"
#include "g_flow.h"
#include "e_data.h"
#include "e_files.h"
#include "e_memory.h"

/* The most bytes given to DOS in one call, and the largest block of
 * conventional memory used to reach extended memory. */
#define CHUNK_LIMIT 32000
#define TRANSFER_LIMIT 5000UL /* EXACT: a long */

/* A row of the catalogue. */
#define ENTRY(index) file_catalogue[index]


/* A pointer moved on as one 32-bit number. That is the arithmetic of a
 * place in extended memory; for conventional memory it is right as long
 * as the offset does not overflow. */
#define ADVANCE(pointer, count)                                               \
    ((void far *)((unsigned long)(pointer) + (count)))

/* [1D19:000F] The current drive, 0 for A:. This routine and the seven
 * after it call the C library and count the call in file_activity. */
int far file_getdisk(void)
{
    int result;
    file_activity++;
    result = getdisk();
    file_activity--;
    return result;
}

/* [1D19:002E] Select a drive; returns the number of drives. */
int far file_setdisk(int drive)
{
    int result;
    file_activity++;
    result = setdisk(drive);
    file_activity--;
    return result;
}

/* [1D19:0051] Close a DOS handle; 0, or -1 for an error. */
int far file_dos_close(int descriptor)
{
    int result;
    file_activity++;
    result = close(descriptor);
    file_activity--;
    return result;
}

/* [1D19:0074] Delete a file; 0, or -1 for an error. */
int far file_unlink(const char far *name)
{
    int result;
    file_activity++;
    result = unlink(name);
    file_activity--;
    return result;
}

/* [1D19:009B] Move the pointer of a DOS handle; returns its new place,
 * or -1 for an error. */
long far file_dos_seek(int descriptor, long position, int origin)
{
    long result;
    file_activity++;
    result = lseek(descriptor, position, origin);
    file_activity--;
    return result;
}

/* [1D19:00CF] Read from a DOS handle; returns the number of bytes, and
 * 65535 (-1 in 16 bits) for an error. */
unsigned int far file_dos_read(int descriptor, void far *buffer,
                               unsigned int count)
{
    unsigned int result;
    file_activity++;
    result = read(descriptor, buffer, count);
    file_activity--;
    return result;
}

/* [1D19:00FD] Write to a DOS handle; returns as file_dos_read does. */
unsigned int far file_dos_write(int descriptor, const void far *buffer,
                                unsigned int count)
{
    unsigned int result;
    file_activity++;
    result = write(descriptor, buffer, count);
    file_activity--;
    return result;
}

/* [1D19:012B] Open a file; returns the DOS handle, or -1. `flags` and
 * `permissions` are those of open() in the C library. */
int far file_dos_open(const char far *name, int flags, int permissions)
{
    int result;
    file_activity++;
    result = open(name, flags, permissions);
    file_activity--;
    return result;
}

/* [1D19:0159] The number of free slots. Nothing in the program calls
 * it. */
int far file_available_slots(void)
{
    register int count = 0;
    register int slot;
    for (slot = 0; slot < FILE_SLOTS; slot++)
        if (file_slots[slot].available) count++;
    return count;
}

/* [1D19:0184] How much extended memory the files that are to be held
 * there need: the sizes of the marked rows, with 16 bytes for the header
 * of each block, but not more than `limit`.
 *
 * DEFECT: the end of the table is a row whose name is a null pointer.
 * The loop does not test the pointer, only the first character, so at
 * the end it reads the byte at 0000:0000 (the low byte of interrupt
 * vector 0) and stops there only if that is 0. file_initialize and
 * file_catalogue_find test the pointer. */
unsigned long far file_preload_size(unsigned long limit)
{
    FileEntry far *entry;
    unsigned long total = 0;
    for (entry = file_catalogue; *entry->name; entry++) {
        if ((entry->flags & (FILE_ENTRY_PRELOAD | FILE_ENTRY_KEEP)) &&
            entry->size)
            total += entry->size + 16;
    }
    return total > limit ? limit : total;
}

/* [1D19:0204] Open a file; returns its handle, or -1 when it was not
 * found and the error handler gave up.
 *
 *   mode     FILE_READ, FILE_WRITE or FILE_READ_WRITE
 *
 * - A listed member of an archive that has no loose file on disk, opened
 *   for reading: the archive is opened and its slot is given to the
 *   member. The first time, the list at the start of the archive is
 *   read: for each member a 4 byte position and a name ending in 0,
 *   with a position of 0 at the end. It fills in the rows of the
 *   members.
 * - A file with a copy in memory: the slot gets descriptor 0.
 * - Any other file is opened by DOS. If its row asks for it, it is not
 *   opened for writing and there is room, it is loaded into extended
 *   memory at once and the DOS handle closed.
 *
 * ORIGINAL: a member that the catalogue does not list is passed over, so
 * its bytes count as part of the listed member in front of it.
 *
 * DEFECT: a member opened for writing whose archive is in memory
 * releases the block at its own buffer pointer, which is the block of
 * the whole archive; the rows of the archive and of its other members
 * keep pointing to it.
 *
 * DEFECT: when a loose file has taken the place of a member, the row
 * loses FILE_ENTRY_PACKED but keeps the position in the archive, and
 * file_seek still subtracts it. */
int far file_open(const char far *name, int mode)
{
    register int slot;
    int descriptor;
    int flags;
    int catalogue;
    int exists;
    unsigned long position;
    int entry;
    int previous;
    char archive_name[14];

    /* Find a free slot, the row of the file, and whether there is a loose
     * file of that name on the disk. */
    file_activity++;
    for (slot = 0; slot < FILE_SLOTS; ++slot) {
        if (file_slots[slot].available) break;
    }
    if (slot == FILE_SLOTS) file_fatal(ERROR_FILE_SLOTS, name);
    catalogue = file_catalogue_find(name);
    exists = 0;
    {
        int raw_handle;
        raw_handle = file_dos_open(name, O_RDONLY | O_BINARY, S_IREAD);
        if (raw_handle != -1) {
            file_dos_close(raw_handle);
            exists = 1;
        }
    }
    if (catalogue != -1 && (ENTRY(catalogue).flags & FILE_ENTRY_PACKED) &&
        !exists && !(mode & FILE_WRITE)) {
        /* A member of an archive: open the archive, which picks the
         * slot. */
        slot = file_open(ENTRY(ENTRY(catalogue).archive).name, mode);
        if (!(ENTRY(file_slots[slot].catalogue_index).flags &
              FILE_ENTRY_INDEXED)) {
            /* The first time: read the list of members. The size of a
             * member is known when the next one is reached. */
            previous = -1;
            while (file_read(slot, &position, 4), position) {
                entry = 0;
                do {
                    file_read(slot, archive_name + entry, 1);
                } while (archive_name[entry++] != 0);
                entry = file_catalogue_find(archive_name);
                if (entry != -1) {
                    if ((ENTRY(entry).flags & FILE_ENTRY_PACKED) &&
                        ENTRY(entry).archive ==
                            file_slots[slot].catalogue_index) {
                        ENTRY(entry).buffer =
                            ENTRY(ENTRY(catalogue).archive).buffer;
                        ENTRY(entry).position =
                            position +
                            ENTRY(file_slots[slot].catalogue_index).position;
                        if (previous != -1)
                            ENTRY(previous).size = ENTRY(entry).position -
                                                   ENTRY(previous).position;
                        previous = entry;
                    }
                    continue; /* EXACT */
                }
            }
            /* The last member ends with the archive. */
            if (previous != -1)
                ENTRY(previous).size = file_size(slot) -
                                       ENTRY(previous).position;
            ENTRY(file_slots[slot].catalogue_index).flags |=
                FILE_ENTRY_INDEXED;
        }
        /* The slot becomes that of the member, at its start. */
        file_slots[slot].catalogue_index = catalogue;
        file_slots[slot].name = ENTRY(catalogue).name;
        file_seek(slot, 0, FILE_SEEK_START);
    } else {
        /* A file of its own: the flags for DOS. */
        flags = O_RDONLY | O_BINARY; /* EXACT: set here and below */
        switch (mode) {
        case FILE_READ: flags = O_RDONLY | O_BINARY; break;
        case FILE_READ_WRITE: flags = O_RDWR | O_BINARY; break;
        case FILE_WRITE:
            flags = O_WRONLY | O_CREAT | O_TRUNC | O_BINARY;
            break;
        default: file_fatal(ERROR_FILE_MODE, name); break;
        }
        /* A copy in memory cannot be written; that of a member is given
         * up, any other is a fatal error. */
        if ((mode & FILE_WRITE) && catalogue != -1 &&
            ENTRY(catalogue).buffer) {
            if (ENTRY(catalogue).flags & FILE_ENTRY_PACKED) {
                memory_release(ENTRY(catalogue).buffer);
                ENTRY(catalogue).buffer = 0;
            } else {
                file_fatal(ERROR_WRITE_RESIDENT, name);
            }
        }
        if (catalogue != -1 && ENTRY(catalogue).buffer) {
            /* Held in memory: read from there. */
            file_slots[slot].catalogue_index = catalogue;
            file_slots[slot].available = 0;
            file_slots[slot].position = 0;
            file_slots[slot].name = ENTRY(catalogue).name;
            file_slots[slot].descriptor = 0;
            file_slots[slot].mode = mode;
        } else {
            /* On disk: find the drive, which becomes the current one, and
             * open the file; ask the user as long as that fails. */
            if (mode & FILE_READ) {
                if (!file_find_retry(name)) {
                    file_activity--;
                    return -1;
                }
            } else {
                file_find(name);
            }
            descriptor = -1; /* EXACT */
            for (;;) {
                descriptor = file_dos_open(name, flags,
                                           flags == (O_RDONLY | O_BINARY)
                                               ? S_IREAD
                                               : S_IREAD | S_IWRITE);
                /* EXACT: with an else */
                if (descriptor != -1)
                    break;
                else if (!file_retry(ERROR_FILE_NOT_FOUND,
                                     (char far *)name)) {
                    file_activity--;
                    return -1;
                }
            }
            /* A loose file is no member of an archive any more, and its
             * size is that on the disk. */
            if (exists && catalogue != -1) {
                ENTRY(catalogue).flags &= ~FILE_ENTRY_PACKED;
                ENTRY(catalogue).size = 0;
            }
            if (catalogue != -1) {
                ENTRY(catalogue).size = file_dos_seek(descriptor, 0,
                                                      FILE_SEEK_END);
                file_dos_seek(descriptor, 0, FILE_SEEK_START);
            }

            /* Fill in the slot. */
            file_slots[slot].catalogue_index = catalogue;
            file_slots[slot].position = 0;
            file_slots[slot].available = 0;
            file_slots[slot].descriptor = descriptor;
            file_slots[slot].mode = mode;
            if (catalogue != -1)
                file_slots[slot].name = ENTRY(catalogue).name;
            else
                file_slots[slot].name = 0;

            /* If the row asks for it and there is room, load the file into
             * extended memory and go on from there. */
            if (catalogue != -1 &&
                (ENTRY(catalogue).flags &
                 (FILE_ENTRY_PRELOAD | FILE_ENTRY_KEEP)) &&
                !(mode & FILE_WRITE)) {
                /* EXACT: one statement. `position` is the size here. */
                ENTRY(catalogue).size = position = file_size(slot);
                if (pool_largest_free(POOL_FILES) >= position) {
                    ENTRY(catalogue).buffer = pool_allocate(position,
                                                            POOL_FILES);
                    file_read(slot, ENTRY(catalogue).buffer, position);
                    file_slots[slot].position = 0;
                    file_dos_close(descriptor);
                    file_slots[slot].descriptor = 0;
                }
            }
        }
    }
    file_activity--;
    return slot;
}

/* [1D19:09D1] Close a file. A copy in memory stays there unless the row
 * has FILE_ENTRY_DISCARD. */
void far file_close(register int handle)
{
    register int catalogue;

    if (!file_validate(handle, ERROR_CLOSE_UNOPENED, 0)) return;
    file_activity++;
    catalogue = file_slots[handle].catalogue_index;
    if (catalogue != -1 && ENTRY(catalogue).buffer) {
        if (ENTRY(catalogue).flags & FILE_ENTRY_DISCARD) {
            memory_release(ENTRY(catalogue).buffer);
            ENTRY(catalogue).buffer = 0;
        }
    } else {
        file_dos_close(file_slots[handle].descriptor);
    }
    file_slots[handle].available = 1;
    file_activity--;
}

/* [1D19:0AA8] The DOS handle behind a handle: 0 for a file in memory, -1
 * for a slot that is not in use.
 *
 * ORIGINAL: a slot that was closed still gives its old DOS handle,
 * unless that is 0. */
int far file_descriptor(int handle)
{
    if (handle >= 0 && handle < FILE_SLOTS &&
        (!file_slots[handle].available || file_slots[handle].descriptor))
        return file_slots[handle].descriptor;
    return -1;
}

/* [1D19:0AF6] Read up to `size` bytes; returns the number read. If the
 * row of the file has a size, reading ends there, so a member of an
 * archive ends where the next one starts.
 *
 * DOS cannot write to extended memory: for a buffer there the bytes go
 * through a block of conventional memory, half of the largest free one
 * and at most TRANSFER_LIMIT bytes.
 *
 * DEFECT: an error of DOS is not recognized; it counts as 65535 bytes
 * read, and the loop goes on.
 *
 * DEFECT: the size of the row is loaded before the index is tested for
 * -1; for a file that is not listed this reads row -1. The value is
 * then not used. original-defects-notes.txt. */
unsigned long far file_read(int handle, void far *buffer, unsigned long size)
{
    int descriptor;
    unsigned long catalogue_size;
    long total;
    long capacity;
    void far *temporary;
    long chunk;
    register int slot = handle; /* EXACT: a copy */
    register int catalogue;

    if (!file_validate(slot, ERROR_READ_UNOPENED, 0)) return 0;
    file_activity++;
    descriptor = file_slots[slot].descriptor;
    catalogue = file_slots[slot].catalogue_index;
    catalogue_size = ENTRY(catalogue).size; /* EXACT: tested twice */
    if (catalogue_size && catalogue != -1 && ENTRY(catalogue).size)
        size = MINIMUM(ENTRY(catalogue).size - file_slots[slot].position,
                       size);
    total = 0;
    if (size) {
        buffer = memory_normalize(buffer);
        if (descriptor) {
            if (pool_contains(buffer)) {
                capacity = (memory_largest_free() >> 1) & 0xFFFFFFF0UL;
                capacity = MINIMUM(capacity, TRANSFER_LIMIT);
                temporary = memory_allocate(capacity, MEMORY_ALIGNED);
                while (size) {
                    chunk = file_dos_read(descriptor, temporary,
                                          MINIMUM(size, capacity));
                    memory_copy(temporary, buffer, chunk);
                    size -= chunk;
                    total = total + chunk; /* EXACT */
                    file_slots[slot].position += chunk;
                    /* EXACT: the cast */
                    if (chunk < (unsigned long)capacity) break;
                    buffer = ADVANCE(buffer, chunk);
                }
                memory_release(temporary);
            } else {
                while (size) {
                    capacity = file_dos_read(descriptor, buffer,
                                             MINIMUM(size, CHUNK_LIMIT));
                    size -= capacity;
                    total += capacity;
                    file_slots[slot].position += capacity;
                    if (capacity < CHUNK_LIMIT) break;
                    buffer = ADVANCE(buffer, capacity);
                    buffer = memory_normalize(buffer);
                }
            }
        } else {
            memory_copy(ADVANCE(ADVANCE(ENTRY(catalogue).buffer,
                                        ENTRY(catalogue).position),
                                file_slots[slot].position),
                        buffer, size);
            total = size;
            file_slots[slot].position += (long)size; /* EXACT */
        }
    }
    file_activity--;
    return total;
}

/* [1D19:0EA6] Write `size` bytes; returns the number written. The size
 * in the row of a listed file grows with it. A file held in memory
 * cannot be written: that is a fatal error. The bytes of a buffer in
 * extended memory go through a block of conventional memory, a quarter
 * of the largest free one and at most TRANSFER_LIMIT bytes.
 *
 * DEFECT: an error of DOS counts as 65535 bytes written, as in
 * file_read. */
long far file_write(int handle, const void far *buffer, long size)
{
    int descriptor;
    long total;
    long capacity;
    void far *temporary;
    long chunk;
    register int slot = handle; /* EXACT: a copy */
    register int catalogue;

    if (!file_validate(slot, ERROR_WRITE_UNOPENED, 0)) return 0;
    descriptor = file_slots[slot].descriptor;
    catalogue = file_slots[slot].catalogue_index;
    if (!descriptor) {
        file_fatal(ERROR_WRITE_RESIDENT, ENTRY(catalogue).name);
        return 0;
    }
    file_activity++;
    total = 0;
    if (pool_contains(buffer)) {
        capacity = (memory_largest_free() >> 2) & 0xFFFFFFF0UL;
        capacity = MINIMUM(capacity, TRANSFER_LIMIT);
        temporary = memory_allocate(capacity, MEMORY_ALIGNED);
        while (size) {
            /* DEFECT: up to CHUNK_LIMIT bytes are copied into a block
             * of at most TRANSFER_LIMIT; file_read uses `capacity`
             * here. original-defects-notes.txt. */
            chunk = MINIMUM(size, CHUNK_LIMIT);
            memory_copy(buffer, temporary, chunk);
            chunk = file_dos_write(descriptor, temporary, chunk);
            size -= chunk;
            total += chunk;
            file_slots[slot].position += chunk;
            if (!chunk) break;
            if (catalogue != -1)
                ENTRY(catalogue).size = MAXIMUM(ENTRY(catalogue).size,
                                                file_slots[slot].position);
            buffer = ADVANCE(buffer, chunk);
        }
        memory_release(temporary);
    } else {
        while (size) {
            capacity = file_dos_write(descriptor, buffer,
                                      MINIMUM(size, CHUNK_LIMIT));
            size -= capacity;
            total += capacity;
            file_slots[slot].position += capacity;
            if (!capacity) break;
            if (catalogue != -1)
                ENTRY(catalogue).size = MAXIMUM(ENTRY(catalogue).size,
                                                file_slots[slot].position);
            buffer = ADVANCE(buffer, capacity);
            buffer = memory_normalize(buffer);
        }
    }
    file_activity--;
    return total;
}

/* [1D19:1211] Move the place of the next read or write; returns the new
 * place, counted from the start of the file (of the member, in an
 * archive).
 *
 *   origin   FILE_SEEK_START, FILE_SEEK_CURRENT or FILE_SEEK_END
 *
 * DEFECT: FILE_SEEK_END has three meanings. For a plain file on disk
 * it is that of DOS. For a member of an archive on disk `position`
 * counts back from the last byte, and 0 is the last byte, not the end
 * behind it. For a file in memory a negative `position` is added with
 * its sign changed, which leads past the end. */
long far file_seek(register int handle, long position, int origin)
{
    int descriptor;
    int catalogue;

    if (!file_validate(handle, ERROR_SEEK_UNOPENED, 0)) return 0;
    file_activity++;
    catalogue = file_slots[handle].catalogue_index;
    descriptor = file_slots[handle].descriptor;
    if (!descriptor) {
        /* in memory */
        switch (origin) {
        case FILE_SEEK_START:
            position = MAXIMUM(0, position);
            file_slots[handle].position = 0;
            break;
        case FILE_SEEK_END:
            position = MINIMUM(0, position);
            position = -position;
            file_slots[handle].position =
                ENTRY(file_slots[handle].catalogue_index).size;
            break;
        case FILE_SEEK_CURRENT: break;
        default: file_fatal(ERROR_SEEK_ORIGIN, file_slots[handle].name); break;
        }
        file_slots[handle].position += position;
    } else {
        if (catalogue != -1 && (ENTRY(catalogue).flags & FILE_ENTRY_PACKED)) {
            /* a member of an archive on disk */
            if (origin == FILE_SEEK_START) {
                file_dos_seek(descriptor, position + ENTRY(catalogue).position,
                              origin);
                file_slots[handle].position = position;
                file_activity--;
                return position;
            }
            if (origin == FILE_SEEK_END) {
                position = MAXIMUM(position, 0);
                /* EXACT: + -1L, not - 1, here and below. */
                position = (long)(ENTRY(catalogue).size + -1L) > position
                               ? position
                               : ENTRY(catalogue).size + -1L;
                file_dos_seek(descriptor,
                              ENTRY(catalogue).position +
                                  ENTRY(catalogue).size + -1L - position,
                              FILE_SEEK_START);
                file_slots[handle].position = ENTRY(catalogue).size + -1L -
                                              position;
                file_activity--;
                return file_slots[handle].position;
            }
        }
        file_slots[handle].position = file_dos_seek(descriptor, position,
                                                    origin);
        if (catalogue != -1)
            /* EXACT: the cast. The position is 0 for a file that was
             * never a member of an archive. */
            file_slots[handle].position -= (long)ENTRY(catalogue).position;
    }
    file_activity--;
    return file_slots[handle].position;
}

/* [1D19:157E] As file_find, but while the file is missing ask the user
 * through file_retry. Returns 0 when the handler gives up, else 1. */
int far file_find_retry(const char far *name)
{
    if (!name) return 0;
    while (!file_find(name)) {
        if (!file_retry(ERROR_FILE_NOT_FOUND, (char far *)name)) return 0;
    }
    return 1;
}

/* [1D19:15BF] Whether a file can be opened: the number of its drive plus
 * one, or 0. For a member of an archive without a loose file the archive
 * is looked for. A file that is not on the current drive is looked for
 * on all drives, from the highest down, if file_search_drives is set.
 *
 * ORIGINAL: a drive on which the search found the file stays the current
 * one; file_open relies on it. */
int far file_find(const char far *name)
{
    int parent;
    int original_drive;
    register int catalogue;
    register int descriptor;
    if (!name) return 0;
    file_found_drive = -1;
    descriptor = file_dos_open(name, O_RDONLY | O_BINARY, S_IREAD);
    if (descriptor != -1) {
        file_dos_close(descriptor);
        return file_getdisk() + 1;
    }
    catalogue = file_catalogue_find(name);
    if (catalogue != -1) {
        parent = ENTRY(catalogue).archive;
        /* EXACT: the second test for -1, and the local `parent`. */
        if (catalogue != -1 && (ENTRY(catalogue).flags & FILE_ENTRY_PACKED))
            return file_find(ENTRY(parent).name);
    }
    if (!file_search_drives) return 0;
    /* EXACT: the block, with a return of its own. */
    {
        original_drive = file_getdisk();
        for (catalogue = file_highest_drive; catalogue != -1; catalogue--) {
            if (drive_is_active(catalogue)) {
                file_setdisk(catalogue);
                descriptor = file_dos_open(name, O_RDONLY | O_BINARY, S_IREAD);
                if (descriptor != -1) {
                    file_dos_close(descriptor);
                    file_found_drive = catalogue + 1;
                    return file_found_drive; /* EXACT */
                }
            }
        }
        setdisk(original_drive);
        return 0;
    }
    return 0;
}

/* [1D19:16DF] The size of an open file, from its row or from DOS. */
unsigned long far file_size(register int handle)
{
    if (file_slots[handle].catalogue_index != -1 &&
        ENTRY(file_slots[handle].catalogue_index).size)
        return ENTRY(file_slots[handle].catalogue_index).size;
    return filelength(file_slots[handle].descriptor);
}

/* [1D19:1764] The disk that a file is on, -1 if it is not listed. For a
 * member of an archive it is that of the archive. A row that is not a
 * member has the number of the disk in its member `archive`;
 * error_display (fileerr.c) asks the user for that disk plus one. */
int far file_archive_drive(const char far *name)
{
    register int catalogue = file_catalogue_find(name);
    if (catalogue != -1) {
        if (ENTRY(catalogue).flags & FILE_ENTRY_PACKED)
            return file_archive_drive(ENTRY(ENTRY(catalogue).archive).name);
        return ENTRY(catalogue).archive;
    }
    return catalogue; /* EXACT: -1 here */
}

/* [1D19:17E1] Turn the search of file_find on other drives on or off;
 * returns the old setting. */
int far file_set_search_drives(int enabled)
{
    int previous = file_search_drives;
    file_search_drives = enabled;
    return previous;
}

/* [1D19:17FD] Returns 0. Nothing in the program calls it. */
long far file_zero_long(void)
{
    return 0;
}

/* [1D19:1808] Delete a file and its copy in memory; 1 if DOS deleted it,
 * else 0. For a member of an archive held in memory that copy is the
 * block of the whole archive, as in file_open. */
int far file_remove(const char far *name)
{
    register int catalogue;
    if (!name) return 0;
    file_activity++;
    catalogue = file_catalogue_find(name);
    if (catalogue != -1 && ENTRY(catalogue).buffer) {
        memory_release(ENTRY(catalogue).buffer);
        ENTRY(catalogue).buffer = 0;
    }
    catalogue = !file_unlink(name);
    file_activity--;
    return catalogue;
}

/* [1D19:18A5] Create a file, or empty the one there is; 1, or 0 if that
 * failed. */
int far file_create(const char far *name)
{
    register int slot;
    if (!name) return 0;
    slot = file_open(name, FILE_WRITE);
    if (slot != -1) {
        file_close(slot);
        return 1;
    }
    return 0;
}

/* [1D19:18DD] Free all slots and, if the configuration allows extended
 * memory, load the files marked for it. A message is printed once, in
 * front of the first of them, if there is room for files in extended
 * memory.
 *
 * ORIGINAL: the result of file_open is not tested here, in file_release
 * and in file_force_preload; -1 would be a fatal error in file_close. */
void far file_initialize(void)
{
    FileEntry far *entry;
    int previous;
    register int slot;
    register int displayed = 0;
    for (slot = 0; slot < FILE_SLOTS; slot++)
        file_slots[slot].available = 1;
    if (game_config.extended) {
        for (entry = file_catalogue; entry->name && *entry->name; entry++) {
            if (entry->flags & FILE_ENTRY_PRELOAD) {
                if ((long)pool_largest_free(POOL_FILES) > 0 && !displayed) {
                    /* v1.07: the message is printed in the language of the
                     * configuration; file_preload_text (messages.c) has no
                     * reader any more. */
                    switch (game_config.language) {
                    default:
                    case 0:
                        printf("Taking advantage of extended memory.\r\n"
                               "Please wait...\r\n");
                        break;
                    case 1:
                        printf("Utilisation m\202moire \202tendue.\r\n"
                               "Veuillez patienter...\r\n");
                        break;
                    case 2:
                        printf("Erweiterter Speicher wird genutzt.\r\n"
                               "Bitte warten...\r\n");
                        break;
                    }
                    displayed = 1;
                }
                previous = entry->flags;
                entry->flags |= FILE_ENTRY_KEEP;
                entry->flags &= ~FILE_ENTRY_DISCARD;
                file_close(file_open(entry->name, FILE_READ));
                entry->flags &= ~(FILE_ENTRY_KEEP | FILE_ENTRY_DISCARD);
                entry->flags |= previous &
                                (FILE_ENTRY_KEEP | FILE_ENTRY_DISCARD);
            }
        }
    }
}

/* [1D19:19BE] Drop the copy of a file in memory; 0 if the file is not
 * listed, else 1. Nothing in the program calls it. */
int far file_release(const char far *name)
{
    int previous;
    register int catalogue;
    /* EXACT: assigned inside the test */
    if ((catalogue = file_catalogue_find(name)) == -1) return 0;
    if (!ENTRY(catalogue).buffer) return 1;
    previous = ENTRY(catalogue).flags;
    ENTRY(catalogue).flags &= ~FILE_ENTRY_KEEP;
    ENTRY(catalogue).flags |= FILE_ENTRY_DISCARD;
    file_close(file_open(name, FILE_READ));
    ENTRY(catalogue).flags = previous;
    return 1;
}

/* [1D19:1A71] Does nothing. game_cleanup (shutdown.c) calls it when the
 * file system was started. */
void far file_noop(void)
{
}

/* [1D19:1A76] End the program with `error` unless `handle` is that of an
 * open file. Returns 1. */
int far file_validate(register int handle, register int error,
                      const char far *context)
{
    if (handle < 0 || handle >= FILE_SLOTS) file_fatal(error, context);
    if (file_slots[handle].available) file_fatal(error, context);
    return 1;
}

/* [1D19:1AC4] The row of a name in the catalogue, -1 if it is not
 * listed. Upper and lower case are the same. */
int far file_catalogue_find(const char far *name)
{
    char far *entry_name;
    register int i;
    for (i = 0;; ++i) {
        entry_name = ENTRY(i).name;
        /* EXACT: two tests */
        if (!entry_name) break;
        if (!*entry_name) break;
        if (!stricmp(entry_name, name)) return i;
    }
    return -1;
}

/* [1D19:1B2B] Report an error that the user may be able to repair;
 * returns the answer of the handler, 0 to give up. The handler gets the
 * name without its path.
 *
 * ORIGINAL: the name is changed to upper case in the string of the
 * caller, and strupr is called with a null pointer if there is none. */
int far file_retry(int error, char far *name)
{
    char far *base = 0;
    if (name) {
        base = strrchr(name, '\\');
        if (base)
            ++base;
        else
            base = name;
    }
    strupr(base);
    return file_error_handler(error, base);
}

/* [1D19:1B97] Report an error and end the program. */
void far file_fatal(int error, const char far *context)
{
    file_error_handler(error, context);
    game_cleanup();
    exit(5);
}

/* [1D19:1BBB] Load a listed file into extended memory now, if there is
 * room; 0 if it is not listed, else 1. Nothing in the program calls
 * it. */
int far file_force_preload(const char far *name)
{
    int flags;
    int handle;
    register int catalogue;
    catalogue = file_catalogue_find(name);
    if (catalogue == -1) return 0;
    flags = ENTRY(catalogue).flags;
    ENTRY(catalogue).flags |= FILE_ENTRY_KEEP;
    ENTRY(catalogue).flags &= ~FILE_ENTRY_DISCARD;
    handle = file_open(name, FILE_READ); /* EXACT: the local */
    file_close(handle);
    ENTRY(catalogue).flags = flags;
    return 1;
}

/* [1D19:1C54] Set the size of an open file on disk; 1, or 0 if that
 * failed. Nothing in the program calls it.
 *
 * ORIGINAL: for a file in memory it is asked for DOS handle 0. */
int far file_resize(int handle, long size)
{
    register int file = handle; /* EXACT: a copy */
    register int descriptor;
    if (file_validate(file, ERROR_WRITE_UNOPENED, 0)) {
        descriptor = file_descriptor(file);
        if (descriptor != -1) return chsize(descriptor, size) != -1;
    }
    return 0;
}
