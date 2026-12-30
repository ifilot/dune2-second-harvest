/* The file calls of Borland's library on host files.  A DOS name is matched
 * without regard to case under one of two roots, which stand for C:\. */
#ifndef _DEFAULT_SOURCE
#define _DEFAULT_SOURCE         /* ftruncate, with -std=c17 */
#endif
#include "dos_rtl.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#ifndef O_BINARY
#define O_BINARY 0
#endif
#ifdef _WIN32
#include <io.h>                 /* _chsize */
#define ftruncate _chsize
#endif

int16_t dos_errno;

static char data_root[512] = ".";
static char saved_root[512] = ".";

void dos_rtl_set_directories(const char *data, const char *saved)
{
    snprintf(data_root, sizeof data_root, "%s", data ? data : ".");
    snprintf(saved_root, sizeof saved_root, "%s", saved ? saved : data_root);
}

static const struct dos_data_file *data_files;
static int data_file_count;

void dos_rtl_set_files(const struct dos_data_file *files, int count)
{
    data_files = files;
    data_file_count = count;
}

/* The handles of DOS: 0..4 are the standard ones, a process has 20. */
#define FIRST_HANDLE 5
#define HANDLES 20

static struct {
    int used, host, flags;
    const struct dos_data_file *file; /* in memory; host is not used then */
    uint32_t at;
} table[HANDLES];

static int16_t fail(int code)
{
    dos_errno = (int16_t)code;
    return -1;
}

static int16_t host_failure(void)
{
    switch (errno) {
    case ENOENT:
    case ENOTDIR: return fail(DOS_ENOENT);
    case EMFILE:
    case ENFILE: return fail(DOS_EMFILE);
    case EEXIST: return fail(DOS_EEXIST);
    case EBADF: return fail(DOS_EBADF);
    case EINVAL: return fail(DOS_EINVACC);
    default: return fail(DOS_EACCES);
    }
}

static int same_name(const char *a, const char *b)
{
    while (*a && dos_toupper((unsigned char)*a) == dos_toupper((unsigned char)*b))
        a++, b++;
    return !*a && !*b;
}

/* The path under `root` of a DOS name, each part spelled as on the host.
 * Returns 1 if the file exists, 0 if only its folder does (path then ends in
 * the name in upper case), -1 if a folder is missing. */
static int resolve(const char *root, const char *name, char *path, size_t size)
{
    size_t length;
    const char *p = name;

    if (p[0] && p[1] == ':') p += 2;
    if (snprintf(path, size, "%s", root) >= (int)size) return -1;
    length = strlen(path);
    while (*p == '\\' || *p == '/') p++;
    while (*p) {
        char part[256], found[256];
        size_t n = 0;
        DIR *folder;
        struct dirent *entry;
        int have = 0;

        while (*p && *p != '\\' && *p != '/') {
            if (n + 1 >= sizeof part) return -1;
            part[n++] = *p++;
        }
        part[n] = 0;
        while (*p == '\\' || *p == '/') p++;
        if (!strcmp(part, ".")) continue;
        if (!strcmp(part, "..")) return -1;     /* stays inside the root */
        folder = opendir(path);
        if (!folder) return -1;
        while ((entry = readdir(folder)) != 0)
            if (same_name(entry->d_name, part)) {
                /* several spellings: the exact one, else the first by name,
                 * so that the choice does not depend on the folder's order */
                if (!have || !strcmp(entry->d_name, part) ||
                    (strcmp(found, part) && strcmp(entry->d_name, found) < 0))
                    snprintf(found, sizeof found, "%s", entry->d_name);
                have = 1;
            }
        closedir(folder);
        if (!have) {
            if (*p) return -1;
            for (n = 0; part[n]; n++)
                found[n] = (char)dos_toupper((unsigned char)part[n]);
            found[n] = 0;
        }
        if (snprintf(path + length, size - length, "/%s", found) >=
            (int)(size - length))
            return -1;
        length = strlen(path);
        if (!have) return 0;
    }
    return 1;
}

/* A file in memory by its DOS name; they have no folders. */
static const struct dos_data_file *memory_file(const char *name)
{
    int i;
    if (name[0] && name[1] == ':') name += 2;
    while (*name == '\\' || *name == '/') name++;
    for (i = 0; i < data_file_count; i++)
        if (same_name(data_files[i].name, name)) return data_files + i;
    return 0;
}

/* resolve() in the data folder, or the files in memory: path is then the
 * name behind a slash. */
static int resolve_data(const char *name, char *path, size_t size)
{
    const struct dos_data_file *file;
    if (!data_files) return resolve(data_root, name, path, size);
    file = memory_file(name);
    if (!file) return -1;
    return snprintf(path, size, "/%s", file->name) < (int)size ? 1 : -1;
}

int16_t dos_rtl_find_file(const char *name, char *path, uint32_t size)
{
    if (!name || !*name) return 0;
    if (resolve(saved_root, name, path, size) == 1) return 1;
    return !data_files && resolve(data_root, name, path, size) == 1;
}

static int copy_file(const char *from, const char *to)
{
    char block[4096];
    size_t n;
    int bad;
    FILE *in = fopen(from, "rb"), *out;
    if (!in) return 0;
    out = fopen(to, "wb");
    if (!out) {
        fclose(in);
        return 0;
    }
    while ((n = fread(block, 1, sizeof block, in)) != 0)
        if (fwrite(block, 1, n, out) != n) break;
    bad = ferror(in) || ferror(out);
    fclose(in);
    return (fclose(out) == 0) && !bad;
}

static int copy_data(const char *name, const char *from, const char *to)
{
    const struct dos_data_file *file = data_files ? memory_file(name) : 0;
    FILE *out;
    int good;
    if (!data_files) return copy_file(from, to);
    out = file ? fopen(to, "wb") : 0;
    if (!out) return 0;
    good = fwrite(file->data, 1, file->size, out) == file->size;
    return (fclose(out) == 0) && good;
}

int16_t dos_open(const char *name, int16_t mode, ...)
{
    char path[1024], data_path[1024];
    uint16_t flags = (uint16_t)mode;
    int writing = (flags & (DOS_O_WRONLY | DOS_O_RDWR | DOS_O_CREAT |
                            DOS_O_TRUNC)) != 0;
    int in_saved, in_data, slot, host, host_flags;
    struct stat status;

    if (!name || !*name) return fail(DOS_ENOENT);
    for (slot = FIRST_HANDLE; slot < HANDLES && table[slot].used; slot++) {
    }
    if (slot == HANDLES) return fail(DOS_EMFILE);
    if (!(flags & DOS_O_BINARY))
        dos_rtl_logf("open %s without O_BINARY: no text translation", name);

    in_saved = resolve(saved_root, name, path, sizeof path);
    in_data = resolve_data(name, data_path, sizeof data_path);
    if (in_saved != 1 && in_data == 1) {
        if (!writing)
            strcpy(path, data_path);
        else if (in_saved == 0) {
            /* the file of the data folder, under its own spelling */
            char *mine = strrchr(path, '/'), *theirs = strrchr(data_path, '/');
            if (mine && theirs &&
                strlen(theirs) < sizeof path - (size_t)(mine - path))
                strcpy(mine, theirs);
        }
    }
    if (in_saved != 1 && in_data != 1) {
        if (!(flags & DOS_O_CREAT) || in_saved < 0) return fail(DOS_ENOENT);
    } else if ((flags & (DOS_O_CREAT | DOS_O_EXCL)) ==
               (DOS_O_CREAT | DOS_O_EXCL))
        return fail(DOS_EEXIST);
    if (writing && in_saved != 1 && in_data == 1) {
        if (in_saved < 0) return fail(DOS_EACCES);
        if (!(flags & DOS_O_TRUNC) && !copy_data(name, data_path, path))
            return fail(DOS_EACCES);
        flags |= DOS_O_CREAT;
    }
    if (data_files && !writing && in_saved != 1) {
        table[slot].used = 1;
        table[slot].file = memory_file(name);
        table[slot].at = 0;
        table[slot].flags = flags;
        return (int16_t)slot;
    }
    if (stat(path, &status) == 0 && S_ISDIR(status.st_mode))
        return fail(DOS_EACCES);

    host_flags = O_BINARY;
    host_flags |= (flags & DOS_O_RDWR) ? O_RDWR
                  : (flags & DOS_O_WRONLY) ? O_WRONLY : O_RDONLY;
    if ((flags & DOS_O_TRUNC) && host_flags == (O_BINARY | O_RDONLY))
        host_flags = O_BINARY | O_RDWR;
    if (flags & DOS_O_CREAT) host_flags |= O_CREAT;
    if (flags & DOS_O_TRUNC) host_flags |= O_TRUNC;
    host = open(path, host_flags, 0666);
    if (host < 0) return host_failure();
    table[slot].used = 1;
    table[slot].file = 0;
    table[slot].host = host;
    table[slot].flags = (uint16_t)mode;
    return (int16_t)slot;
}

static int good(int handle)
{
    return handle >= FIRST_HANDLE && handle < HANDLES && table[handle].used;
}

int16_t dos_close(int16_t handle)
{
    if (!good(handle)) return fail(DOS_EBADF);
    table[handle].used = 0;
    if (table[handle].file) return 0;
    if (close(table[handle].host)) return host_failure();
    return 0;
}

void dos_rtl_close_all(void)
{
    int handle;
    for (handle = FIRST_HANDLE; handle < HANDLES; handle++)
        if (table[handle].used) dos_close((int16_t)handle);
}

int16_t dos_read(int16_t handle, void *buffer, uint16_t count)
{
    int n;
    if (count == 0 || count == 0xffff) return 0;
#ifdef RTL_FAULT_FILE
    if (count > 1) count--;
#endif
    if (!good(handle)) return fail(DOS_EBADF);
    if (table[handle].flags & DOS_O_WRONLY) return fail(DOS_EACCES);
    if (table[handle].file) {
        const struct dos_data_file *file = table[handle].file;
        uint32_t at = table[handle].at;
        uint32_t left = at < file->size ? file->size - at : 0;
        if (count > left) count = (uint16_t)left;
        if (count) memcpy(buffer, file->data + at, count);
        table[handle].at = at + count;
        return (int16_t)count;
    }
    n = (int)read(table[handle].host, buffer, count);
    if (n < 0) return host_failure();
    return (int16_t)n;
}

int16_t dos_write(int16_t handle, const void *buffer, uint16_t count)
{
    int n;
    if (count == 0 || count == 0xffff) return 0;
    if (!good(handle)) return fail(DOS_EBADF);
    if (!(table[handle].flags & (DOS_O_WRONLY | DOS_O_RDWR)))
        return fail(DOS_EACCES);
    if (table[handle].flags & DOS_O_APPEND)
        if (lseek(table[handle].host, 0, SEEK_END) < 0)
            return host_failure();
    n = (int)write(table[handle].host, buffer, count);
    if (n < 0) return host_failure();
    return (int16_t)n;
}

/* A position in front of the file: DOSBox, the machine the port is compared
 * with, goes to the end instead (real DOS keeps the negative position). */
int32_t dos_lseek(int16_t handle, int32_t position, int16_t origin)
{
    long long target;
    off_t here, end;
    int host;

    if (!good(handle) || origin < 0 || origin > 2) return fail(DOS_EBADF);
    host = table[handle].host;
    if (table[handle].file) {
        here = (off_t)table[handle].at;
        end = (off_t)table[handle].file->size;
    } else {
        here = lseek(host, 0, SEEK_CUR);
        end = lseek(host, 0, SEEK_END);
    }
    if (here < 0 || end < 0) return host_failure();
    target = (long long)position +
             (origin == 0 ? 0 : origin == 1 ? (long long)here
                                            : (long long)end);
    if (target < 0) target = end;
    if (table[handle].file)
        table[handle].at = (uint32_t)target;
    else if (lseek(host, (off_t)target, SEEK_SET) < 0) return host_failure();
    return (int32_t)target;
}

int32_t dos_filelength(int16_t handle)
{
    struct stat status;
    if (!good(handle)) return fail(DOS_EBADF);
    if (table[handle].file) return (int32_t)table[handle].file->size;
    if (fstat(table[handle].host, &status)) return host_failure();
    return (int32_t)status.st_size;
}

/* The position stays where it was. */
int16_t dos_chsize(int16_t handle, int32_t size)
{
    if (!good(handle)) return fail(DOS_EBADF);
    if (!(table[handle].flags & (DOS_O_WRONLY | DOS_O_RDWR)) || size < 0)
        return fail(DOS_EACCES);
    if (ftruncate(table[handle].host, size)) return host_failure();
    return 0;
}

/* Only files of the saved folder are deleted; a data file is never
 * touched.  Where the two folders differ, a deleted file that the data
 * folder also has is seen again. */
int16_t dos_unlink(const char *name)
{
    char path[1024];
    if (!name || !*name) return fail(DOS_ENOENT);
    if (resolve(saved_root, name, path, sizeof path) != 1) {
        if (resolve_data(name, path, sizeof path) == 1)
            return fail(DOS_EACCES);
        return fail(DOS_ENOENT);
    }
    if (unlink(path)) return host_failure();
    return 0;
}

int16_t dos_getdisk(void)
{
    return DOS_CURRENT_DRIVE;
}

int16_t dos_setdisk(int16_t drive)
{
    (void)drive;                /* there is one drive */
    return DOS_DRIVE_COUNT;
}

int16_t dos_drive_map(uint8_t drive)
{
    return drive == DOS_CURRENT_DRIVE + 1 ? 0 : -1;
}

char *dos_getcwd(char *buffer, int16_t size)
{
    if (!buffer || size < 4) {
        dos_errno = DOS_ERANGE;
        return 0;
    }
    memcpy(buffer, "C:\\", 4);
    return buffer;
}

/* 1,048,576,000 bytes free: the program multiplies the three figures. */
void dos_getdfree(uint8_t drive, struct dos_dfree *out)
{
    (void)drive;
    out->df_avail = 32000;
    out->df_total = 32000;
    out->df_bsec = 512;
    out->df_sclus = 64;
}

static void part(char *to, const char *from, size_t length, size_t limit)
{
    if (!to) return;
    if (length > limit) length = limit;
    memcpy(to, from, length);
    to[length] = 0;
}

/* The flags: 1 wildcards, 2 extension, 4 name, 8 folder, 16 drive. */
int16_t dos_fnsplit(const char *path, char *drive, char *dir, char *name,
                    char *extension)
{
    const char *start, *base, *dot, *end, *p;
    int flags = 0;

    while (*path == ' ') path++;
    start = path;
    if (path[0] && path[1] == ':') {
        flags |= 16;
        path += 2;
    }
    part(drive, start, (size_t)(path - start), 2);

    base = path;
    for (p = path; *p; p++)
        if (*p == '\\' || *p == '/') base = p + 1;
    end = p;
    if (!strcmp(base, ".") || !strcmp(base, "..")) base = end;
    if (base != path) flags |= 8;
    part(dir, path, (size_t)(base - path), 65);

    dot = end;
    for (p = base; p < end; p++)
        if (*p == '.') dot = p;
    for (p = base; p < end; p++)
        if (*p == '*' || *p == '?') flags |= 1;
    if (dot != base) flags |= 4;
    if (dot != end) flags |= 2;
    part(name, base, (size_t)(dot - base), 8);
    part(extension, dot, (size_t)(end - dot), 4);
    return (int16_t)flags;
}
