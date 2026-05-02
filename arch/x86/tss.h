#ifndef TSS_H
#define TSS_H

/*
 * arch/x86/tss.h — Task State Segment declarations
 *
 * The TSS (Task State Segment) is a special x86 data structure that the CPU
 * reads automatically when switching privilege levels (Ring 3 → Ring 0).
 *
 * The most important fields for us are:
 *   esp0 — the kernel stack pointer the CPU loads when an interrupt or
 *           syscall happens while in user mode (Ring 3).
 *   ss0  — the kernel stack segment (always = GDT_KERNEL_DATA = 0x10).
 *
 * Every time we switch to a different process, we update tss.esp0 to point
 * to THAT process's kernel stack so interrupts land in the right place.
 *
 * We only use ONE TSS (hardware multi-tasking is not used — we do software
 * context switching instead).
 */

#include "../../include/stdint.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * tss_entry_t — the full IA-32 TSS structure (104 bytes)
 * We only use ss0 and esp0; all other fields are zeroed.
 */
typedef struct {
    uint32_t prev_tss;  /* Link to previous TSS (unused, 0) */
    uint32_t esp0;      /* Ring-0 stack pointer — UPDATED on context switch */
    uint32_t ss0;       /* Ring-0 stack segment = GDT_KERNEL_DATA */
    uint32_t esp1;      /* Ring-1 (unused) */
    uint32_t ss1;
    uint32_t esp2;      /* Ring-2 (unused) */
    uint32_t ss2;
    uint32_t cr3;       /* Page directory base (we manage CR3 ourselves) */
    uint32_t eip;
    uint32_t eflags;
    uint32_t eax, ecx, edx, ebx;
    uint32_t esp, ebp, esi, edi;
    uint32_t es, cs, ss, ds, fs, gs;
    uint32_t ldt;       /* LDT selector (unused) */
    uint16_t trap;
    uint16_t iomap_base; /* I/O permission bitmap offset */
} __attribute__((packed)) tss_entry_t;

/*
 * tss_install — register the TSS in the GDT and load the TR register.
 *   gdt_slot — index into the GDT array (we use 5)
 *   kernel_ss — kernel data segment selector (0x10)
 *   kernel_esp — initial kernel stack (set to 0; updated per context switch)
 */
void tss_install(int gdt_slot, uint32_t kernel_ss, uint32_t kernel_esp);

/* Update esp0 before returning to user mode (called by scheduler) */
void tss_set_stack(uint32_t kernel_esp);

/* Pointer to the single global TSS (accessed by gdt.c for registration) */
extern tss_entry_t kernel_tss;

#ifdef __cplusplus
}
#endif

#endif /* TSS_H */
