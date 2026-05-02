#ifndef VGA_H
#define VGA_H

/*
 * drivers/vga.h — VGA text mode driver declarations
 *
 * The VGA text buffer lives at physical address 0xB8000. In text mode the
 * screen is 80 columns × 25 rows. Each cell is 2 bytes:
 *   Byte 0: ASCII character code
 *   Byte 1: Attribute byte (background colour in bits 7-4, foreground in 3-0)
 *
 * We talk to the CRT Controller (CRTC) via I/O ports 0x3D4 (index) and
 * 0x3D5 (data) to move the hardware cursor.
 */

#include "../include/stdint.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ---- VGA colour constants (4-bit) ---- */
typedef enum {
    VGA_COLOR_BLACK         = 0,
    VGA_COLOR_BLUE          = 1,
    VGA_COLOR_GREEN         = 2,
    VGA_COLOR_CYAN          = 3,
    VGA_COLOR_RED           = 4,
    VGA_COLOR_MAGENTA       = 5,
    VGA_COLOR_BROWN         = 6,
    VGA_COLOR_LIGHT_GREY    = 7,
    VGA_COLOR_DARK_GREY     = 8,
    VGA_COLOR_LIGHT_BLUE    = 9,
    VGA_COLOR_LIGHT_GREEN   = 10,
    VGA_COLOR_LIGHT_CYAN    = 11,
    VGA_COLOR_LIGHT_RED     = 12,
    VGA_COLOR_LIGHT_MAGENTA = 13,
    VGA_COLOR_LIGHT_BROWN   = 14,   /* often called "yellow" */
    VGA_COLOR_WHITE         = 15,
} vga_color_t;

/* Build an attribute byte from foreground + background colours */
#define VGA_ATTR(fg, bg)  ((uint8_t)(((bg) << 4) | ((fg) & 0x0F)))

/* Default terminal colours */
#define VGA_DEFAULT_FG    VGA_COLOR_LIGHT_GREY
#define VGA_DEFAULT_BG    VGA_COLOR_BLACK

/* ---- Public API ---- */

/* Initialise VGA: clear screen, reset cursor, set default colours */
void vga_init(void);

/* Write a single character using current colour attributes */
void vga_putchar(char c);

/* Write a single character at a specific (col, row) position */
void vga_putchar_at(char c, uint8_t attr, int col, int row);

/* Change current text colour */
void vga_set_color(vga_color_t fg, vga_color_t bg);

/* Clear the entire screen */
void vga_clear(void);

/* Move the hardware cursor to (col, row) */
void vga_set_cursor(int col, int row);

/* Get current cursor position */
void vga_get_cursor(int *col, int *row);

#ifdef __cplusplus
}
#endif

#endif /* VGA_H */
