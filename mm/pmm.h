#ifndef PMM_H
#define PMM_H

/*
 * mm/pmm.h — Physical Memory Manager declarations
 *
 * The PMM tracks which 4 KiB "page frames" of physical RAM are free and
 * which are in use. It uses a simple BITMAP: one bit per frame.
 *   Bit = 0 → frame is IN USE (allocated)
 *   Bit = 1 → frame is FREE
 *
 * Why a bitmap?
 *   - Very compact: 1 bit per frame = 128 KiB of bitmap for 4 GiB RAM.
 *   - Simple to implement correctly (just bit manipulation).
 *   - Fast enough for kernel allocation (we use a next-fit scan).
 *
 * Limitations of this implementation:
 *   - Allocating N contiguous frames is O(N × frames) in the worst case.
 *   - No buddy system or slab; those are built on top in vmm.c / heap.c.
 *
 * API:
 *   pmm_init()        — parse Multiboot2 memory map, build bitmap
 *   pmm_alloc_frame() — return physical address of one free frame
 *   pmm_free_frame()  — mark a frame free
 *   pmm_alloc_frames()— return physical address of N contiguous frames
 */

#include "../include/stdint.h"
#include "../include/multiboot2.h"

#define PAGE_SIZE  4096           /* bytes per page frame */
#define PAGE_ALIGN(addr)  (((addr) + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1))

#ifdef __cplusplus
extern "C" {
#endif

/* Initialise from Multiboot2 info; bitmap placed right after kernel BSS */
void     pmm_init(multiboot2_info_t *mbi);

/* Allocate one 4 KiB page frame; returns physical address or 0 on OOM */
uint32_t pmm_alloc_frame(void);

/* Free a previously allocated frame */
void     pmm_free_frame(uint32_t phys_addr);

/* Allocate N contiguous frames; returns start physical address or 0 */
uint32_t pmm_alloc_frames(uint32_t n);

/* Statistics */
uint32_t pmm_free_frame_count(void);
uint32_t pmm_total_frame_count(void);

/* Mark a physical region as used (prevents allocator from touching it) */
void     pmm_mark_region_used(uint32_t addr, uint32_t size);

/* Mark a physical region as free */
void     pmm_mark_region_free(uint32_t addr, uint32_t size);

#ifdef __cplusplus
}
#endif

#endif /* PMM_H */
