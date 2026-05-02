/*
 * drivers/vga.c — VGA text mode driver
 *
 * VGA text mode is the simplest way to display text on a PC.
 * The hardware places a 80×25 grid of character+colour cells directly
 * in physical memory at 0xB8000. Writing to that memory address updates
 * the display instantly — no GPU, no DMA, no interrupts required.
 *
 * Port I/O to 0x3D4/0x3D5 moves the blinking hardware cursor.
 */

#include "vga.h"
#include "../include/stdint.h"

/* -------------------------------------------------------------------------
 * VGA hardware constants
 * ------------------------------------------------------------------------- */
#define VGA_WIDTH       80      /* columns */
#define VGA_HEIGHT      25      /* rows */

/* Physical address of VGA text buffer — identity-mapped in the kernel */
#define VGA_MEMORY      ((volatile uint16_t *)0xB8000)

/* CRTC I/O ports for cursor control */
#define VGA_CRTC_INDEX  0x3D4   /* write an index byte here to select register */
#define VGA_CRTC_DATA   0x3D5   /* then read/write the selected register here */

/* CRTC register indices for cursor position */
#define VGA_CRTC_CURSOR_HIGH  14   /* upper 8 bits of linear cursor position */
#define VGA_CRTC_CURSOR_LOW   15   /* lower 8 bits */

/* -------------------------------------------------------------------------
 * Driver state (static = private to this file)
 * ------------------------------------------------------------------------- */
static int     cursor_col  = 0;     /* Current column (0-based) */
static int     cursor_row  = 0;     /* Current row (0-based) */
static uint8_t cur_attr    = 0;     /* Current attribute byte */

/* -------------------------------------------------------------------------
 * Hardware port I/O helpers
 * The `outb` instruction writes a byte to an I/O port.
 * `inb` reads a byte from an I/O port.
 * These must be inline assembly because C has no I/O port operations.
 * ------------------------------------------------------------------------- */
static inline void outb(uint16_t port, uint8_t value) {
    __asm__ volatile ("outb %1, %0" : : "dN"(port), "a"(value));
}

static inline uint8_t inb(uint16_t port) {
    uint8_t ret;
    __asm__ volatile ("inb %1, %0" : "=a"(ret) : "dN"(port));
    return ret;
}

/* -------------------------------------------------------------------------
 * vga_set_cursor — move the blinking hardware cursor to (col, row)
 *
 * The CRTC expects a LINEAR position: pos = row * VGA_WIDTH + col.
 * We send the high byte and low byte to separate CRTC registers.
 * ------------------------------------------------------------------------- */
void vga_set_cursor(int col, int row) {
    uint16_t pos = (uint16_t)(row * VGA_WIDTH + col);

    /* Write high byte */
    outb(VGA_CRTC_INDEX, VGA_CRTC_CURSOR_HIGH);
    outb(VGA_CRTC_DATA,  (uint8_t)(pos >> 8));

    /* Write low byte */
    outb(VGA_CRTC_INDEX, VGA_CRTC_CURSOR_LOW);
    outb(VGA_CRTC_DATA,  (uint8_t)(pos & 0xFF));
}

/* -------------------------------------------------------------------------
 * vga_get_cursor — read hardware cursor position back from CRTC
 * ------------------------------------------------------------------------- */
void vga_get_cursor(int *col, int *row) {
    outb(VGA_CRTC_INDEX, VGA_CRTC_CURSOR_HIGH);
    uint16_t pos = (uint16_t)(inb(VGA_CRTC_DATA) << 8);
    outb(VGA_CRTC_INDEX, VGA_CRTC_CURSOR_LOW);
    pos |= inb(VGA_CRTC_DATA);

    *row = pos / VGA_WIDTH;
    *col = pos % VGA_WIDTH;
}

/* -------------------------------------------------------------------------
 * vga_clear — fill the entire screen with space characters
 * ------------------------------------------------------------------------- */
void vga_clear(void) {
    uint16_t blank = (uint16_t)((cur_attr << 8) | ' ');
    for (int i = 0; i < VGA_WIDTH * VGA_HEIGHT; i++) {
        VGA_MEMORY[i] = blank;
    }
    cursor_col = 0;
    cursor_row = 0;
    vga_set_cursor(0, 0);
}

/* -------------------------------------------------------------------------
 * vga_set_color — change the foreground and background colour
 * ------------------------------------------------------------------------- */
void vga_set_color(vga_color_t fg, vga_color_t bg) {
    cur_attr = VGA_ATTR(fg, bg);
}

/* -------------------------------------------------------------------------
 * vga_scroll — scroll the screen up by one line
 *
 * Called automatically when the cursor moves past the last row.
 * We copy each row to the row above it, then clear the bottom row.
 * ------------------------------------------------------------------------- */
static void vga_scroll(void) {
    /* Move every row up by one: row[i] = row[i+1] */
    for (int row = 0; row < VGA_HEIGHT - 1; row++) {
        for (int col = 0; col < VGA_WIDTH; col++) {
            VGA_MEMORY[row * VGA_WIDTH + col] =
                VGA_MEMORY[(row + 1) * VGA_WIDTH + col];
        }
    }

    /* Clear the bottom row */
    uint16_t blank = (uint16_t)((cur_attr << 8) | ' ');
    for (int col = 0; col < VGA_WIDTH; col++) {
        VGA_MEMORY[(VGA_HEIGHT - 1) * VGA_WIDTH + col] = blank;
    }

    /* Move cursor to beginning of the last (now empty) row */
    cursor_row = VGA_HEIGHT - 1;
    cursor_col = 0;
}

/* -------------------------------------------------------------------------
 * vga_putchar_at — write character at exact grid position (no cursor update)
 * ------------------------------------------------------------------------- */
void vga_putchar_at(char c, uint8_t attr, int col, int row) {
    uint16_t entry = (uint16_t)((attr << 8) | (uint8_t)c);
    VGA_MEMORY[row * VGA_WIDTH + col] = entry;
}

/* -------------------------------------------------------------------------
 * vga_putchar — write character at current cursor, advance cursor
 *
 * Handles:
 *   '\n' — newline: move cursor to column 0 of next row
 *   '\r' — carriage return: move cursor to column 0 of same row
 *   '\t' — tab: advance to next 8-column boundary
 *   '\b' — backspace: move cursor one position left (destructive)
 * ------------------------------------------------------------------------- */
void vga_putchar(char c) {
    if (c == '\n') {
        cursor_col  = 0;
        cursor_row++;
    } else if (c == '\r') {
        cursor_col = 0;
    } else if (c == '\t') {
        /* Tab stop every 8 columns */
        cursor_col = (cursor_col + 8) & ~7;
    } else if (c == '\b') {
        /* Destructive backspace */
        if (cursor_col > 0) {
            cursor_col--;
            vga_putchar_at(' ', cur_attr, cursor_col, cursor_row);
        }
    } else {
        /* Normal printable character */
        vga_putchar_at(c, cur_attr, cursor_col, cursor_row);
        cursor_col++;

        /* Wrap at end of line */
        if (cursor_col >= VGA_WIDTH) {
            cursor_col = 0;
            cursor_row++;
        }
    }

    /* Scroll if we've gone past the last row */
    if (cursor_row >= VGA_HEIGHT) {
        vga_scroll();
    }

    /* Sync the hardware cursor blinking position */
    vga_set_cursor(cursor_col, cursor_row);
}

/* -------------------------------------------------------------------------
 * vga_init — initialise the VGA driver
 * This must be called before any vga_putchar() calls.
 * ------------------------------------------------------------------------- */
void vga_init(void) {
    cur_attr = VGA_ATTR(VGA_DEFAULT_FG, VGA_DEFAULT_BG);
    vga_clear();
}
