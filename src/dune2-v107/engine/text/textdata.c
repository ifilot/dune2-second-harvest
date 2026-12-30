/* The two tables of the text codec, which packs a pair of letters into
 * one byte (textcode.c; window.c expands such text too).
 *
 * Data only, directory row 75, DS:6598..6627. The names are assigned. */
#include "dune2.h"
#include "e_text.h"

/* [DS:6598] The 16 first letters that a pair can have. */
/* clang-format off */
unsigned char text_first[16] = {
    ' ',  'e',  't',  'a',  'i',  'n',  'o',  's',
    'r',  'l',  'h',  'c',  'd',  'u',  'p',  'm'
};
/* clang-format on */

/* [DS:65A8] The eight followers of each first letter, one line for each
 * letter of text_first. */
/* clang-format off */
unsigned char text_second[128] = {
    't',  'a',  's',  'i',  'o',  ' ',  'w',  'b',  /* ' ' */
    ' ',  'r',  'n',  's',  'd',  'a',  'l',  'm',  /* 'e' */
    'h',  ' ',  'i',  'e',  'o',  'r',  'a',  's',  /* 't' */
    'n',  'r',  't',  'l',  'c',  ' ',  's',  'y',  /* 'a' */
    'n',  's',  't',  'c',  'l',  'o',  'e',  'r',  /* 'i' */
    ' ',  'd',  't',  'g',  'e',  's',  'i',  'o',  /* 'n' */
    'n',  'r',  ' ',  'u',  'f',  'm',  's',  'w',  /* 'o' */
    ' ',  't',  'e',  'p',  '.',  'i',  'c',  'a',  /* 's' */
    'e',  ' ',  'o',  'i',  'a',  'd',  'u',  'r',  /* 'r' */
    ' ',  'l',  'a',  'e',  'i',  'y',  'o',  'd',  /* 'l' */
    'e',  'i',  'a',  ' ',  'o',  't',  'r',  'u',  /* 'h' */
    'e',  't',  'o',  'a',  'k',  'h',  'l',  'r',  /* 'c' */
    ' ',  'e',  'i',  'u',  ',',  '.',  'o',  'a',  /* 'd' */
    'n',  's',  'r',  'c',  't',  'l',  'a',  'i',  /* 'u' */
    'l',  'e',  'o',  'i',  'r',  'a',  't',  'p',  /* 'p' */
    'e',  'a',  'o',  'i',  'p',  ' ',  'b',  'm'   /* 'm' */
};
/* clang-format on */
