#ifndef SERIAL_H
#define SERIAL_H

/*
 * drivers/serial.h — UART serial port driver declarations
 *
 * The serial port (COM1) is invaluable for debugging because:
 *   - It works before VGA is initialised
 *   - QEMU can redirect it to your terminal with: -serial stdio
 *   - Output survives kernel crashes that corrupt the VGA buffer
 *
 * We use COM1 at the standard base address 0x3F8 at 115200 baud.
 */

#include "../include/stdint.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Initialise COM1: set baud rate, 8N1 framing, enable FIFO */
void serial_init(void);

/* Write a single character to COM1 (blocks until UART is ready) */
void serial_putchar(char c);

/* Write a null-terminated string to COM1 */
void serial_puts(const char *s);

/* Check if a character is waiting to be read (non-blocking) */
int  serial_received(void);

/* Read one character from COM1 (blocks until data arrives) */
char serial_getchar(void);

#ifdef __cplusplus
}
#endif

#endif /* SERIAL_H */
