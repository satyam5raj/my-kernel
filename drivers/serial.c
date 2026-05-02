/*
 * drivers/serial.c — UART (COM1) serial driver
 *
 * A UART (Universal Asynchronous Receiver/Transmitter) is the hardware
 * that drives RS-232 serial ports. On a PC, COM1 is at base I/O port 0x3F8
 * and is connected to IRQ4 (though we don't use interrupts here — we poll).
 *
 * We configure it for: 115200 baud, 8 data bits, No parity, 1 stop bit (8N1).
 * That matches QEMU's -serial stdio default, so output appears in your
 * terminal when you run: qemu-system-i386 -serial stdio ...
 */

#include "serial.h"

/* -------------------------------------------------------------------------
 * COM1 base I/O port and register offsets
 * All offsets are added to COM1_BASE.
 * The meaning of each register changes depending on the DLAB bit (see below).
 * ------------------------------------------------------------------------- */
#define COM1_BASE           0x3F8

#define UART_DATA           (COM1_BASE + 0)   /* TX/RX data register */
#define UART_INT_ENABLE     (COM1_BASE + 1)   /* Interrupt enable register */
#define UART_BAUD_LOW       (COM1_BASE + 0)   /* Baud rate low byte  (DLAB=1) */
#define UART_BAUD_HIGH      (COM1_BASE + 1)   /* Baud rate high byte (DLAB=1) */
#define UART_FIFO_CTRL      (COM1_BASE + 2)   /* FIFO control register */
#define UART_LINE_CTRL      (COM1_BASE + 3)   /* Line control register (has DLAB) */
#define UART_MODEM_CTRL     (COM1_BASE + 4)   /* Modem control register */
#define UART_LINE_STATUS    (COM1_BASE + 5)   /* Line status register */

/* Line status register bits */
#define LSR_DATA_READY      0x01   /* Bit 0: received data waiting to be read */
#define LSR_TX_EMPTY        0x20   /* Bit 5: transmit buffer empty (OK to write) */

/* Baud rate divisor for 115200 baud:
 * The UART clock is 1.8432 MHz. Divisor = clock / (16 × baud)
 * = 1843200 / (16 × 115200) = 1 */
#define BAUD_115200_DIVISOR 1

/* -------------------------------------------------------------------------
 * Port I/O helpers (same as vga.c — we keep them local to avoid a shared dep)
 * ------------------------------------------------------------------------- */
static inline void outb(uint16_t port, uint8_t val) {
    __asm__ volatile ("outb %1, %0" : : "dN"(port), "a"(val));
}

static inline uint8_t inb(uint16_t port) {
    uint8_t ret;
    __asm__ volatile ("inb %1, %0" : "=a"(ret) : "dN"(port));
    return ret;
}

/* -------------------------------------------------------------------------
 * serial_init — configure COM1
 *
 * Programming sequence (from the 16550 UART datasheet):
 *   1. Disable all interrupts (we poll instead).
 *   2. Set DLAB=1 so writes to registers 0 and 1 set the baud divisor.
 *   3. Write the divisor low and high bytes.
 *   4. Clear DLAB; configure 8N1 framing.
 *   5. Enable and reset the FIFO (64-byte buffer reduces polling overhead).
 *   6. Enable DTR/RTS for loopback test compatibility.
 * ------------------------------------------------------------------------- */
void serial_init(void) {
    /* Step 1: Disable interrupts */
    outb(UART_INT_ENABLE, 0x00);

    /* Step 2: Enable Divisor Latch Access Bit (DLAB) */
    outb(UART_LINE_CTRL, 0x80);

    /* Step 3: Set baud rate divisor = 1 → 115200 baud */
    outb(UART_BAUD_LOW,  (uint8_t)(BAUD_115200_DIVISOR & 0xFF));
    outb(UART_BAUD_HIGH, (uint8_t)(BAUD_115200_DIVISOR >> 8));

    /* Step 4: Clear DLAB; set 8 data bits, no parity, 1 stop bit (0x03 = 8N1) */
    outb(UART_LINE_CTRL, 0x03);

    /* Step 5: Enable FIFO, clear TX and RX queues, set 14-byte trigger level */
    outb(UART_FIFO_CTRL, 0xC7);

    /* Step 6: Assert DTR and RTS (standard modem control signals) */
    outb(UART_MODEM_CTRL, 0x03);
}

/* -------------------------------------------------------------------------
 * serial_putchar — send one character, poll until transmit buffer is empty
 * ------------------------------------------------------------------------- */
void serial_putchar(char c) {
    /* Convert \n to \r\n so terminals display new lines correctly */
    if (c == '\n') {
        serial_putchar('\r');
    }

    /* Spin-wait until the transmit holding register is empty (THRE bit) */
    while (!(inb(UART_LINE_STATUS) & LSR_TX_EMPTY));

    /* Write the character to the UART data register */
    outb(UART_DATA, (uint8_t)c);
}

/* -------------------------------------------------------------------------
 * serial_puts — write a null-terminated string to COM1
 * ------------------------------------------------------------------------- */
void serial_puts(const char *s) {
    while (*s) serial_putchar(*s++);
}

/* -------------------------------------------------------------------------
 * serial_received — return 1 if a character is waiting in the receive buffer
 * ------------------------------------------------------------------------- */
int serial_received(void) {
    return (inb(UART_LINE_STATUS) & LSR_DATA_READY) ? 1 : 0;
}

/* -------------------------------------------------------------------------
 * serial_getchar — read one character from COM1 (blocking)
 * ------------------------------------------------------------------------- */
char serial_getchar(void) {
    while (!serial_received());             /* Wait for data */
    return (char)inb(UART_DATA);           /* Read the byte */
}
