/*
 * arch/x86/irq.c — Hardware IRQ dispatch
 *
 * isr.asm calls isr_handler() for exceptions and irq_handler() for hardware
 * IRQs. irq_handler() looks up the registered C handler and calls it,
 * then sends End-Of-Interrupt to the PIC so future IRQs can arrive.
 */

#include "irq.h"
#include "idt.h"
#include "../../lib/printf.h"

/* Exception names for pretty panic messages */
static const char *exception_messages[] = {
    "Division By Zero",          /* 0 */
    "Debug",                     /* 1 */
    "Non-Maskable Interrupt",    /* 2 */
    "Breakpoint",                /* 3 */
    "Overflow",                  /* 4 */
    "Bound Range Exceeded",      /* 5 */
    "Invalid Opcode",            /* 6 */
    "Device Not Available",      /* 7 */
    "Double Fault",              /* 8 */
    "Coprocessor Segment",       /* 9 */
    "Invalid TSS",               /* 10 */
    "Segment Not Present",       /* 11 */
    "Stack-Segment Fault",       /* 12 */
    "General Protection Fault",  /* 13 */
    "Page Fault",                /* 14 */
    "Reserved",                  /* 15 */
    "x87 FPU Exception",         /* 16 */
    "Alignment Check",           /* 17 */
    "Machine Check",             /* 18 */
    "SIMD Float Exception",      /* 19 */
    "Virtualisation Exception",  /* 20 */
    "Reserved","Reserved","Reserved","Reserved","Reserved",
    "Reserved","Reserved","Reserved","Reserved",
    "Security Exception",        /* 30 */
    "Reserved"                   /* 31 */
};

/* Table of registered IRQ handlers — one per IRQ line (0–15) */
static irq_handler_t irq_handlers[16];

/* -------------------------------------------------------------------------
 * irq_register / irq_unregister — install or remove a handler
 * ------------------------------------------------------------------------- */
void irq_register(uint8_t irq, irq_handler_t handler) {
    if (irq < 16) irq_handlers[irq] = handler;
}

void irq_unregister(uint8_t irq) {
    if (irq < 16) irq_handlers[irq] = 0;
}

/* -------------------------------------------------------------------------
 * irq_eoi — send End-Of-Interrupt signal to the PIC
 *
 * Without this, the PIC will never send another interrupt on that line.
 * For IRQ 8–15 (slave PIC), we must notify BOTH the slave AND master.
 * ------------------------------------------------------------------------- */
void irq_eoi(uint8_t irq) {
    if (irq >= 8) {
        outb_asm(0xA0, 0x20);   /* EOI to slave PIC */
    }
    outb_asm(0x20, 0x20);       /* EOI to master PIC */
}

/* -------------------------------------------------------------------------
 * isr_handler — called by every ISR trampoline for EXCEPTIONS (0–31)
 *
 * Most exceptions that reach this function indicate a kernel bug.
 * The page fault handler (14) is the exception — in a later phase it
 * will be replaced with a proper demand-paging handler.
 * ------------------------------------------------------------------------- */
void isr_handler(interrupt_frame_t *frame) {
    if (frame->int_no < 32) {
        /* Print a crash dump and halt */
        kprintf("\n*** KERNEL EXCEPTION ***\n");
        kprintf("Exception %u: %s\n", frame->int_no,
                exception_messages[frame->int_no]);
        kprintf("Error code: 0x%08x\n", frame->err_code);
        kprintf("EIP: 0x%08x  CS: 0x%04x  EFLAGS: 0x%08x\n",
                frame->eip, frame->cs, frame->eflags);
        kprintf("EAX: 0x%08x  EBX: 0x%08x  ECX: 0x%08x  EDX: 0x%08x\n",
                frame->eax, frame->ebx, frame->ecx, frame->edx);
        kprintf("ESI: 0x%08x  EDI: 0x%08x  EBP: 0x%08x\n",
                frame->esi, frame->edi, frame->ebp);

        /* Page fault: CR2 holds the faulting virtual address */
        if (frame->int_no == 14) {
            uint32_t cr2;
            __asm__ volatile ("mov %%cr2, %0" : "=r"(cr2));
            kprintf("Page fault address: 0x%08x\n", cr2);
        }

        kprintf("System halted.\n");
        __asm__ volatile ("cli; hlt");
        for(;;);
    }
}

/* -------------------------------------------------------------------------
 * irq_handler — called by every IRQ trampoline for HARDWARE IRQs (32–47)
 * ------------------------------------------------------------------------- */
void irq_handler(interrupt_frame_t *frame) {
    /* Convert vector number to IRQ line (vector 32 = IRQ 0) */
    uint8_t irq = (uint8_t)(frame->int_no - 32);

    /* Detect spurious IRQ 7 (master PIC) and IRQ 15 (slave PIC).
     * The PIC sometimes fires a phantom IRQ when the interrupt line
     * is briefly asserted. We can detect it by reading the In-Service
     * Register (ISR) of the PIC.
     * For simplicity we just ignore them here without sending EOI. */
    if (irq == 7) {
        uint8_t isr = 0;
        outb_asm(0x20, 0x0B);  /* OCW3: read ISR */
        isr = inb_asm(0x20);
        if (!(isr & 0x80)) return;  /* Spurious — no EOI */
    }
    if (irq == 15) {
        uint8_t isr = 0;
        outb_asm(0xA0, 0x0B);
        isr = inb_asm(0xA0);
        if (!(isr & 0x80)) {
            outb_asm(0x20, 0x20);  /* Only master EOI for spurious slave */
            return;
        }
    }

    /* Dispatch to the registered handler if one exists */
    if (irq_handlers[irq]) {
        irq_handlers[irq](frame);
    }

    /* Always send EOI at the end so the PIC can send more interrupts */
    irq_eoi(irq);
}
