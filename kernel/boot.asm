[BITS 16]
[GLOBAL _start]
[GLOBAL syscall_stub]
[GLOBAL switch_context]
[GLOBAL gdt_descriptor]
[EXTERN main]
[EXTERN __bss_start]
[EXTERN __bss_end]
[EXTERN syscall_dispatch]

section .text
_start:
    ; Debug: 'K' in teal on VGA
    mov ah, 0x0E
    mov al, 'K'
    int 0x10

    cli

    ; Set up GDT for protected mode
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax

    ; Load GDT - using the descriptor defined at the end of this file
    lgdt [gdt_descriptor]

    ; Enable protected mode (set PE bit in CR0)
    mov eax, cr0
    or  eax, 1
    mov cr0, eax

    ; Far jump to flush pipeline and switch to 32-bit code segment
    jmp 0x08:pm_start

[BITS 32]
pm_start:
    ; Verify we're in protected mode by checking CS
    ; CS should be 0x08 (our code segment) if we made the far jump

    ; Set up segments
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax
    mov esp, 0x90000

    ; The flat kernel image omits BSS, so initialize it before C uses globals.
    cld
    mov edi, __bss_start
    mov ecx, __bss_end
    sub ecx, edi
    xor eax, eax
    rep stosb

    ; Call the C main function - defined in kernel.c
    call main

    ; Should never return, but just in case, halt
    jmp $
    hlt

; int 0x40 ABI: EAX=call number; EBX, ECX, EDX=arguments; EAX=result.
syscall_stub:
    pushad
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov eax, [esp + 28]
    mov ebx, [esp + 16]
    mov ecx, [esp + 24]
    mov edx, [esp + 20]
    push edx
    push ecx
    push ebx
    push eax
    call syscall_dispatch
    add esp, 16
    mov [esp + 28], eax
    popad
    iretd

; Cooperative ring-0 context switch. Preserve the C callee-saved registers.
switch_context:
    push ebp
    push ebx
    push esi
    push edi
    mov eax, [esp + 20]
    mov [eax], esp
    mov esp, [esp + 24]
    pop edi
    pop esi
    pop ebx
    pop ebp
    ret

; === GDT ===
; GDT structure:
; [0] = Null descriptor (8 bytes) - all zeros
; [1] = Code segment (8 bytes) - present, ring 0, executable, read-only, non-conforming, 4KB granularity, 4GB limit
; [2] = Data segment (8 bytes) - present, ring 0, executable+readable, non-expanding, 4KB granularity, 4GB limit

gdt_start:
    ; Null descriptor
    dq 0x0000000000000000

    ; Code segment (index 1, selector 0x08)
    ; Present(1) | Ring0(00) | Descriptor Privilege Level | Executable(1) | Readable(1) | Accessed(0)
    ; 32-bit code segment(1) | Non-conforming(1) | Limit(1111) | 0 | 0 | 1 | Granularity(1) | 0000
    ; Base: 0x00000000
    dw 0xFFFF           ; Limit (low 16 bits) - with G=1, this means 4KB pages * 0xFFFF = 4GB actual
    dw 0x0000           ; Base (low 16 bits)
    db 0x00             ; Base (middle 8 bits)
    db 10011010b        ; Present(1), Ring0(00), Descriptor(1), Executable(1), Readable(1), Accessed(0)
    db 11001111b        ; Limit(1111) -> with G=1 becomes *4KB, Available(0), 0, 32-bit(1), Granularity(1)
    db 0x00             ; Base (high 8 bits)

    ; Data segment (index 2, selector 0x10)
    ; Present(1) | Ring0(00) | Descriptor Privilege Level | Executable+Readable(1) | Non-expanding(1) | Accessed(0)
    ; 32-bit(1) | Expand-down(0) | Limit(1111) | 0 | 0 | 1 | Granularity(1) | 0000
    ; Base: 0x00000000
    dw 0xFFFF           ; Limit (low 16 bits)
    dw 0x0000           ; Base (low 16 bits)
    db 0x00             ; Base (middle 8 bits)
    db 10010010b        ; Present(1), Ring0(00), Descriptor(1), Executable+Readable(1), Non-expanding(1), Accessed(0)
    db 11001111b        ; Limit(1111) -> with G=1 becomes *4KB, Available(0), 0, 32-bit(1), Granularity(1)
    db 0x00             ; Base (high 8 bits)

    ; 16-bit protected-mode code segment used by the BIOS real-mode thunk.
    dw 0xFFFF
    dw 0x0000
    db 0x00
    db 10011010b
    db 10001111b        ; 16-bit code (D=0), page granularity
    db 0x00
gdt_end:

gdt_descriptor:
    dw gdt_end - gdt_start - 1
    dd gdt_start
