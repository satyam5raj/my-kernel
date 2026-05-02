/*
 * drivers/timer.c — PIT 8253/8254 timer driver
 *
 * The PIT has three channels. We program Channel 0 in "Mode 3"
 * (square wave generator) to generate a periodic IRQ0.
 *
 * Programming the PIT:
 *   1. Write to the Mode/Command register (port 0x43) to select the channel,
 *      access mode (lobyte/hibyte), and operating mode.
 *   2. Write the 16-bit divisor: low byte first, then high byte.
 */

#include "timer.h"
#include "../arch/x86/irq.h"
#include "../arch/x86/idt.h"
#include "../lib/printf.h"

/* PIT I/O ports */
#define PIT_CHANNEL0   0x40   /* Channel 0 data port (IRQ0) */
#define PIT_CHANNEL1   0x41   /* Channel 1 (DRAM refresh, obsolete) */
#define PIT_CHANNEL2   0x42   /* Channel 2 (PC speaker) */
#define PIT_CMD        0x43   /* Mode/Command register (write-only) */

/* PIT base frequency in Hz */
#define PIT_FREQUENCY  1193182

/* -------------------------------------------------------------------------
 * Driver state
 * ------------------------------------------------------------------------- */
static uint64_t tick_count = 0;   /* Total ticks since boot */
static uint32_t ticks_per_sec = 0;

/* -------------------------------------------------------------------------
 * timer_irq_handler — called on every PIT tick (IRQ0)
 * ------------------------------------------------------------------------- */
static void timer_irq_handler(interrupt_frame_t *frame) {
    (void)frame;  /* Unused in this handler */
    tick_count++;

    /* In a later phase this will call scheduler_tick() to preempt processes */
}

/* -------------------------------------------------------------------------
 * timer_init — program the PIT to fire at `hz` interrupts per second
 * ------------------------------------------------------------------------- */
void timer_init(uint32_t hz) {
    ticks_per_sec = hz;
    uint32_t divisor = PIT_FREQUENCY / hz;

    /*
     * Mode/Command byte: 0x36
     *   Bits 7-6: 00 = select channel 0
     *   Bits 5-4: 11 = access mode: lobyte then hibyte
     *   Bits 3-1: 011 = mode 3 (square wave)
     *   Bit 0:    0   = binary counting (not BCD)
     */
    outb_asm(PIT_CMD, 0x36);

    /* Write divisor: low byte first, then high byte */
    outb_asm(PIT_CHANNEL0, (uint8_t)(divisor & 0xFF));
    outb_asm(PIT_CHANNEL0, (uint8_t)((divisor >> 8) & 0xFF));

    /* Register our C handler for IRQ0 */
    irq_register(0, timer_irq_handler);

    kprintf("[TIMER] PIT initialised at %u Hz (divisor=%u)\n", hz, divisor);
}

uint64_t timer_ticks(void) {
    return tick_count;
}

uint32_t timer_ms(void) {
    if (!ticks_per_sec) return 0;
    return (uint32_t)((tick_count * 1000) / ticks_per_sec);
}

/*
 * timer_sleep — busy-wait for `ms` milliseconds
 * Phase 0 implementation: just spin. Phase 3+ will block the process.
 */
void timer_sleep(uint32_t ms) {
    uint64_t end = tick_count + (uint64_t)(ms * ticks_per_sec / 1000);
    while (tick_count < end) {
        __asm__ volatile ("hlt");  /* Idle until the next interrupt */
    }
}
