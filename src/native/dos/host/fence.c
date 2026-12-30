/* The marks around the data of an engine, for embed.c. Compiled twice, with
 * -DFENCE=begin and -DFENCE=end (../engines.cmake). */
#include <stdalign.h>
#define PASTE(a, b) a##b
#define NAME(a, b) PASTE(a, b)
alignas(64) char NAME(host_data_, FENCE)[64] = {1};
alignas(64) char NAME(host_bss_, FENCE)[64];
