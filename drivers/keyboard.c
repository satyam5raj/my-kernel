/*
 * drivers/keyboard.c — PS/2 keyboard driver
 *
 * This driver handles IRQ1, reads scan codes from port 0x60,
 * translates them to ASCII using lookup tables, and stores
 * printable characters in a ring buffer.
 *
 * We only support a US QWERTY layout for simplicity.
 * Supported special keys: Shift, Caps Lock, Backspace, Enter, Tab.
 */

#include "keyboard.h"
#include "../arch/x86/irq.h"
#include "../arch/x86/idt.h"
#include "../lib/printf.h"

/* -------------------------------------------------------------------------
 * PS/2 keyboard I/O port
 * ------------------------------------------------------------------------- */
#define KBD_DATA_PORT  0x60   /* Read scan codes, write commands */

/* -------------------------------------------------------------------------
 * Scan code → ASCII tables (PS/2 Set 1)
 *
 * Index = scan code byte. Value = ASCII character.
 * 0 = non-printable key (shift, ctrl, etc.).
 * Two tables: normal and shifted (uppercase / symbols).
 * ------------------------------------------------------------------------- */
static const char sc_normal[128] = {
    /* 0x00 */ 0,
    /* 0x01 */ 0,     /* Escape */
    /* 0x02 */ '1', '2', '3', '4', '5', '6', '7', '8', '9', '0',
    /* 0x0C */ '-', '=',
    /* 0x0E */ '\b',  /* Backspace */
    /* 0x0F */ '\t',  /* Tab */
    /* 0x10 */ 'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p', '[', ']',
    /* 0x1C */ '\n',  /* Enter */
    /* 0x1D */ 0,     /* Left Ctrl */
    /* 0x1E */ 'a', 's', 'd', 'f', 'g', 'h', 'j', 'k', 'l', ';', '\'',
    /* 0x29 */ '`',
    /* 0x2A */ 0,     /* Left Shift */
    /* 0x2B */ '\\',
    /* 0x2C */ 'z', 'x', 'c', 'v', 'b', 'n', 'm', ',', '.', '/',
    /* 0x36 */ 0,     /* Right Shift */
    /* 0x37 */ '*',   /* Keypad * */
    /* 0x38 */ 0,     /* Left Alt */
    /* 0x39 */ ' ',   /* Space */
    /* 0x3A */ 0,     /* Caps Lock */
    /* 0x3B-0x44 = F1-F10 */ 0,0,0,0,0,0,0,0,0,0,
    /* 0x45 */ 0,     /* Num Lock */
    /* 0x46 */ 0,     /* Scroll Lock */
    /* 0x47-0x53 = keypad */ 0,0,0,0,0,0,0,0,0,0,0,0,0
};

static const char sc_shifted[128] = {
    0, 0,
    '!', '@', '#', '$', '%', '^', '&', '*', '(', ')',
    '_', '+',
    '\b', '\t',
    'Q', 'W', 'E', 'R', 'T', 'Y', 'U', 'I', 'O', 'P', '{', '}',
    '\n', 0,
    'A', 'S', 'D', 'F', 'G', 'H', 'J', 'K', 'L', ':', '"',
    '~', 0,
    '|',
    'Z', 'X', 'C', 'V', 'B', 'N', 'M', '<', '>', '?',
    0, '*', 0, ' ', 0,
    0,0,0,0,0,0,0,0,0,0,    /* F1-F10 */
    0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0
};

/* -------------------------------------------------------------------------
 * Ring buffer for typed characters
 * Size must be a power of 2 for the modulo-mask trick.
 * ------------------------------------------------------------------------- */
#define KBD_BUF_SIZE  256
#define KBD_BUF_MASK  (KBD_BUF_SIZE - 1)

static char    kbd_buf[KBD_BUF_SIZE];
static uint8_t kbd_head = 0;   /* Next position to write */
static uint8_t kbd_tail = 0;   /* Next position to read */

/* Modifier key state */
static int shift_pressed = 0;
static int caps_lock_on  = 0;

/* -------------------------------------------------------------------------
 * kbd_buf_push / kbd_buf_pop — ring buffer operations
 * ------------------------------------------------------------------------- */
static void kbd_buf_push(char c) {
    uint8_t next = (kbd_head + 1) & KBD_BUF_MASK;
    if (next != kbd_tail) {    /* Only push if buffer is not full */
        kbd_buf[kbd_head] = c;
        kbd_head = next;
    }
}

/* -------------------------------------------------------------------------
 * keyboard_irq_handler — called on every IRQ1 (key press/release)
 * ------------------------------------------------------------------------- */
static void keyboard_irq_handler(interrupt_frame_t *frame) {
    (void)frame;

    /* Read the scan code from the keyboard data port */
    uint8_t scancode = inb_asm(KBD_DATA_PORT);

    /* Key RELEASE: bit 7 is set. Extract the actual scan code. */
    if (scancode & 0x80) {
        uint8_t key = scancode & 0x7F;
        if (key == 0x2A || key == 0x36) shift_pressed = 0;  /* Shift release */
        return;  /* Ignore release events for now */
    }

    /* Key PRESS */

    /* Handle modifier keys */
    if (scancode == 0x2A || scancode == 0x36) {
        shift_pressed = 1;
        return;
    }
    if (scancode == 0x3A) {
        caps_lock_on = !caps_lock_on;  /* Toggle Caps Lock */
        return;
    }

    /* Translate scan code to ASCII */
    char c = 0;
    if (scancode < 128) {
        if (shift_pressed) {
            c = sc_shifted[scancode];
        } else {
            c = sc_normal[scancode];
            /* Apply Caps Lock to letters only */
            if (caps_lock_on && c >= 'a' && c <= 'z') c -= 32;
        }
    }

    /* Push printable and control characters into the buffer */
    if (c) {
        kbd_buf_push(c);
    }
}

/* -------------------------------------------------------------------------
 * keyboard_init — register the IRQ1 handler
 * ------------------------------------------------------------------------- */
void keyboard_init(void) {
    irq_register(1, keyboard_irq_handler);
    kprintf("[KBD] PS/2 keyboard driver initialised.\n");
}

/* -------------------------------------------------------------------------
 * keyboard_available — non-blocking check
 * ------------------------------------------------------------------------- */
int keyboard_available(void) {
    return kbd_head != kbd_tail;
}

/* -------------------------------------------------------------------------
 * keyboard_getchar — blocking read of one character
 * ------------------------------------------------------------------------- */
char keyboard_getchar(void) {
    /* Busy-wait with HLT to keep CPU idle between ticks */
    while (!keyboard_available()) {
        __asm__ volatile ("sti; hlt");
    }
    char c = kbd_buf[kbd_tail];
    kbd_tail = (kbd_tail + 1) & KBD_BUF_MASK;
    return c;
}
