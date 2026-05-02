/*
 * mm/pmm.c — Physical Memory Manager (bitmap allocator)
 *
 * DESIGN:
 *   We place the bitmap immediately after the end of the kernel image
 *   (_kernel_end symbol from the linker script). The bitmap itself needs
 *   no dynamic allocation — we just compute how many bytes it needs from
 *   the highest RAM address reported by Multiboot2.
 *
 * BITMAP CONVENTION:
 *   Bit = 0 → frame is USED  (start with everything used)
 *   Bit = 1 → frame is FREE
 *   This way a freshly zeroed bitmap means "nothing is free", which is safe.
 *
 * ALLOCATION:
 *   pmm_alloc_frame() scans the bitmap for the first set bit, clears it
 *   (marks used), and returns the corresponding physical address.
 *   We keep a "last_alloc" hint to avoid rescanning from the start every time.
 */

#include "pmm.h"
#include "../lib/string.h"
#include "../lib/printf.h"

/* -------------------------------------------------------------------------
 * Bitmap helper macros
 *
 * The bitmap is stored as an array of uint32_t words.
 * Frame `n` maps to: word = n/32, bit = n%32.
 * ------------------------------------------------------------------------- */
#define BIT_WORD(n)   ((n) >> 5)        /* n / 32  */
#define BIT_SHIFT(n)  ((n) & 31)        /* n % 32  */
#define BIT_SET(bm, n)   ((bm)[BIT_WORD(n)] |=  (1u << BIT_SHIFT(n)))
#define BIT_CLEAR(bm, n) ((bm)[BIT_WORD(n)] &= ~(1u << BIT_SHIFT(n)))
#define BIT_TEST(bm, n)  ((bm)[BIT_WORD(n)] &   (1u << BIT_SHIFT(n)))

/* -------------------------------------------------------------------------
 * PMM state
 * ------------------------------------------------------------------------- */
static uint32_t *bitmap      = NULL;   /* Pointer to the bitmap array */
static uint32_t  total_frames = 0;    /* Total number of 4 KiB frames */
static uint32_t  free_frames  = 0;    /* Number of free frames */
static uint32_t  last_alloc   = 0;    /* Next-fit hint index */

/* Linker script symbols marking the end of the kernel binary in memory */
extern uint32_t _kernel_end;          /* Defined in linker.ld */

/* -------------------------------------------------------------------------
 * pmm_mark_region_used — mark a byte range as allocated in the bitmap
 * addr and size need not be page-aligned; we round conservatively.
 * ------------------------------------------------------------------------- */
void pmm_mark_region_used(uint32_t addr, uint32_t size) {
    uint32_t start_frame = addr / PAGE_SIZE;
    uint32_t end_frame   = (addr + size + PAGE_SIZE - 1) / PAGE_SIZE;
    for (uint32_t i = start_frame; i < end_frame && i < total_frames; i++) {
        if (BIT_TEST(bitmap, i)) {
            /* Was free, now used — decrement counter */
            BIT_CLEAR(bitmap, i);
            free_frames--;
        }
    }
}

/* -------------------------------------------------------------------------
 * pmm_mark_region_free — mark a byte range as free in the bitmap
 * ------------------------------------------------------------------------- */
void pmm_mark_region_free(uint32_t addr, uint32_t size) {
    uint32_t start_frame = addr / PAGE_SIZE;
    uint32_t end_frame   = (addr + size) / PAGE_SIZE;
    for (uint32_t i = start_frame; i < end_frame && i < total_frames; i++) {
        if (!BIT_TEST(bitmap, i)) {
            /* Was used, now free */
            BIT_SET(bitmap, i);
            free_frames++;
        }
    }
}

/* -------------------------------------------------------------------------
 * pmm_init — initialise the PMM from a Multiboot2 memory map
 *
 * Steps:
 *   1. Walk the Multiboot2 tag list to find the memory map tag.
 *   2. Determine the highest physical address to size the bitmap.
 *   3. Place the bitmap right after _kernel_end (page-aligned).
 *   4. Mark all frames as USED.
 *   5. Mark AVAILABLE regions as FREE (per Multiboot2 map).
 *   6. Mark the kernel image and bitmap itself as USED.
 * ------------------------------------------------------------------------- */
void pmm_init(multiboot2_info_t *mbi) {
    /* ------------------------------------------------------------------
     * Step 1+2: Scan tags to find the memory map and highest address
     * ------------------------------------------------------------------ */
    uint32_t highest_addr = 0;
    multiboot2_tag_mmap_t *mmap_tag = NULL;

    /* Tags start right after the 8-byte info header */
    multiboot2_tag_t *tag = (multiboot2_tag_t *)((uint8_t *)mbi + 8);

    while (tag->type != MULTIBOOT_TAG_TYPE_END) {
        if (tag->type == MULTIBOOT_TAG_TYPE_MMAP) {
            mmap_tag = (multiboot2_tag_mmap_t *)tag;

            /* Find the highest usable address */
            uint8_t *entry_ptr = (uint8_t *)mmap_tag->entries;
            uint8_t *end_ptr   = (uint8_t *)mmap_tag + mmap_tag->size;
            while (entry_ptr < end_ptr) {
                multiboot2_mmap_entry_t *e = (multiboot2_mmap_entry_t *)entry_ptr;
                if (e->type == MULTIBOOT_MEMORY_AVAILABLE) {
                    uint32_t top = (uint32_t)(e->addr + e->len);
                    if (top > highest_addr) highest_addr = top;
                }
                entry_ptr += mmap_tag->entry_size;
            }
        }
        /* Tags are 8-byte aligned; advance to next tag */
        tag = (multiboot2_tag_t *)((uint8_t *)tag + ((tag->size + 7) & ~7));
    }

    /* ------------------------------------------------------------------
     * Step 3: Place the bitmap after the kernel image (page-aligned)
     * ------------------------------------------------------------------ */
    total_frames = highest_addr / PAGE_SIZE;
    uint32_t bitmap_bytes = (total_frames + 7) / 8;   /* round up to byte */
    uint32_t bitmap_words = (bitmap_bytes + 3) / 4;   /* round up to uint32 */

    /* _kernel_end is the physical address of the first byte after .bss */
    bitmap = (uint32_t *)PAGE_ALIGN((uint32_t)&_kernel_end);

    /* ------------------------------------------------------------------
     * Step 4: Mark all frames as USED (clear all bits)
     * ------------------------------------------------------------------ */
    memset(bitmap, 0x00, bitmap_words * 4);
    free_frames = 0;

    /* ------------------------------------------------------------------
     * Step 5: Mark AVAILABLE regions as free
     * ------------------------------------------------------------------ */
    if (mmap_tag) {
        uint8_t *entry_ptr = (uint8_t *)mmap_tag->entries;
        uint8_t *end_ptr   = (uint8_t *)mmap_tag + mmap_tag->size;
        while (entry_ptr < end_ptr) {
            multiboot2_mmap_entry_t *e = (multiboot2_mmap_entry_t *)entry_ptr;
            if (e->type == MULTIBOOT_MEMORY_AVAILABLE) {
                pmm_mark_region_free((uint32_t)e->addr, (uint32_t)e->len);
            }
            entry_ptr += mmap_tag->entry_size;
        }
    }

    /* ------------------------------------------------------------------
     * Step 6: Re-mark reserved regions as used
     *
     * Lower 1 MiB: BIOS data area, VGA buffer, ROM — never use these.
     * Kernel image: from 1 MiB (0x100000) to end of kernel.
     * PMM bitmap:   the bitmap itself lives in RAM.
     * ------------------------------------------------------------------ */

    /* Low memory (0–1 MiB) */
    pmm_mark_region_used(0, 0x100000);

    /* Kernel image */
    uint32_t kernel_start = 0x100000;
    uint32_t kernel_size  = (uint32_t)&_kernel_end - kernel_start;
    pmm_mark_region_used(kernel_start, kernel_size);

    /* Bitmap region */
    pmm_mark_region_used((uint32_t)bitmap, bitmap_words * 4);

    kprintf("[PMM] Total frames: %u  Free: %u  (%u MiB available)\n",
            total_frames, free_frames, (free_frames * PAGE_SIZE) / (1024 * 1024));
}

/* -------------------------------------------------------------------------
 * pmm_alloc_frame — allocate one page frame (next-fit scan)
 *
 * Returns: physical address of the frame, or 0 if out of memory.
 * ------------------------------------------------------------------------- */
uint32_t pmm_alloc_frame(void) {
    if (free_frames == 0) return 0;  /* Out of memory */

    /* Scan from last_alloc hint to find a free frame */
    for (uint32_t i = 0; i < total_frames; i++) {
        uint32_t idx = (last_alloc + i) % total_frames;
        if (BIT_TEST(bitmap, idx)) {
            BIT_CLEAR(bitmap, idx);     /* Mark as used */
            free_frames--;
            last_alloc = idx + 1;
            return idx * PAGE_SIZE;    /* Physical address */
        }
    }
    return 0; /* Should not reach here if free_frames > 0 */
}

/* -------------------------------------------------------------------------
 * pmm_free_frame — return a frame to the free pool
 * ------------------------------------------------------------------------- */
void pmm_free_frame(uint32_t phys_addr) {
    uint32_t idx = phys_addr / PAGE_SIZE;
    if (idx >= total_frames) return;  /* Invalid address */
    if (BIT_TEST(bitmap, idx)) return; /* Double-free — ignore */

    BIT_SET(bitmap, idx);
    free_frames++;

    /* Update hint so we might reuse this frame next time */
    if (idx < last_alloc) last_alloc = idx;
}

/* -------------------------------------------------------------------------
 * pmm_alloc_frames — allocate N contiguous frames
 *
 * Scans for a run of N consecutive free frames.
 * Returns the physical address of the first frame, or 0 on failure.
 * ------------------------------------------------------------------------- */
uint32_t pmm_alloc_frames(uint32_t n) {
    if (n == 1) return pmm_alloc_frame();  /* Fast path */
    if (free_frames < n) return 0;

    for (uint32_t i = 0; i <= total_frames - n; i++) {
        /* Check if frames i..i+n-1 are all free */
        int all_free = 1;
        for (uint32_t j = 0; j < n; j++) {
            if (!BIT_TEST(bitmap, i + j)) { all_free = 0; break; }
        }
        if (all_free) {
            /* Allocate the range */
            for (uint32_t j = 0; j < n; j++) {
                BIT_CLEAR(bitmap, i + j);
                free_frames--;
            }
            return i * PAGE_SIZE;
        }
    }
    return 0;  /* Fragmentation — no contiguous run found */
}

uint32_t pmm_free_frame_count(void)  { return free_frames;  }
uint32_t pmm_total_frame_count(void) { return total_frames; }
