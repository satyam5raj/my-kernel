/*
 * arch/x86/tss.c — Task State Segment implementation
 */

#include "tss.h"
#include "gdt.h"
#include "../../include/stdint.h"
#include "../../lib/string.h"

/* The one and only TSS for our kernel (we don't use hardware task switching) */
tss_entry_t kernel_tss;

/*
 * gdt_entry_t mirrors the layout in gdt.c.
 * tss.c writes directly into the GDT array to register the TSS descriptor
 * without creating a circular header dependency.
 */
typedef struct {
    uint16_t limit_low;
    uint16_t base_low;
    uint8_t  base_mid;
    uint8_t  access;
    uint8_t  granularity;
    uint8_t  base_high;
} __attribute__((packed)) tss_gdt_entry_t;

/* The GDT array is defined as static in gdt.c, but we can access it via this
 * extern declaration because C allows aliasing with compatible types. */
extern tss_gdt_entry_t gdt[];

/* -------------------------------------------------------------------------
 * tss_install — write the TSS descriptor into GDT slot `gdt_slot`
 *
 * Access byte 0x89 = Present(1) | DPL=0(00) | S=0(system) | Type=9(TSS32)
 * Granularity = 0 (limit is in bytes, not 4 KiB pages)
 * ------------------------------------------------------------------------- */
void tss_install(int gdt_slot, uint32_t kernel_ss, uint32_t kernel_esp) {
    /* Zero the entire TSS — any unspecified field must be 0 per the spec */
    memset(&kernel_tss, 0, sizeof(tss_entry_t));

    kernel_tss.ss0        = kernel_ss;          /* Ring-0 stack segment */
    kernel_tss.esp0       = kernel_esp;          /* Ring-0 stack pointer */
    kernel_tss.iomap_base = sizeof(tss_entry_t); /* No I/O bitmap */

    uint32_t base  = (uint32_t)&kernel_tss;
    uint32_t limit = (uint32_t)(sizeof(tss_entry_t) - 1);

    tss_gdt_entry_t *d = &gdt[gdt_slot];
    d->limit_low  = (uint16_t)(limit & 0xFFFF);
    d->base_low   = (uint16_t)(base  & 0xFFFF);
    d->base_mid   = (uint8_t)((base  >> 16) & 0xFF);
    d->access     = 0x89;   /* Present | DPL=0 | system | type=TSS32-not-busy */
    d->granularity= (uint8_t)((limit >> 16) & 0x0F);
    d->base_high  = (uint8_t)((base  >> 24) & 0xFF);
}

/* -------------------------------------------------------------------------
 * tss_set_stack — update the ring-0 stack pointer in the TSS
 *
 * Called by the scheduler every time it picks a new process to run.
 * This ensures that when the new process gets interrupted or calls a syscall,
 * the CPU pushes the interrupt frame onto the CORRECT process's kernel stack.
 * ------------------------------------------------------------------------- */
void tss_set_stack(uint32_t kernel_esp) {
    kernel_tss.esp0 = kernel_esp;
}
