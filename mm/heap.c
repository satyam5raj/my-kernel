/*
 * mm/heap.c — Kernel dynamic memory allocator
 *
 * Layout of the heap memory region:
 *
 *   [block_header_t][  payload  ][block_header_t][  payload  ] ...
 *
 * The `size` field in block_header_t includes the header itself.
 * The `used` bit is stored in bit 0 of `size` (size is always ≥ 8, so
 * bit 0 is naturally 0 for aligned sizes — we steal it for the flag).
 *
 * On allocation:
 *   1. Walk the free list for a block ≥ requested size.
 *   2. If the block is large enough to split, carve off the remainder.
 *   3. Return a pointer to the payload (just after the header).
 *
 * On free:
 *   1. Mark the block as free.
 *   2. Coalesce with the next block if it's also free (forward merge).
 *   3. Insert into the free list (sorted by address for coalescing).
 *
 * Heap growth:
 *   When no free block is large enough, extend the heap by mapping new
 *   pages via vmm_map_page() + pmm_alloc_frame().
 */

#include "heap.h"
#include "pmm.h"
#include "vmm.h"
#include "../lib/string.h"
#include "../lib/printf.h"

/* -------------------------------------------------------------------------
 * Block header — sits immediately before every allocation
 * ------------------------------------------------------------------------- */
typedef struct block_header {
    size_t              size;   /* Total block size INCLUDING header; bit0=in-use */
    struct block_header *next;  /* Next free block (in free list) */
    struct block_header *prev;  /* Previous free block */
} block_header_t;

#define HEADER_SIZE   sizeof(block_header_t)
#define BLOCK_USED    1u          /* bit 0 of size = in-use flag */
#define BLOCK_SIZE(h) ((h)->size & ~BLOCK_USED)
#define IS_USED(h)    ((h)->size &  BLOCK_USED)

/* Alignment: all payloads are returned at ALIGN-byte boundaries */
#define ALIGN         8
#define ALIGN_UP(n)   (((n) + ALIGN - 1) & ~(ALIGN - 1))

/* -------------------------------------------------------------------------
 * Heap state
 * ------------------------------------------------------------------------- */
static uint32_t       heap_start  = 0;
static uint32_t       heap_end    = 0;    /* Current end of mapped heap */
static uint32_t       heap_max    = 0;    /* Maximum allowed end */
static block_header_t *free_list  = NULL; /* Head of the free block list */

/* -------------------------------------------------------------------------
 * heap_expand — map more pages into the heap region
 *
 * Asks VMM for `extra_bytes` more virtual pages and links them to the heap
 * as one large free block (or coalesces with the last block if it's free).
 * ------------------------------------------------------------------------- */
static int heap_expand(size_t extra_bytes) {
    /* Round up to page boundary */
    size_t pages = (extra_bytes + PAGE_SIZE - 1) / PAGE_SIZE;
    size_t bytes = pages * PAGE_SIZE;

    if (heap_end + bytes > heap_max) {
        kprintf("[HEAP] Out of virtual address space!\n");
        return -1;
    }

    /* Map the new pages */
    for (size_t i = 0; i < pages; i++) {
        uint32_t phys = pmm_alloc_frame();
        if (!phys) {
            kprintf("[HEAP] Out of physical memory!\n");
            return -1;
        }
        vmm_map_page(current_page_dir, heap_end + i * PAGE_SIZE,
                     phys, PAGE_PRESENT | PAGE_WRITABLE);
    }

    /* Create a free block covering the new region */
    block_header_t *new_block = (block_header_t *)heap_end;
    new_block->size = bytes;  /* Not used (bit 0 = 0) */
    new_block->next = NULL;
    new_block->prev = NULL;

    heap_end += bytes;

    /* Try to coalesce with the last free block in the list */
    if (free_list) {
        block_header_t *last = free_list;
        while (last->next) last = last->next;

        /* Check if last block ends exactly where new_block starts */
        if ((uint8_t *)last + BLOCK_SIZE(last) == (uint8_t *)new_block) {
            /* Merge: absorb new_block into last */
            last->size += bytes;
            return 0;
        }
    }

    /* Insert as a new entry at the end of the free list */
    if (!free_list) {
        free_list = new_block;
    } else {
        block_header_t *last = free_list;
        while (last->next) last = last->next;
        last->next    = new_block;
        new_block->prev = last;
    }
    return 0;
}

/* -------------------------------------------------------------------------
 * heap_init — initialise the kernel heap
 * ------------------------------------------------------------------------- */
void heap_init(uint32_t start, uint32_t initial_size) {
    heap_start = start;
    heap_end   = start;
    heap_max   = start + HEAP_MAX;

    /* Map initial pages */
    if (heap_expand(initial_size) != 0) {
        kprintf("[HEAP] Init failed!\n");
        return;
    }

    kprintf("[HEAP] Initialised at 0x%08x, initial size %u KiB\n",
            start, initial_size / 1024);
}

/* -------------------------------------------------------------------------
 * kmalloc — allocate `size` bytes from the heap
 * ------------------------------------------------------------------------- */
void *kmalloc(size_t size) {
    if (size == 0) return NULL;

    /* Round up to alignment boundary and add header */
    size_t need = ALIGN_UP(size) + HEADER_SIZE;
    if (need < HEADER_SIZE + HEAP_MIN_BLOCK) need = HEADER_SIZE + HEAP_MIN_BLOCK;

    /* First-fit search through the free list */
    block_header_t *blk = free_list;
    while (blk) {
        if (!IS_USED(blk) && BLOCK_SIZE(blk) >= need) {
            /* Found a suitable block */

            /* Split if the remainder is large enough to be useful */
            size_t remainder = BLOCK_SIZE(blk) - need;
            if (remainder >= HEADER_SIZE + HEAP_MIN_BLOCK) {
                /* Carve a new free block from the end of this block */
                block_header_t *split = (block_header_t *)((uint8_t *)blk + need);
                split->size = remainder;
                split->next = blk->next;
                split->prev = blk->prev;
                if (split->next) split->next->prev = split;
                if (split->prev) split->prev->next = split;
                else             free_list = split;

                blk->size = need;
            } else {
                /* Use the whole block — remove from free list */
                if (blk->prev) blk->prev->next = blk->next;
                else           free_list = blk->next;
                if (blk->next) blk->next->prev = blk->prev;
            }

            blk->size |= BLOCK_USED;  /* Mark as in-use */
            blk->next = blk->prev = NULL;

            /* Return pointer past the header */
            return (void *)((uint8_t *)blk + HEADER_SIZE);
        }
        blk = blk->next;
    }

    /* No suitable block found — expand the heap and retry */
    if (heap_expand(need + PAGE_SIZE) != 0) return NULL;
    return kmalloc(size);  /* Recurse once after expansion */
}

/* -------------------------------------------------------------------------
 * kmalloc_aligned — allocate `size` bytes at a 4 KiB-aligned address
 *
 * Used for page tables and page directories which must be page-aligned.
 * We over-allocate to ensure we can return an aligned pointer.
 * ------------------------------------------------------------------------- */
void *kmalloc_aligned(size_t size) {
    /* Allocate extra space to skip to the next page boundary */
    void *raw = kmalloc(size + PAGE_SIZE);
    if (!raw) return NULL;

    /* Align up to next page boundary */
    uint32_t addr = (uint32_t)raw;
    uint32_t aligned = (addr + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1);
    return (void *)aligned;
}

/* -------------------------------------------------------------------------
 * kfree — return a block to the heap
 * ------------------------------------------------------------------------- */
void kfree(void *ptr) {
    if (!ptr) return;

    block_header_t *blk = (block_header_t *)((uint8_t *)ptr - HEADER_SIZE);

    /* Sanity check */
    if (!IS_USED(blk)) {
        kprintf("[HEAP] kfree: double-free or corrupt heap at %p\n", ptr);
        return;
    }

    /* Mark as free */
    blk->size &= ~BLOCK_USED;

    /* ---- Coalesce with next block if it's free ---- */
    block_header_t *next = (block_header_t *)((uint8_t *)blk + BLOCK_SIZE(blk));
    if ((uint32_t)next < heap_end && !IS_USED(next)) {
        blk->size += BLOCK_SIZE(next);
        /* Remove `next` from free list */
        if (next->prev) next->prev->next = next->next;
        else            free_list = next->next;
        if (next->next) next->next->prev = next->prev;
    }

    /* ---- Insert blk into the free list (sorted by address) ---- */
    if (!free_list || (uint32_t)blk < (uint32_t)free_list) {
        blk->next = free_list;
        blk->prev = NULL;
        if (free_list) free_list->prev = blk;
        free_list = blk;
    } else {
        block_header_t *cur = free_list;
        while (cur->next && (uint32_t)cur->next < (uint32_t)blk) cur = cur->next;
        blk->next = cur->next;
        blk->prev = cur;
        if (cur->next) cur->next->prev = blk;
        cur->next = blk;
    }
}

/* -------------------------------------------------------------------------
 * krealloc — resize an allocation
 * ------------------------------------------------------------------------- */
void *krealloc(void *ptr, size_t new_size) {
    if (!ptr)     return kmalloc(new_size);
    if (!new_size){ kfree(ptr); return NULL; }

    block_header_t *blk = (block_header_t *)((uint8_t *)ptr - HEADER_SIZE);
    size_t old_payload  = BLOCK_SIZE(blk) - HEADER_SIZE;

    if (new_size <= old_payload) return ptr;  /* Already big enough */

    void *new_ptr = kmalloc(new_size);
    if (!new_ptr) return NULL;
    memcpy(new_ptr, ptr, old_payload);
    kfree(ptr);
    return new_ptr;
}

/* -------------------------------------------------------------------------
 * heap_dump — print debug info about the heap
 * ------------------------------------------------------------------------- */
void heap_dump(void) {
    size_t free_bytes = 0, used_bytes = 0, free_blocks = 0, used_blocks = 0;
    block_header_t *blk = (block_header_t *)heap_start;

    while ((uint32_t)blk < heap_end) {
        size_t sz = BLOCK_SIZE(blk);
        if (!sz) break;
        if (IS_USED(blk)) { used_bytes += sz; used_blocks++; }
        else               { free_bytes += sz; free_blocks++; }
        blk = (block_header_t *)((uint8_t *)blk + sz);
    }

    kprintf("[HEAP] Used: %u B (%u blocks)  Free: %u B (%u blocks)\n",
            used_bytes, used_blocks, free_bytes, free_blocks);
}
