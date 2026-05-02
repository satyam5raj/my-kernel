#ifndef GDT_H
#define GDT_H

/*
 * arch/x86/gdt.h — Global Descriptor Table declarations
 *
 * The GDT tells the x86 CPU how to interpret segment registers (CS, DS, SS…).
 * In "flat" protected mode (what we use) every segment covers the full 4 GiB
 * address space, so segmentation is effectively disabled and paging does all
 * the memory protection work.
 *
 * We need separate descriptors for Ring 0 (kernel) and Ring 3 (user) code
 * and data because the privilege level is encoded in the descriptor.
 *
 * GDT index → segment selector:
 *   selector = (index << 3) | (TI << 2) | RPL
 *   TI = 0 (GDT), RPL = privilege level (0 or 3)
 *
 * Our layout:
 *   [0] 0x00 — Null descriptor     (CPU requirement)
 *   [1] 0x08 — Kernel Code Segment (Ring 0, execute/read)
 *   [2] 0x10 — Kernel Data Segment (Ring 0, read/write)
 *   [3] 0x18 — User   Code Segment (Ring 3, execute/read)
 *   [4] 0x20 — User   Data Segment (Ring 3, read/write)
 *   [5] 0x28 — TSS Descriptor      (Task State Segment)
 */

#include "../../include/stdint.h"

/* Segment selector values (pre-computed for convenience) */
#define GDT_KERNEL_CODE  0x08
#define GDT_KERNEL_DATA  0x10
#define GDT_USER_CODE    0x1B   /* 0x18 | RPL=3 */
#define GDT_USER_DATA    0x23   /* 0x20 | RPL=3 */
#define GDT_TSS_SEG      0x28

#ifdef __cplusplus
extern "C" {
#endif

/*
 * gdt_entry_t — one 8-byte GDT entry (segment descriptor)
 *
 * The x86 descriptor format is famously awkward: the 32-bit base address
 * and 20-bit limit are split across the 8-byte structure for historical
 * reasons (8086 → 286 → 386 backwards compatibility).
 */
typedef struct {
    uint16_t limit_low;     /* Bits 15:0  of segment limit          */
    uint16_t base_low;      /* Bits 15:0  of base address           */
    uint8_t  base_mid;      /* Bits 23:16 of base address           */
    uint8_t  access;        /* Access byte: DPL, type flags         */
    uint8_t  granularity;   /* Bits 19:16 of limit + flags (G, D/B) */
    uint8_t  base_high;     /* Bits 31:24 of base address           */
} __attribute__((packed)) gdt_entry_t;

/*
 * gdt_ptr_t — the 6-byte structure loaded into the GDTR register with LGDT.
 * Contains the size (limit) and address of the GDT array.
 */
typedef struct {
    uint16_t limit;         /* sizeof(GDT) - 1 */
    uint32_t base;          /* Linear address of GDT array */
} __attribute__((packed)) gdt_ptr_t;

/* Initialise the GDT and load it into the CPU's GDTR register */
void gdt_install(void);

/* The GDT array itself — accessed by tss.c to write the TSS descriptor */
extern gdt_entry_t gdt[];

#ifdef __cplusplus
}
#endif

#endif /* GDT_H */
