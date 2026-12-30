/* Shared part of the shim headers that tools/dune2_port_lower.py puts in
 * place of Borland C++ 3.1's own (BC/INCLUDE) when it reads a file of
 * src/dune2. They are written in the Borland dialect and declare, with
 * Borland's prototypes for the large model, only what the program uses.
 * The tool emits every function and variable declared here with the
 * prefix dos_ and the types in their host form (size_t is uint16_t).
 * These files are input of the tool only: no host compiler reads them. */
#ifndef DOS_LOWER_SHIM_H
#define DOS_LOWER_SHIM_H

typedef unsigned size_t;

/* Large model: NULL is a long zero (_NULL.H). */
#ifndef NULL
#define NULL 0L
#endif

#endif
