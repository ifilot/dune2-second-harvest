/* Files, archives, packed formats, disk errors.
 * One section a source file: its routines, then its shared variables.
 * Include it as dune2.h says. */
#ifndef DUNE2_E_FILES_H
#define DUNE2_E_FILES_H

/* file.c: files, .PAK members, copies in extended memory */
int far file_find(const char far *name);
int far file_getdisk(void);
int far file_setdisk(int drive);
int far file_dos_close(int descriptor);
int far file_unlink(const char far *name);
long far file_dos_seek(int descriptor, long position, int origin);
unsigned far file_dos_read(int descriptor, void far *buffer, unsigned count);
unsigned far file_dos_write(int descriptor, const void far *buffer,
    unsigned count);
int far file_dos_open(const char far *name, int flags, int permissions);
int far file_available_slots(void);
unsigned long far file_preload_size(unsigned long limit);
int far file_open(const char far *name, int mode);
void far file_close(int handle);
int far file_descriptor(int handle);
unsigned long far file_read(int handle, void far *buffer, unsigned long size);
long far file_write(int handle, const void far *buffer, long size);
long far file_seek(int handle, long position, int origin);
int far file_find_retry(const char far *name);
unsigned long far file_size(int handle);
int far file_archive_drive(const char far *name);
int far file_set_search_drives(int enabled);
long far file_zero_long(void);
int far file_remove(const char far *name);
int far file_create(const char far *name);
void far file_initialize(void);
int far file_release(const char far *name);
void far file_noop(void);
int far file_validate(int handle, int error, const char far *context);
int far file_catalogue_find(const char far *name);
int far file_retry(int error, char far *name);
void far file_fatal(int error, const char far *context);
int far file_force_preload(const char far *name);
int far file_resize(int handle, long size);
extern FileSlot far file_slots[];
extern char file_search_drives;
extern int file_found_drive;
extern char file_activity;
extern char file_current_drive;
extern char file_highest_drive;

/* resfile.c: whole files, packed files */
unsigned long far resource_read_file(const char far *name, void far *buffer,
    unsigned long size);
long far resource_write_file(const char far *name, const void far *buffer,
    long size);
char far *far resource_load(const char far *name, unsigned mode);
unsigned long far resource_load_packed(const char far *name, unsigned index,
    unsigned destination_index, void far *optional);
unsigned long far resource_unpack(const void far *packed, void far *output);
void far resource_noop(void);

/* decode.asm: decoders of the packed formats */
unsigned far resource_decode4(void far *, void far *, unsigned);
unsigned far resource_decode3(unsigned, unsigned);

/* utility.c: whole-file helpers, number parsing, steps */
int far interpolate_step(int far *values, const int far *target, int count);
long far number_parse(char far *text, int base);
int far whole_file_error(void);
long far whole_file_size(const char far *name);
void far *far whole_file_load(const char far *name, void far *buffer);
void far *far whole_file_load_aligned(const char far *name);
int far whole_file_save(const char far *name, const void far *buffer,
    unsigned long size);
int far whole_file_append(const char far *name, const void far *buffer,
    unsigned long size);
extern int whole_file_error_state;
extern int interpolate_needs_setup;
extern char number_digits[];
extern int far *interpolate_errors;
extern int far *interpolate_deltas;
extern int far *interpolate_directions;
extern int interpolate_maximum;
extern int interpolate_remaining;

/* config.c: reads and writes the configuration file DUNE.CFG */
int far config_write(const char far *name, Config far *config);
int far config_read(const char far *name, Config far *config);
void far config_encode(unsigned char far *config);
int far config_decode(unsigned char far *config);

/* fileerr.c: file error window */
int far error_handler(int kind, const char far *filename);
int far error_display(int kind, const char far *filename);
int far error_open_failure(int kind, const char far *filename);
int far error_io_failure(int kind, const char far *filename);
extern char far *error_text_cr_space;
extern char far *error_text_crlf;
extern void far *error_backing;
extern int error_drive;

/* diskerr.c: critical error handler */
int far disk_error_handler(int error, int ax, int bp, int si);
void far disk_error_install(void);

/* dosdrive.asm: drive services of DOS */
void far drive_initialize(void);
int far drive_is_active(int drive);

#endif
