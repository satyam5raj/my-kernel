; =============================================================================
; arch/x86/gdt_flush.asm — Load the new GDT into the CPU
;
; After gdt_install() builds the descriptor table in memory, we need to
; tell the CPU about it. This is done with the LGDT instruction which loads
; the GDT pointer structure into the GDTR register.
;
; Simply executing LGDT is not enough! The segment registers (CS, DS, SS…)
; still contain their old values which might point to the old (BIOS) GDT.
; We must reload each register:
;   - CS (Code Segment) can only be changed via a FAR JUMP or FAR CALL.
;   - DS, ES, FS, GS, SS can be changed with MOV.
;
; We do a far jump to the very next instruction using our new kernel code
; selector (0x08). The "flush" in the name refers to flushing the old
; segment values out of the CPU's segment descriptor cache.
; =============================================================================

bits 32
global gdt_flush
global tss_flush

; gdt_flush(uint32_t gdt_ptr_addr)
; Called from C as:  gdt_flush((uint32_t)&gdt_ptr);
gdt_flush:
    mov  eax, [esp + 4]     ; Load argument: address of gdt_ptr_t struct
    lgdt [eax]              ; Load GDT Register (GDTR) from that address

    ; Reload data segment registers with new kernel data selector (0x10)
    mov  ax, 0x10
    mov  ds, ax
    mov  es, ax
    mov  fs, ax
    mov  gs, ax
    mov  ss, ax

    ; Reload CS via a far jump: selector 0x08 = kernel code segment
    ; The jmp instruction encodes as: jmp 0x0008:flush_cs
    ; This also flushes the CPU's instruction prefetch queue.
    jmp  0x08:.flush_cs
.flush_cs:
    ret

; tss_flush — load the TSS selector (0x28) into the TR (Task Register)
; The CPU uses TR to find the TSS when switching privilege levels.
; Must be called after the GDT is loaded (gdt_flush) and TSS is registered.
tss_flush:
    mov  ax, 0x28       ; TSS descriptor is at GDT index 5 = selector 0x28
    ltr  ax             ; Load Task Register with the TSS selector
    ret
