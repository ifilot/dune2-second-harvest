/* The files of scenarios and saved games.
 * One section a source file: its routines, then its shared variables.
 * Include it as dune2.h says. */
#ifndef DUNE2_G_SAVES_H
#define DUNE2_G_SAVES_H

/* scenload.c: scenario loader (SCEN*.INI) */
int far scenario_load(int mission, int owner);

/* scensave.c: scenario writer (SCEN*.INI) */
void far scenario_save(int mission, int owner);

/* ini.c: reader and writers of INI text */
int far ini_number(char far *section, char far *key, int fallback,
    char far *source);
char far *far ini_get(char far *section, char far *key, char far *fallback,
    char far *out, int size, char far *source);
int far ini_write_number(char far *section, char far *key, int value,
    char far *source);
int far ini_write_string(char far *section, char far *key, char far *value,
    char far *source);
int far ini_line(char far *far *source, char far *out, int size);
void far ini_trim(char far *text);

/* loadgame.c: readers of the chunks of a saved game */
int far load_info(unsigned char far *input, unsigned left);
void far load_map(unsigned char far *input, unsigned left);
void far load_houses(unsigned char far *input, unsigned left);
void far load_units(unsigned char far *input, unsigned left);
void far load_structures(unsigned char far *input, unsigned left);
void far load_teams(unsigned char far *input, unsigned left);
int far load_word(unsigned char far *far *source, unsigned far *left);
unsigned long far load_long(unsigned char far *far *source,
    unsigned far *left);
char far load_byte(unsigned char far *far *source, unsigned far *left);
void far load_pc(Script far *state, ScriptImage far *script);
void far load_block(unsigned char far *far *source, unsigned far *left,
    void far *dest, int count);

/* savegame.c: writers of the chunks of a saved game */
unsigned far save_info(unsigned char far *output);
unsigned far save_map(unsigned char far *output);
unsigned far save_houses(unsigned char far *output);
unsigned far save_units(unsigned char far *output);
unsigned far save_structures(unsigned char far *output);
unsigned far save_teams(unsigned char far *output);
void far save_long(unsigned char far *far *dest, unsigned far *used,
    unsigned long value);
void far save_word(unsigned char far *far *dest, unsigned far *used,
    int value);
void far save_byte(unsigned char far *far *dest, unsigned far *used,
    int value);
void far save_block(unsigned char far *far *dest, unsigned far *used,
    const void far *source, unsigned count);
void far save_pc(Script far *script);

/* iff.c: chunks of IFF FORM files */
int far chunk_open(const char far *name);
void far chunk_close(int handle);
unsigned long far chunk_length(int handle, unsigned long tag);
unsigned long far chunk_read(int handle, unsigned long tag,
    void far *destination, unsigned long size);
void far chunk_write(int handle, unsigned long tag, const void far *source,
    unsigned long size);

#endif
