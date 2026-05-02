/*
 * mm/vmm.c — Virtual Memory Manager
 *
 * OVERVIEW:
 *   1. Build a kernel page directory that identity-maps the first 4 MiB.
 *   2. Enable paging (CR0.PG = 1).
 *   3. Provide vmm_map_page() so the heap and process loader can map pages.
 *
 * IDENTITY MAPPING (virtual == physical):
 *   After paging is enabled, EIP still points to kernel code. If we mapped
 *   kernel at a different virtual address the very next instruction would
 *   fault. So we map physical 0x00000000–0x003FFFFF to the same virtual
 *   range. Later we also map the kernel in the top of every process space.
 *
 * PAGE DIRECTORY ENTRY (PDE) vs PAGE TABLE ENTRY (PTE):
 *   A PDE points to a page TABLE (4 KiB aligned physical address).
 *   A PTE points to a page FRAME  (4 KiB aligned physical address).
 *   Both use the same lower-12-bit flag fields.
 */

#include "vmm.h"
#include "pmm.h"
#include "../lib/string.h"
#include "../lib/printf.h"

/* -------------------------------------------------------------------------
 * Globals
 * ------------------------------------------------------------------------- */
page_directory_t *kernel_page_dir  = NULL;
page_directory_t *current_page_dir = NULL;

/* -------------------------------------------------------------------------
 * vmm_map_page — insert a mapping into page directory `pd`
 *
 *   pd    — target page directory
 *   virt  — virtual address (will be 4 KiB page-aligned automatically)
 *   phys  — physical address of the frame to map
 *   flags — combination of PAGE_PRESENT, PAGE_WRITABLE, PAGE_USER, etc.
 * ------------------------------------------------------------------------- */
void vmm_map_page(page_directory_t *pd, uint32_t virt, uint32_t phys, uint32_t flags) {
    /* Extract PD and PT indices from the virtual address */
    uint32_t pd_idx = virt >> 22;             /* Top 10 bits */
    uint32_t pt_idx = (virt >> 12) & 0x3FF;  /* Middle 10 bits */

    /* If this page directory entry doesn't exist yet, create a page table */
    if (!(pd->entries[pd_idx] & PAGE_PRESENT)) {
        /* Allocate a physical frame for the new page table */
        uint32_t pt_phys = pmm_alloc_frame();
        if (!pt_phys) {
            kprintf("[VMM] OOM: cannot allocate page table for virt 0x%08x\n", virt);
            return;
        }
        /* The page table lives at its physical address (we are identity-mapped
         * during kernel init, so phys == virt for the first 4 MiB) */
        page_table_t *pt = (page_table_t *)pt_phys;
        memset(pt, 0, sizeof(page_table_t));

        /* Write the PDE: physical address of table | flags */
        pd->entries[pd_idx] = pt_phys | PAGE_PRESENT | PAGE_WRITABLE
                              | (flags & PAGE_USER);
    }

    /* Get a pointer to the page table */
    page_table_t *pt = (page_table_t *)PTE_FRAME(pd->entries[pd_idx]);

    /* Write the PTE */
    pt->entries[pt_idx] = (phys & 0xFFFFF000) | (flags & 0xFFF) | PAGE_PRESENT;

    /* Flush the TLB for this virtual address.
     * The TLB caches recent virtual→physical translations. After changing a
     * PTE we must invalidate the cached entry or the CPU will use stale data. */
    __asm__ volatile ("invlpg (%0)" : : "r"(virt) : "memory");
}

/* -------------------------------------------------------------------------
 * vmm_unmap_page — remove a mapping
 * ------------------------------------------------------------------------- */
void vmm_unmap_page(page_directory_t *pd, uint32_t virt) {
    uint32_t pd_idx = virt >> 22;
    uint32_t pt_idx = (virt >> 12) & 0x3FF;

    if (!(pd->entries[pd_idx] & PAGE_PRESENT)) return;  /* Nothing to unmap */

    page_table_t *pt = (page_table_t *)PTE_FRAME(pd->entries[pd_idx]);
    pt->entries[pt_idx] = 0;  /* Clear the PTE */

    __asm__ volatile ("invlpg (%0)" : : "r"(virt) : "memory");
}

/* -------------------------------------------------------------------------
 * vmm_get_physical — translate virtual → physical address
 * Returns 0 if the address is not mapped.
 * ------------------------------------------------------------------------- */
uint32_t vmm_get_physical(page_directory_t *pd, uint32_t virt) {
    uint32_t pd_idx = virt >> 22;
    uint32_t pt_idx = (virt >> 12) & 0x3FF;

    if (!(pd->entries[pd_idx] & PAGE_PRESENT)) return 0;

    page_table_t *pt = (page_table_t *)PTE_FRAME(pd->entries[pd_idx]);
    if (!(pt->entries[pt_idx] & PAGE_PRESENT)) return 0;

    return PTE_FRAME(pt->entries[pt_idx]) | (virt & 0xFFF);
}

/* -------------------------------------------------------------------------
 * vmm_switch — load a page directory into CR3
 *
 * Writing to CR3 flushes the entire TLB (except GLOBAL pages).
 * After this instruction, every memory access uses the new page tables.
 * ------------------------------------------------------------------------- */
void vmm_switch(page_directory_t *pd) {
    current_page_dir = pd;
    __asm__ volatile ("mov %0, %%cr3" : : "r"((uint32_t)pd) : "memory");
}

/* -------------------------------------------------------------------------
 * vmm_create_address_space — allocate a new page directory for a process
 *
 * The new space is empty in user space (0–0xBFFFFFFF) but has the kernel
 * mapped in the upper range (0xC0000000+), shared with all processes.
 * This lets the kernel handle interrupts and syscalls without switching CR3.
 *
 * For Phase 0–1 we do a simpler approach: just copy the kernel PD entries.
 * ------------------------------------------------------------------------- */
page_directory_t *vmm_create_address_space(void) {
    uint32_t phys = pmm_alloc_frame();
    if (!phys) return NULL;

    page_directory_t *pd = (page_directory_t *)phys;
    memset(pd, 0, sizeof(page_directory_t));

    /* Copy kernel page directory entries (first 4 MiB identity map + kernel heap) */
    for (int i = 0; i < TABLES_PER_DIR; i++) {
        if (kernel_page_dir->entries[i] & PAGE_PRESENT) {
            pd->entries[i] = kernel_page_dir->entries[i];
        }
    }
    return pd;
}

/* -------------------------------------------------------------------------
 * vmm_destroy_address_space — free a page directory and its page tables
 * (does NOT free the physical frames the pages point to — that's the
 *  responsibility of the process cleanup code in proc/process.c)
 * ------------------------------------------------------------------------- */
void vmm_destroy_address_space(page_directory_t *pd) {
    if (!pd || pd == kernel_page_dir) return;

    /* Free each user-space page table (skip kernel entries) */
    for (int i = 0; i < 768; i++) {  /* 768 * 4MiB = first 3 GiB = user space */
        if (pd->entries[i] & PAGE_PRESENT) {
            pmm_free_frame(PTE_FRAME(pd->entries[i]));
        }
    }
    pmm_free_frame((uint32_t)pd);
}

/* -------------------------------------------------------------------------
 * vmm_init — build the kernel page directory and enable paging
 * ------------------------------------------------------------------------- */
void vmm_init(void) {
    /* Allocate the kernel page directory from physical memory */
    uint32_t pd_phys = pmm_alloc_frame();
    kernel_page_dir = (page_directory_t *)pd_phys;
    memset(kernel_page_dir, 0, sizeof(page_directory_t));

    /* -----------------------------------------------------------------------
     * Identity-map the first 4 MiB (1 page table = 1024 pages × 4 KiB)
     * This covers:
     *   0x000000–0x0FFFFF : low memory, BIOS, VGA buffer
     *   0x100000–0x3FFFFF : kernel code + data + heap start
     * ----------------------------------------------------------------------- */
    uint32_t pt0_phys = pmm_alloc_frame();
    page_table_t *pt0 = (page_table_t *)pt0_phys;
    memset(pt0, 0, sizeof(page_table_t));

    /* Map 1024 pages starting at physical 0 */
    for (uint32_t i = 0; i < PAGES_PER_TABLE; i++) {
        pt0->entries[i] = (i * PAGE_SIZE) | PAGE_PRESENT | PAGE_WRITABLE;
    }

    /* Install page table 0 into the directory (covers virt 0x00000000–0x003FFFFF) */
    kernel_page_dir->entries[0] = pt0_phys | PAGE_PRESENT | PAGE_WRITABLE;

    /* -----------------------------------------------------------------------
     * Enable paging:
     *   1. Load CR3 with the physical address of our page directory.
     *   2. Set bit 31 (PG) of CR0.
     * After step 2, ALL memory accesses go through the MMU.
     * ----------------------------------------------------------------------- */
    __asm__ volatile (
        "mov %0, %%cr3\n\t"     /* Load page directory */
        "mov %%cr0, %%eax\n\t"
        "or  $0x80000000, %%eax\n\t"   /* Set PG bit */
        "mov %%eax, %%cr0\n\t"  /* Paging ON */
        : : "r"(pd_phys) : "eax", "memory"
    );

    current_page_dir = kernel_page_dir;

    kprintf("[VMM] Paging enabled. Kernel identity-mapped 0–4MiB.\n");
}
