[BITS 32]
[GLOBAL _start]

section .text
_start:
    ; Clear line 5 and print banner in white on blue (attribute 0x1F)
    mov edi, 0xB8000 + (5 * 80 + 2) * 2
    mov esi, msg
.loop:
    lodsb
    test al, al
    jz .done
    mov ah, 0x1F        ; White text on Blue background
    mov [edi], ax
    add edi, 2
    jmp .loop

.done:
    ; Loop forever safely
.halt_loop:
    hlt
    jmp .halt_loop

msg db "=== SlopOS Userland Init Process (/init) Running! ===", 0
