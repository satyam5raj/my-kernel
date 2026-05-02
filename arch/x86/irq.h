#ifndef IRQ_H
#define IRQ_H

/*
 * arch/x86/irq.h — Hardware IRQ manager declarations
 *
 * After the PIC is remapped, hardware interrupts arrive at vectors 32–47.
 * This module lets drivers register a C function to handle a specific IRQ.
 *
 * IRQ numbers (0–15) correspond to:
 *   0  — PIT Timer           8  — Real-Time Clock
 *   1  — PS/2 Keyboard       9  — Available / ACPI
 *   2  — Cascade (slave PIC) 10 — Available
 *   3  — COM2 serial         11 — Available
 *   4  — COM1 serial         12 — PS/2 Mouse
 *   5  — LPT2 / Sound        13 — FPU / Math Co-processor
 *   6  — Floppy              14 — Primary ATA / IDE
 *   7  — LPT1 / Spurious     15 — Secondary ATA / IDE (or spurious)
 */

#include "idt.h"   /* for interrupt_frame_t */

#ifdef __cplusplus
extern "C" {
#endif

/* Function pointer type for an IRQ handler */
typedef void (*irq_handler_t)(interrupt_frame_t *frame);

/* Register a handler for the given IRQ line (0–15) */
void irq_register(uint8_t irq, irq_handler_t handler);

/* Remove the handler for the given IRQ line */
void irq_unregister(uint8_t irq);

/* Send End-Of-Interrupt to PIC (called at end of every IRQ handler) */
void irq_eoi(uint8_t irq);

/* Port I/O helpers used by idt.c and irq.c
 * (kept here so both files can include this one header) */
static inline void outb_asm(uint16_t port, uint8_t val) {
    __asm__ volatile ("outb %1, %0" : : "dN"(port), "a"(val));
}

static inline uint8_t inb_asm(uint16_t port) {
    uint8_t ret;
    __asm__ volatile ("inb %1, %0" : "=a"(ret) : "dN"(port));
    return ret;
}

#ifdef __cplusplus
}
#endif

#endif /* IRQ_H */
