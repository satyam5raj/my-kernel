/*
 * arch/x86/idt.c — Interrupt Descriptor Table setup
 *
 * Builds 256 gate descriptors pointing to the ISR trampolines in isr.asm,
 * then loads the table with LIDT.
 */

#include "idt.h"
#include "irq.h"
#include "../../lib/string.h"

/* The IDT array: 256 × 8-byte descriptors = 2048 bytes */
static idt_entry_t idt[256];
static idt_ptr_t   idt_ptr;

/* -------------------------------------------------------------------------
 * ISR trampoline entry points declared in isr.asm.
 * There are 256 of them — one per interrupt vector.
 * isr.asm defines isr0..isr47 (exceptions + IRQ remapped range).
 * The rest are handled by a generic stub.
 * ------------------------------------------------------------------------- */
extern void isr0 (void); extern void isr1 (void); extern void isr2 (void);
extern void isr3 (void); extern void isr4 (void); extern void isr5 (void);
extern void isr6 (void); extern void isr7 (void); extern void isr8 (void);
extern void isr9 (void); extern void isr10(void); extern void isr11(void);
extern void isr12(void); extern void isr13(void); extern void isr14(void);
extern void isr15(void); extern void isr16(void); extern void isr17(void);
extern void isr18(void); extern void isr19(void); extern void isr20(void);
extern void isr21(void); extern void isr22(void); extern void isr23(void);
extern void isr24(void); extern void isr25(void); extern void isr26(void);
extern void isr27(void); extern void isr28(void); extern void isr29(void);
extern void isr30(void); extern void isr31(void);

/* Hardware IRQ trampolines (remapped to vectors 32–47) */
extern void irq0 (void); extern void irq1 (void); extern void irq2 (void);
extern void irq3 (void); extern void irq4 (void); extern void irq5 (void);
extern void irq6 (void); extern void irq7 (void); extern void irq8 (void);
extern void irq9 (void); extern void irq10(void); extern void irq11(void);
extern void irq12(void); extern void irq13(void); extern void irq14(void);
extern void irq15(void);

/* System call trampoline (int 0x80) */
extern void isr128(void);

/* -------------------------------------------------------------------------
 * idt_set_gate — write one descriptor into the IDT
 * ------------------------------------------------------------------------- */
void idt_set_gate(uint8_t n, uint32_t handler, uint8_t flags) {
    idt[n].offset_low  = (uint16_t)(handler & 0xFFFF);
    idt[n].selector    = 0x08;            /* Always kernel code segment */
    idt[n].zero        = 0;
    idt[n].type_attr   = flags;
    idt[n].offset_high = (uint16_t)((handler >> 16) & 0xFFFF);
}

/* -------------------------------------------------------------------------
 * idt_install — build the IDT, remap the PIC, and load IDTR
 * ------------------------------------------------------------------------- */
void idt_install(void) {
    /* Zero the entire IDT first */
    memset(idt, 0, sizeof(idt));

    /* Set up the IDT pointer for LIDT */
    idt_ptr.limit = (uint16_t)(sizeof(idt) - 1);
    idt_ptr.base  = (uint32_t)idt;

    /* -----------------------------------------------------------------------
     * Remap the 8259 PIC (Programmable Interrupt Controller)
     *
     * The BIOS maps hardware IRQs 0-7 to interrupt vectors 8-15, which
     * OVERLAP with the CPU exception vectors (0-31). We must remap them.
     * We send the PIC an "Initialisation Command Word" (ICW) sequence
     * to move:
     *   Master PIC: IRQ 0-7  → vectors 0x20-0x27 (32-39)
     *   Slave  PIC: IRQ 8-15 → vectors 0x28-0x2F (40-47)
     * ----------------------------------------------------------------------- */
    /* Master PIC ports: command=0x20, data=0x21 */
    /* Slave  PIC ports: command=0xA0, data=0xA1 */

    /* ICW1: start initialization, edge triggered, ICW4 needed */
    outb_asm(0x20, 0x11);
    outb_asm(0xA0, 0x11);

    /* ICW2: vector offsets */
    outb_asm(0x21, 0x20);   /* Master: IRQ0 → vector 32 */
    outb_asm(0xA1, 0x28);   /* Slave:  IRQ8 → vector 40 */

    /* ICW3: master/slave wiring (master has slave on IR2, slave ID=2) */
    outb_asm(0x21, 0x04);
    outb_asm(0xA1, 0x02);

    /* ICW4: 8086/88 mode (not MCS-80/85) */
    outb_asm(0x21, 0x01);
    outb_asm(0xA1, 0x01);

    /* OCW1: unmask all IRQs (mask=0 means enabled) */
    outb_asm(0x21, 0x00);
    outb_asm(0xA1, 0x00);

    /* -----------------------------------------------------------------------
     * Install exception handlers (vectors 0–31)
     * Flags 0x8E = Present + DPL=0 + Interrupt Gate (disables interrupts)
     * ----------------------------------------------------------------------- */
    idt_set_gate( 0, (uint32_t)isr0,  0x8E);
    idt_set_gate( 1, (uint32_t)isr1,  0x8E);
    idt_set_gate( 2, (uint32_t)isr2,  0x8E);
    idt_set_gate( 3, (uint32_t)isr3,  0x8E);
    idt_set_gate( 4, (uint32_t)isr4,  0x8E);
    idt_set_gate( 5, (uint32_t)isr5,  0x8E);
    idt_set_gate( 6, (uint32_t)isr6,  0x8E);
    idt_set_gate( 7, (uint32_t)isr7,  0x8E);
    idt_set_gate( 8, (uint32_t)isr8,  0x8E);
    idt_set_gate( 9, (uint32_t)isr9,  0x8E);
    idt_set_gate(10, (uint32_t)isr10, 0x8E);
    idt_set_gate(11, (uint32_t)isr11, 0x8E);
    idt_set_gate(12, (uint32_t)isr12, 0x8E);
    idt_set_gate(13, (uint32_t)isr13, 0x8E);
    idt_set_gate(14, (uint32_t)isr14, 0x8E);
    idt_set_gate(15, (uint32_t)isr15, 0x8E);
    idt_set_gate(16, (uint32_t)isr16, 0x8E);
    idt_set_gate(17, (uint32_t)isr17, 0x8E);
    idt_set_gate(18, (uint32_t)isr18, 0x8E);
    idt_set_gate(19, (uint32_t)isr19, 0x8E);
    idt_set_gate(20, (uint32_t)isr20, 0x8E);
    idt_set_gate(21, (uint32_t)isr21, 0x8E);
    idt_set_gate(22, (uint32_t)isr22, 0x8E);
    idt_set_gate(23, (uint32_t)isr23, 0x8E);
    idt_set_gate(24, (uint32_t)isr24, 0x8E);
    idt_set_gate(25, (uint32_t)isr25, 0x8E);
    idt_set_gate(26, (uint32_t)isr26, 0x8E);
    idt_set_gate(27, (uint32_t)isr27, 0x8E);
    idt_set_gate(28, (uint32_t)isr28, 0x8E);
    idt_set_gate(29, (uint32_t)isr29, 0x8E);
    idt_set_gate(30, (uint32_t)isr30, 0x8E);
    idt_set_gate(31, (uint32_t)isr31, 0x8E);

    /* Install hardware IRQ handlers (vectors 32–47) */
    idt_set_gate(32, (uint32_t)irq0,  0x8E);
    idt_set_gate(33, (uint32_t)irq1,  0x8E);
    idt_set_gate(34, (uint32_t)irq2,  0x8E);
    idt_set_gate(35, (uint32_t)irq3,  0x8E);
    idt_set_gate(36, (uint32_t)irq4,  0x8E);
    idt_set_gate(37, (uint32_t)irq5,  0x8E);
    idt_set_gate(38, (uint32_t)irq6,  0x8E);
    idt_set_gate(39, (uint32_t)irq7,  0x8E);
    idt_set_gate(40, (uint32_t)irq8,  0x8E);
    idt_set_gate(41, (uint32_t)irq9,  0x8E);
    idt_set_gate(42, (uint32_t)irq10, 0x8E);
    idt_set_gate(43, (uint32_t)irq11, 0x8E);
    idt_set_gate(44, (uint32_t)irq12, 0x8E);
    idt_set_gate(45, (uint32_t)irq13, 0x8E);
    idt_set_gate(46, (uint32_t)irq14, 0x8E);
    idt_set_gate(47, (uint32_t)irq15, 0x8E);

    /* System call gate (int 0x80) — DPL=3 so user code can call it */
    idt_set_gate(0x80, (uint32_t)isr128, 0xEE);

    /* Load the IDT pointer into the CPU's IDTR register */
    __asm__ volatile ("lidt %0" : : "m"(idt_ptr));
}
