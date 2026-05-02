; =============================================================================
; arch/x86/isr.asm — Interrupt Service Routine trampolines
;
; When an interrupt fires, the CPU jumps to the address stored in the IDT
; entry for that vector. Each IDT entry points to one of the stubs below.
;
; WHY DO WE NEED TRAMPOLINES?
; ----------------------------
; We cannot point the IDT directly at a C function because:
;   1. The CPU leaves some state (interrupt number, error code) on the stack
;      in a non-uniform way — some exceptions push an error code, others don't.
;   2. We need to save ALL registers before calling C code (the C function
;      could clobber EAX, ECX, EDX per the calling convention).
;   3. We need to return with IRET (not RET) to restore EFLAGS and CS:EIP.
;
; HOW IT WORKS:
; -------------
;   - For exceptions WITHOUT an error code, we push a dummy 0.
;   - Push the interrupt number.
;   - Call the common handler (isr_common_stub or irq_common_stub).
;   - The common stub executes PUSHA, calls the C handler, POPA, then IRET.
;
; Each macro generates one labelled stub function. The label name (isr0,
; isr1, …) is declared global so idt.c can take its address.
; =============================================================================

bits 32
extern isr_handler       ; C function in irq.c
extern irq_handler       ; C function in irq.c

; ---------------------------------------------------------------------------
; Macro: ISR_NOERR — stub for exceptions that do NOT push an error code
; We push a dummy 0 so the stack layout is uniform for the C handler.
; ---------------------------------------------------------------------------
%macro ISR_NOERR 1
global isr%1
isr%1:
    cli                  ; Disable interrupts while handling
    push dword 0         ; Dummy error code
    push dword %1        ; Interrupt number
    jmp  isr_common_stub
%endmacro

; ---------------------------------------------------------------------------
; Macro: ISR_ERR — stub for exceptions that DO push an error code
; The CPU already pushed the error code, so we just push the number.
; ---------------------------------------------------------------------------
%macro ISR_ERR 1
global isr%1
isr%1:
    cli
    push dword %1        ; Interrupt number (error code already on stack)
    jmp  isr_common_stub
%endmacro

; ---------------------------------------------------------------------------
; Macro: IRQ — stub for hardware interrupts (IRQs)
; No error code, vector = IRQ_BASE + n (IRQ_BASE = 32)
; ---------------------------------------------------------------------------
%macro IRQ 2
global irq%1
irq%1:
    cli
    push dword 0         ; Dummy error code
    push dword %2        ; Vector number (32 + IRQ line)
    jmp  irq_common_stub
%endmacro

; ---------------------------------------------------------------------------
; CPU Exceptions 0–31
; Exceptions WITH error codes: 8, 10, 11, 12, 13, 14, 17, 30
; All others: no error code
; ---------------------------------------------------------------------------
ISR_NOERR  0    ; Divide-by-zero
ISR_NOERR  1    ; Debug
ISR_NOERR  2    ; Non-Maskable Interrupt
ISR_NOERR  3    ; Breakpoint (INT3)
ISR_NOERR  4    ; Overflow (INTO)
ISR_NOERR  5    ; Bound Range Exceeded
ISR_NOERR  6    ; Invalid Opcode
ISR_NOERR  7    ; Device Not Available (FPU)
ISR_ERR    8    ; Double Fault (has error code = 0)
ISR_NOERR  9    ; Coprocessor Segment Overrun (deprecated)
ISR_ERR   10    ; Invalid TSS
ISR_ERR   11    ; Segment Not Present
ISR_ERR   12    ; Stack-Segment Fault
ISR_ERR   13    ; General Protection Fault
ISR_ERR   14    ; Page Fault (error code = P|W|U|RSV|I/D bits)
ISR_NOERR 15    ; Reserved
ISR_NOERR 16    ; x87 FPU Exception
ISR_ERR   17    ; Alignment Check
ISR_NOERR 18    ; Machine Check
ISR_NOERR 19    ; SIMD Floating-Point Exception
ISR_NOERR 20    ; Virtualisation Exception
ISR_NOERR 21
ISR_NOERR 22
ISR_NOERR 23
ISR_NOERR 24
ISR_NOERR 25
ISR_NOERR 26
ISR_NOERR 27
ISR_NOERR 28
ISR_NOERR 29
ISR_ERR   30    ; Security Exception
ISR_NOERR 31

; ---------------------------------------------------------------------------
; Hardware IRQ stubs (mapped to vectors 32–47 after PIC remap)
; IRQ %1 = IRQ line; %2 = vector number (32 + line)
; ---------------------------------------------------------------------------
IRQ  0, 32   ; PIT Timer tick
IRQ  1, 33   ; PS/2 Keyboard
IRQ  2, 34   ; Cascade (internal, never fires)
IRQ  3, 35   ; COM2
IRQ  4, 36   ; COM1
IRQ  5, 37   ; LPT2 / Sound Card
IRQ  6, 38   ; Floppy Disk Controller
IRQ  7, 39   ; LPT1 / Spurious
IRQ  8, 40   ; Real-Time Clock
IRQ  9, 41   ; ACPI / Available
IRQ 10, 42   ; Available
IRQ 11, 43   ; Available
IRQ 12, 44   ; PS/2 Mouse
IRQ 13, 45   ; FPU / Math Coprocessor Error
IRQ 14, 46   ; Primary ATA
IRQ 15, 47   ; Secondary ATA / Spurious

; ---------------------------------------------------------------------------
; System call stub (int 0x80)
; Uses the ISR common path (no error code; int_no = 128 = 0x80)
; ---------------------------------------------------------------------------
global isr128
isr128:
    push dword 0         ; Dummy error code
    push dword 128       ; Interrupt number 128 = 0x80
    jmp  isr_common_stub

; ---------------------------------------------------------------------------
; isr_common_stub — shared entry for all exceptions (int_no 0–31, 128)
;
; Stack layout on entry (grows down):
;   [esp+0]  int_no    ← pushed by our stub
;   [esp+4]  err_code  ← pushed by CPU or dummy 0
;   [esp+8]  eip       ← pushed by CPU
;   [esp+12] cs        ← pushed by CPU
;   [esp+16] eflags    ← pushed by CPU
;   [esp+20] user_esp  ← only if came from Ring 3
;   [esp+24] user_ss   ← only if came from Ring 3
;
; After PUSHA the saved registers occupy the frame as interrupt_frame_t.
; ---------------------------------------------------------------------------
isr_common_stub:
    pusha                ; Save EAX,ECX,EDX,EBX,ESP(dummy),EBP,ESI,EDI

    ; Save segment registers (they may be user-space values)
    mov  ax, ds
    push eax
    mov  ax, 0x10        ; Load kernel data segment
    mov  ds, ax
    mov  es, ax
    mov  fs, ax
    mov  gs, ax

    push esp             ; Pass pointer to interrupt_frame_t as argument
    call isr_handler     ; Call C exception handler
    add  esp, 4          ; Clean up the pushed argument

    ; Restore segment registers
    pop  eax
    mov  ds, ax
    mov  es, ax
    mov  fs, ax
    mov  gs, ax

    popa                 ; Restore general-purpose registers
    add  esp, 8          ; Pop err_code and int_no off the stack
    sti                  ; Re-enable interrupts
    iret                 ; Return: pops EIP, CS, EFLAGS (+ ESP, SS if Ring 3)

; ---------------------------------------------------------------------------
; irq_common_stub — shared entry for all hardware IRQs (int_no 32–47)
; Same structure as isr_common_stub but calls irq_handler().
; ---------------------------------------------------------------------------
irq_common_stub:
    pusha

    mov  ax, ds
    push eax
    mov  ax, 0x10
    mov  ds, ax
    mov  es, ax
    mov  fs, ax
    mov  gs, ax

    push esp
    call irq_handler
    add  esp, 4

    pop  eax
    mov  ds, ax
    mov  es, ax
    mov  fs, ax
    mov  gs, ax

    popa
    add  esp, 8
    sti
    iret
