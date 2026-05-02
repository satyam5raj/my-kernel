#ifndef HEAP_H
#define HEAP_H

/*
 * mm/heap.h — Kernel heap (kmalloc / kfree) declarations
 *
 * The kernel heap provides dynamic memory allocation similar to malloc/free
 * in user space. It sits above the PMM (page-level) and VMM (virtual mapping)
 * layers and provides byte-granularity allocations.
 *
 * ALGORITHM: Boundary-tag free list
 * -----------------------------------
 * Each allocation is preceded by a block_header_t that records:
 *   - The block size (including the header).
 *   - Whether the block is free or in use.
 *   - Pointers to the previous and next free blocks.
 *
 * On free(), the block is inserted into the sorted free list and coalesced
 * with adjacent free blocks to prevent fragmentation.
 *
 * The heap grows on demand by asking VMM to map more pages when the current
 * extent is exhausted.
 */

#include "../include/stdint.h"

#define HEAP_START  0x01000000   /* Virtual start of kernel heap (16 MiB) */
#define HEAP_MAX    0x05000000   /* Maximum heap size (64 MiB above start) */
#define HEAP_MIN_BLOCK 16        /* Minimum useful payload size (bytes) */

#ifdef __cplusplus
extern "C" {
#endif

/* Initialise the heap at the given virtual address range */
void  heap_init(uint32_t start, uint32_t initial_size);

/* Allocate `size` bytes; returns 8-byte-aligned pointer or NULL */
void *kmalloc(size_t size);

/* Allocate `size` bytes, 4 KiB page-aligned (for page tables, etc.) */
void *kmalloc_aligned(size_t size);

/* Free a previously allocated block */
void  kfree(void *ptr);

/* Resize an allocation (similar to realloc) */
void *krealloc(void *ptr, size_t new_size);

/* Print heap statistics (free bytes, used bytes, fragmentation) */
void  heap_dump(void);

#ifdef __cplusplus
}
#endif

#endif /* HEAP_H */
