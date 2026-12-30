/* Memory, extended memory, far pointers, the overlay manager.
 * One section a source file: its routines, then its shared variables.
 * Include it as dune2.h says. */
#ifndef DUNE2_E_MEMORY_H
#define DUNE2_E_MEMORY_H

/* memory.c: memory manager */
void far *far memory_allocate(unsigned long size, int mode);
void far memory_release(void far *buffer);
void far *far memory_reallocate(void far *buffer, unsigned long size);
long far memory_largest_free(void);
unsigned long far memory_total_free(void);
extern unsigned long memory_low_water;
extern unsigned long memory_peak_used;
extern unsigned long memory_initial_capacity;

/* memfail.c: what happens when memory is exhausted */
int far memory_failure_exit(void);
int far memory_alloc_failure_exit(void);

/* xmspool.c: pool in extended memory */
unsigned long far pool_detect(void);
int far pool_initialize(unsigned long requested);
unsigned long far pool_largest_free(int index);
unsigned long far pool_total_free(int index);
int far pool_a20_enable(void);
void far pool_a20_disable(void);
void far *far pool_allocate(unsigned long size, int index);
void far pool_release(void far *pointer);
void far pool_shutdown(void);
unsigned far pool_handle_of(const void far *p);
unsigned long far pool_address(const void far *p);
unsigned long far pool_block_size(const void far *p);
int far pool_contains(const void far *p);
int far pool_copy_to(const void far *source, void far *destination,
    unsigned long size);
int far pool_copy_from(const void far *source, void far *destination,
    unsigned long size);
int far pool_copy_between(const void far *source, void far *destination,
    unsigned long size);
void far *far pool_far_pointer_add(void far *p, long offset);
void far *far pool_pointer_make(int index, unsigned long address);
int far pool_index(const void far *pointer);
unsigned long far pool_free_space(int index, int total);
void far pool_error_report(int error);
extern int pool_a20_enabled;
extern unsigned long xms_entry;
extern unsigned xms_umb_address;
extern unsigned xms_umb_paragraphs;
extern char pool_error_message[];
extern char pool_error_format[];
extern unsigned pool_handle;
extern unsigned long pool_capacity;
extern unsigned char pool_handle_info[4];

/* xms.asm: calls of the XMS driver */
void far *far xms_driver_find(void);
unsigned far xms_free_query(int);
unsigned far xms_allocate(unsigned);
int far xms_move(void);
int far xms_release(unsigned);
int far xms_hma_request(void);
int far xms_hma_release(void);
int far xms_a20_global_enable(void);
int far xms_a20_global_disable(void);
int far xms_a20_query(void);

/* memxfer.asm: far block copy, pointer normalizing */
void far memory_copy(void far *, void far *, unsigned long);
void far *far memory_normalize(void far *block);

/* farptr.asm: far pointer library */
void far *far pointer_add(void far *pointer, unsigned long displacement);

/* swap.asm: byte and word swaps */
unsigned long far long_swap_bytes(unsigned long value);
unsigned far word_swap_bytes(unsigned value);

/* ovrint.c: interrupt handler of the overlay manager */
void far interrupt overlay_interrupt(void);

/* the overlay manager of Borland; no source file of this tree */
extern int far _OvrDosHandle;

#endif
