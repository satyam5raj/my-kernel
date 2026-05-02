#ifndef TIMER_H
#define TIMER_H

/*
 * drivers/timer.h — PIT (Programmable Interval Timer) driver declarations
 *
 * The Intel 8253/8254 PIT has three channels. We use Channel 0, which is
 * wired to IRQ0. We program it to fire at a regular frequency (e.g. 100 Hz
 * = once every 10 ms), giving the kernel a "heartbeat" for:
 *   - Preemptive scheduling: interrupt the current process every tick
 *   - Sleep/wait: put a process to sleep for N ticks
 *   - Timestamps: monotonically increasing tick counter
 *
 * The PIT input clock is 1.193182 MHz.
 * Divisor = 1193182 / desired_hz.
 */

#include "../include/stdint.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Initialise the PIT to fire at `hz` times per second */
void timer_init(uint32_t hz);

/* Get monotonic tick count since boot (one tick = 1/hz seconds) */
uint64_t timer_ticks(void);

/* Get milliseconds since boot */
uint32_t timer_ms(void);

/* Block the calling process for `ms` milliseconds (busy-wait in Phase 0) */
void timer_sleep(uint32_t ms);

#ifdef __cplusplus
}
#endif

#endif /* TIMER_H */
