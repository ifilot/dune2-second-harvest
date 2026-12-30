/* Extended memory on the host.
 *
 * xms.c always holds the routines of xms.asm, as on a machine without an XMS
 * driver. Compiled with -DDOS_HOST_POOL it also holds the pool of xmspool.c
 * on a buffer of the host; then the translated xmspool.c is left out. */
#ifndef DUNE2_PORT_XMS_H
#define DUNE2_PORT_XMS_H

#include <stdint.h>

#include "../../dos.h"          /* file_preload_size */

/* xms.asm */
void *xms_driver_find(void);
uint16_t xms_version(void);
uint16_t xms_free_query(int16_t total);
uint16_t xms_allocate(uint16_t kilobytes);
int16_t xms_move(void);
int16_t xms_release(uint16_t handle);
int16_t xms_hma_request(void);
int16_t xms_hma_release(void);
int16_t xms_a20_global_enable(void);
int16_t xms_a20_global_disable(void);
int16_t xms_a20_local_enable(void);
int16_t xms_a20_local_disable(void);
int16_t xms_a20_query(void);
uint32_t xms_lock(uint16_t handle);
int16_t xms_unlock(uint16_t handle);
int16_t xms_handle_info(uint16_t handle);
int16_t xms_resize(uint16_t kilobytes, uint16_t handle);
int16_t xms_umb_request(uint16_t paragraphs);
int16_t xms_umb_release(uint16_t segment);

/* Defined by xmspool.c (with DOS_HOST_POOL: by xms.c). */
extern uint32_t xms_entry;
extern uint16_t xms_umb_address, xms_umb_paragraphs;
extern uint8_t pool_handle_info[4];
void pool_error_report(int16_t error);

/* ---- The rest is in xms.c with DOS_HOST_POOL only. ---- */

/* What the driver would report free, in KB; 0 is a machine without XMS. */
extern uint16_t dos_pool_kilobytes;
/* The buffer that the pool lives in: the block of the driver. */
extern uint8_t *dos_pool_memory;

/* xmspool.c */
uint32_t pool_detect(void);
int16_t pool_initialize(uint32_t requested);
uint32_t pool_largest_free(int16_t index);
uint32_t pool_total_free(int16_t index);
int16_t pool_a20_enable(void);
void pool_a20_disable(void);
void *pool_allocate(uint32_t size, int16_t index);
void pool_release(void *pointer);
void pool_shutdown(void);
uint16_t pool_handle_of(const void *p);
uint32_t pool_address(const void *p);
uint32_t pool_block_size(const void *p);
int16_t pool_contains(const void *p);
int16_t pool_copy_to(const void *source, void *destination, uint32_t size);
int16_t pool_copy_from(const void *source, void *destination, uint32_t size);
int16_t pool_copy_between(const void *source, void *destination, uint32_t size);
void *pool_far_pointer_add(void *p, int32_t offset);
void *pool_pointer_make(int16_t index, uint32_t address);
int16_t pool_index(const void *pointer);
uint32_t pool_free_space(int16_t index, int16_t total);

#endif
