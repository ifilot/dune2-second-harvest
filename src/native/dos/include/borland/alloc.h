/* <alloc.h>: the far heap. In the large model heapinfo is farheapinfo
 * and malloc and free work on the far heap. */
#ifndef DOS_LOWER_ALLOC_H
#define DOS_LOWER_ALLOC_H
#include "_lower.h"

#define _HEAPEMPTY   1
#define _HEAPOK      2
#define _FREEENTRY   3
#define _USEDENTRY   4
#define _HEAPEND     5
#define _HEAPCORRUPT -1

struct farheapinfo {
    void huge *ptr;
    unsigned long size;
    int in_use;
};
#define heapinfo farheapinfo

void free(void far *block);
void far *malloc(size_t size);
int heapcheck(void);
int heapwalk(struct farheapinfo far *hi);
unsigned long farcoreleft(void);
void farfree(void far *block);
void far *farmalloc(unsigned long nbytes);
void far *farrealloc(void far *oldblock, unsigned long nbytes);
int farheapcheck(void);
int farheapwalk(struct farheapinfo *hi);

#endif
