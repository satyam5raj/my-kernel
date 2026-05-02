#ifndef MULTIBOOT2_H
#define MULTIBOOT2_H

/*
 * include/multiboot2.h — Multiboot2 information structure definitions
 *
 * After GRUB loads our kernel it places a pointer to a "boot information"
 * structure in EBX. This header lets us read that structure to learn:
 *   - How much RAM the machine has (memory map)
 *   - Where the initrd (initial ramdisk) was loaded
 *   - The kernel command line, bootloader name, etc.
 *
 * Reference: https://www.gnu.org/software/grub/manual/multiboot2/
 */

#include <stdint.h>

/* -------------------------------------------------------------------------
 * Magic value GRUB places in EAX so the kernel can verify it was
 * started by a Multiboot2-compliant bootloader.
 * ------------------------------------------------------------------------- */
#define MULTIBOOT2_BOOTLOADER_MAGIC  0x36D76289

/* -------------------------------------------------------------------------
 * Every Multiboot2 tag starts with these two fields.
 * The boot info block is a sequence of variable-length tags ending with
 * a tag of type 0 (MULTIBOOT_TAG_TYPE_END).
 * ------------------------------------------------------------------------- */
#define MULTIBOOT_TAG_TYPE_END         0
#define MULTIBOOT_TAG_TYPE_CMDLINE     1
#define MULTIBOOT_TAG_TYPE_BOOT_LOADER 2
#define MULTIBOOT_TAG_TYPE_MMAP        6    /* Physical memory map */
#define MULTIBOOT_TAG_TYPE_MODULE      3    /* Loaded modules (e.g. initrd) */
#define MULTIBOOT_TAG_TYPE_BASIC_MEMINFO 4

/* Memory map entry types */
#define MULTIBOOT_MEMORY_AVAILABLE     1    /* Free RAM */
#define MULTIBOOT_MEMORY_RESERVED      2    /* Hardware/firmware reserved */
#define MULTIBOOT_MEMORY_ACPI          3    /* ACPI reclaimable */
#define MULTIBOOT_MEMORY_NVS           4    /* ACPI non-volatile storage */
#define MULTIBOOT_MEMORY_BADRAM        5    /* Defective RAM */

/* -------------------------------------------------------------------------
 * The overall boot information block header (8 bytes at the start of *EBX).
 * ------------------------------------------------------------------------- */
typedef struct {
    uint32_t total_size;    /* Total size of all tags including this header */
    uint32_t reserved;      /* Always 0 */
} __attribute__((packed)) multiboot2_info_t;

/* -------------------------------------------------------------------------
 * Generic tag header — every tag begins with these fields.
 * Use this to walk the tag list: next = (tag*)((uint8_t*)tag + ALIGN(tag->size, 8))
 * ------------------------------------------------------------------------- */
typedef struct {
    uint32_t type;
    uint32_t size;
} __attribute__((packed)) multiboot2_tag_t;

/* -------------------------------------------------------------------------
 * Memory map tag (type 6)
 * ------------------------------------------------------------------------- */
typedef struct {
    uint64_t addr;          /* Physical base address of this region */
    uint64_t len;           /* Length in bytes */
    uint32_t type;          /* MULTIBOOT_MEMORY_* constant */
    uint32_t zero;          /* Reserved, always 0 */
} __attribute__((packed)) multiboot2_mmap_entry_t;

typedef struct {
    uint32_t type;          /* = 6 */
    uint32_t size;
    uint32_t entry_size;    /* sizeof(multiboot2_mmap_entry_t) */
    uint32_t entry_version; /* 0 */
    multiboot2_mmap_entry_t entries[];  /* Variable-length array */
} __attribute__((packed)) multiboot2_tag_mmap_t;

/* -------------------------------------------------------------------------
 * Module tag (type 3) — used to locate the initrd
 * ------------------------------------------------------------------------- */
typedef struct {
    uint32_t type;          /* = 3 */
    uint32_t size;
    uint32_t mod_start;     /* Physical start address of the module */
    uint32_t mod_end;       /* Physical end address (exclusive) */
    char     cmdline[];     /* Module command line string (null-terminated) */
} __attribute__((packed)) multiboot2_tag_module_t;

/* -------------------------------------------------------------------------
 * Basic memory info tag (type 4) — mem_lower and mem_upper in KiB
 * ------------------------------------------------------------------------- */
typedef struct {
    uint32_t type;
    uint32_t size;
    uint32_t mem_lower;     /* KiB of lower memory (below 1 MiB) */
    uint32_t mem_upper;     /* KiB of upper memory (above 1 MiB) */
} __attribute__((packed)) multiboot2_tag_basic_meminfo_t;

#endif /* MULTIBOOT2_H */
