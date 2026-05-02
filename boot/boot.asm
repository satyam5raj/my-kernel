; =============================================================================
; boot/boot.asm — Kernel entry point (Multiboot2)
;
; This is the VERY FIRST code that runs after GRUB loads our kernel.
; Responsibilities:
;   1. Declare a Multiboot2 header so GRUB recognises this as a kernel.
;   2. Set up an initial stack (the CPU has no stack after boot).
;   3. Call kmain() — the C++ kernel entry point.
;   4. Halt forever if kmain() ever returns (it shouldn't).
;
; GRUB leaves us in 32-bit protected mode with:
;   - EAX = 0x36D76289  (Multiboot2 magic, we can verify this)
;   - EBX = physical address of the Multiboot2 information structure
;   - A20 line enabled
;   - Interrupts DISABLED (we re-enable them ourselves after setup)
; =============================================================================

bits 32                     ; We are in 32-bit protected mode

; ---------------------------------------------------------------------------
; Multiboot2 Header
; GRUB scans the first 32 KiB of the kernel ELF for this magic sequence.
; It must be 64-bit aligned.
; ---------------------------------------------------------------------------
section .multiboot2
align 8

MULTIBOOT2_MAGIC    equ 0xE85250D6   ; Multiboot2 magic number
MULTIBOOT2_ARCH     equ 0            ; 0 = 32-bit protected mode (i386)

header_start:
    dd MULTIBOOT2_MAGIC                                   ; Magic
    dd MULTIBOOT2_ARCH                                    ; Architecture
    dd header_end - header_start                          ; Header length
    ; Checksum: magic + arch + length + checksum must equal 0 (mod 2^32)
    dd -(MULTIBOOT2_MAGIC + MULTIBOOT2_ARCH + (header_end - header_start))

    ; --- End tag (required, signals end of optional tags) ---
    dw 0    ; type  = 0 (end)
    dw 0    ; flags = 0
    dd 8    ; size  = 8 bytes
header_end:

; ---------------------------------------------------------------------------
; BSS: Kernel stack
; We reserve 16 KiB for the initial kernel stack. The stack grows DOWN,
; so stack_top is the address we load into ESP.
; ---------------------------------------------------------------------------
section .bss
align 16
stack_bottom:
    resb 16384          ; 16 KiB of stack space
stack_top:              ; ESP will point here initially

; ---------------------------------------------------------------------------
; Text: Kernel entry
; ---------------------------------------------------------------------------
section .text
global _start           ; Exported so the linker uses this as the entry point

_start:
    ; -----------------------------------------------------------------------
    ; Step 1: Set up the stack.
    ; Without this, any function call (including kmain) will crash because
    ; PUSH/POP/CALL/RET all use ESP.
    ; -----------------------------------------------------------------------
    mov esp, stack_top

    ; -----------------------------------------------------------------------
    ; Step 2: Pass Multiboot2 info to kmain().
    ; C calling convention: push arguments right-to-left before CALL.
    ;   kmain(uint32_t magic, multiboot2_info_t* mbi)
    ; EAX = magic value, EBX = pointer to Multiboot2 info structure.
    ; -----------------------------------------------------------------------
    push ebx            ; arg2: pointer to Multiboot2 info struct
    push eax            ; arg1: Multiboot2 magic number

    ; -----------------------------------------------------------------------
    ; Step 3: Call kmain().
    ; This is where the C++ kernel takes over.
    ; -----------------------------------------------------------------------
    extern kmain
    call kmain

    ; -----------------------------------------------------------------------
    ; Step 4: If kmain() returns (it should never), halt the CPU.
    ; CLI disables interrupts so we can't be woken by a timer tick.
    ; HLT suspends the CPU until the next interrupt — but since we just
    ; disabled interrupts, the CPU halts forever.
    ; -----------------------------------------------------------------------
    cli
.hang:
    hlt
    jmp .hang           ; Belt-and-suspenders: loop back just in case
