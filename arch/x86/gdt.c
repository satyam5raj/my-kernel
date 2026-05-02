/*
 * arch/x86/gdt.c — Global Descriptor Table setup
 *
 * We build 5 descriptors + 1 TSS descriptor in the gdt[] array,
 * then call gdt_flush() (in gdt_flush.asm) which executes LGDT and
 * does a far-jump to reload CS with the new kernel code selector.
 */

#include "gdt.h"
#include "tss.h"
#include "../../include/stdint.h"

/* -------------------------------------------------------------------------
 * Access byte bit fields (combined into the `access` byte of gdt_entry_t)
 *
 * Bit 7: Present       — must be 1 for a valid descriptor
 * Bit 6-5: DPL         — Descriptor Privilege Level (0=kernel, 3=user)
 * Bit 4: S             — Segment type: 1=code/data, 0=system (TSS/gate)
 * Bit 3: Executable    — 1=code segment, 0=data segment
 * Bit 2: Direction/Conforming — 0 for both our segments
 * Bit 1: Readable/Writable    — code: readable; data: writable
 * Bit 0: Accessed      — CPU sets this when the segment is used; start at 0
 * ------------------------------------------------------------------------- */
#define GDT_ACCESS_PRESENT     0x80   /* Bit 7 */
#define GDT_ACCESS_DPL0        0x00   /* Ring 0 */
#define GDT_ACCESS_DPL3        0x60   /* Ring 3 */
#define GDT_ACCESS_S           0x10   /* Code or data segment */
#define GDT_ACCESS_EXEC        0x08   /* Executable (code) */
#define GDT_ACCESS_RW          0x02   /* Read (code) / Write (data) */

/* Granularity byte bit fields */
#define GDT_GRAN_4K            0x80   /* Limit in 4 KiB pages instead of bytes */
#define GDT_GRAN_32BIT         0x40   /* 32-bit default operand size */

/* -------------------------------------------------------------------------
 * The actual GDT array (6 entries × 8 bytes = 48 bytes)
 * Not static — tss.c writes into slot 5 to register the TSS descriptor.
 * ------------------------------------------------------------------------- */
gdt_entry_t gdt[6];
static gdt_ptr_t gdt_ptr;

/* Declared in gdt_flush.asm — loads the GDTR and far-jumps to reload CS */
extern void gdt_flush(uint32_t gdt_ptr_addr);

/* -------------------------------------------------------------------------
 * gdt_set_entry — fill one descriptor slot
 *
 *   idx   — index into gdt[] (0–5)
 *   base  — segment base address (we use 0 for flat model)
 *   limit — segment limit (we use 0xFFFFF + G flag = 4 GiB)
 *   access— access byte (privilege + type flags)
 *   gran  — granularity byte (4K pages + 32-bit)
 * ------------------------------------------------------------------------- */
static void gdt_set_entry(int idx, uint32_t base, uint32_t limit,
                           uint8_t access, uint8_t gran) {
    gdt[idx].limit_low   = (uint16_t)(limit & 0xFFFF);
    gdt[idx].base_low    = (uint16_t)(base  & 0xFFFF);
    gdt[idx].base_mid    = (uint8_t)((base  >> 16) & 0xFF);
    gdt[idx].access      = access;
    /* Upper nibble of granularity: limit bits 19-16; lower nibble: flags */
    gdt[idx].granularity = (uint8_t)(((limit >> 16) & 0x0F) | (gran & 0xF0));
    gdt[idx].base_high   = (uint8_t)((base  >> 24) & 0xFF);
}

/* -------------------------------------------------------------------------
 * gdt_install — build the GDT and load it into the CPU
 * ------------------------------------------------------------------------- */
void gdt_install(void) {
    /* Set up the GDT pointer structure that LGDT reads */
    gdt_ptr.limit = (uint16_t)(sizeof(gdt) - 1);
    gdt_ptr.base  = (uint32_t)&gdt;

    /* --- [0] Null descriptor — always required by the x86 spec --- */
    gdt_set_entry(0, 0, 0, 0, 0);

    /* --- [1] Kernel Code Segment (Ring 0) ---
     * base=0, limit=4GiB, executable+readable, DPL=0, 32-bit, 4K granularity */
    gdt_set_entry(1,
        0, 0xFFFFF,
        GDT_ACCESS_PRESENT | GDT_ACCESS_DPL0 | GDT_ACCESS_S |
        GDT_ACCESS_EXEC    | GDT_ACCESS_RW,
        GDT_GRAN_4K | GDT_GRAN_32BIT);

    /* --- [2] Kernel Data Segment (Ring 0) ---
     * Same as kernel code but NOT executable (data) */
    gdt_set_entry(2,
        0, 0xFFFFF,
        GDT_ACCESS_PRESENT | GDT_ACCESS_DPL0 | GDT_ACCESS_S | GDT_ACCESS_RW,
        GDT_GRAN_4K | GDT_GRAN_32BIT);

    /* --- [3] User Code Segment (Ring 3) ---
     * DPL=3 so user processes can execute from it */
    gdt_set_entry(3,
        0, 0xFFFFF,
        GDT_ACCESS_PRESENT | GDT_ACCESS_DPL3 | GDT_ACCESS_S |
        GDT_ACCESS_EXEC    | GDT_ACCESS_RW,
        GDT_GRAN_4K | GDT_GRAN_32BIT);

    /* --- [4] User Data Segment (Ring 3) --- */
    gdt_set_entry(4,
        0, 0xFFFFF,
        GDT_ACCESS_PRESENT | GDT_ACCESS_DPL3 | GDT_ACCESS_S | GDT_ACCESS_RW,
        GDT_GRAN_4K | GDT_GRAN_32BIT);

    /* --- [5] TSS Descriptor ---
     * The TSS holds the kernel-mode stack pointer (SS0:ESP0) that the CPU
     * uses when switching from Ring 3 to Ring 0 on a syscall or interrupt.
     * tss_install() fills in the TSS struct; we just register it here. */
    tss_install(5, GDT_KERNEL_DATA, 0);  /* slot 5, SS0 = kernel data seg */

    /* Load the new GDT and reload all segment registers */
    gdt_flush((uint32_t)&gdt_ptr);

    /* Load the TSS selector into the Task Register so the CPU knows
     * where to find the kernel stack when returning from user mode */
    extern void tss_flush(void);
    tss_flush();
}
