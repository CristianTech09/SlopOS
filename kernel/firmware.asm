[BITS 32]
[GLOBAL bios_write_sector]
[GLOBAL bios_set_video_mode]
[GLOBAL bios_read_key]
[GLOBAL bios_poll_key]
[EXTERN gdt_descriptor]

; int bios_write_sector(uint32_t lba, const void *source)
; The BIOS can only write from real-mode memory, so copy one sector to 0xC000,
; switch to real mode, issue INT 13h, then return to protected mode.
bios_write_sector:
    push ebp
    mov ebp, esp
    push ebx
    push esi
    push edi
    mov [bios_saved_esp], esp
    sidt [bios_saved_idtr]

    mov eax, [ebp + 8]
    mov [bios_lba], eax
    mov esi, [ebp + 12]
    mov edi, 0xC000
    mov ecx, 128
    cld
    rep movsd

    cli
    jmp 0x18:pm16_entry

[BITS 16]
pm16_entry:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov eax, cr0
    and eax, 0xFFFFFFFE
    mov cr0, eax
    jmp 0x0000:real_entry

real_entry:
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    ; Keep the BIOS stack above the kernel's enlarged low-memory BSS area.
    ; The old 0x7C00 stack overlapped scheduler state as the kernel grew.
    mov sp, 0xF000
    lidt [bios_real_idtr]

    ; Convert LBA to 1.44 MB floppy CHS (18 sectors, 2 heads).
    mov ax, [bios_lba]
    xor dx, dx
    mov bx, 36
    div bx
    mov ch, al
    mov ax, dx
    xor dx, dx
    mov bx, 18
    div bx
    mov dh, al
    mov cl, dl
    inc cl
    mov dl, [0x0500]
    mov bx, 0xC000
    mov ax, 0x0301
    sti                     ; floppy BIOS services wait on IRQ-driven hardware
    int 0x13
    cli
    pushf
    push ax
    xor ax, ax
    mov ds, ax
    mov es, ax
    pop ax
    popf
    jc .write_failed
    mov byte [bios_status], 0
    jmp .return_protected
.write_failed:
    mov byte [bios_status], 1

.return_protected:
    cli
    lgdt [gdt_descriptor]
    mov eax, cr0
    or eax, 1
    mov cr0, eax
    jmp 0x08:pm32_return

[BITS 32]
pm32_return:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax
    lidt [bios_saved_idtr]
    mov esp, [bios_saved_esp]
    pop edi
    pop esi
    pop ebx
    pop ebp
    movzx eax, byte [bios_status]
    neg eax
    ret

; int bios_set_video_mode(uint32_t mode): 0=80x25 text, 1=320x200 mode 13h.
bios_set_video_mode:
    push ebp
    mov ebp, esp
    push ebx
    push esi
    push edi
    mov [bios_saved_esp], esp
    sidt [bios_saved_idtr]
    mov eax, [ebp + 8]
    test eax, eax
    jz .text_mode
    mov word [bios_video_mode], 0x0013
    jmp .video_mode_ready
.text_mode:
    mov word [bios_video_mode], 0x0003
.video_mode_ready:
    cli
    jmp 0x18:video_pm16_entry

[BITS 16]
video_pm16_entry:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov eax, cr0
    and eax, 0xFFFFFFFE
    mov cr0, eax
    jmp 0x0000:video_real_entry

video_real_entry:
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0xF000
    lidt [bios_real_idtr]
    mov ax, [bios_video_mode]
    int 0x10
    cli
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0xF000
    lgdt [gdt_descriptor]
    mov eax, cr0
    or eax, 1
    mov cr0, eax
    jmp 0x08:pm32_video_return

[BITS 32]
pm32_video_return:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax
    lidt [bios_saved_idtr]
    mov esp, [bios_saved_esp]
    pop edi
    pop esi
    pop ebx
    pop ebp
    xor eax, eax
    ret

; uint16_t bios_read_key(void): BIOS waits for a key and returns AH=scan, AL=ASCII.
bios_read_key:
    push ebp
    mov ebp, esp
    push ebx
    push esi
    push edi
    mov [bios_saved_esp], esp
    sidt [bios_saved_idtr]
    cli
    jmp 0x18:key_pm16_entry

[BITS 16]
key_pm16_entry:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov eax, cr0
    and eax, 0xFFFFFFFE
    mov cr0, eax
    jmp 0x0000:key_real_entry

key_real_entry:
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0xF000
    lidt [bios_real_idtr]
    xor ax, ax
    sti
    int 0x16
    cli
    xor bx, bx
    mov ds, bx
    mov [bios_key], ax
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0xF000
    lgdt [gdt_descriptor]
    mov eax, cr0
    or eax, 1
    mov cr0, eax
    jmp 0x08:pm32_key_return

[BITS 32]
pm32_key_return:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax
    lidt [bios_saved_idtr]
    mov esp, [bios_saved_esp]
    pop edi
    pop esi
    pop ebx
    pop ebp
    movzx eax, word [bios_key]
    ret


; int bios_poll_key(void): return 1 and store BIOS key, or 0 if no key.
bios_poll_key:
    push ebp
    mov ebp, esp
    push ebx
    push esi
    push edi
    mov [bios_saved_esp], esp
    sidt [bios_saved_idtr]
    cli
    jmp 0x18:poll_pm16_entry

[BITS 16]
poll_pm16_entry:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov eax, cr0
    and eax, 0xFFFFFFFE
    mov cr0, eax
    jmp 0x0000:poll_real_entry

poll_real_entry:
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0xF000
    lidt [bios_real_idtr]
    mov ah, 0x01
    int 0x16
    jz .no_key
    xor ah, ah
    int 0x16
    mov [bios_key], ax
    mov byte [bios_key_ready], 1
    jmp .return
.no_key:
    mov byte [bios_key_ready], 0
.return:
    cli
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0xF000
    lgdt [gdt_descriptor]
    mov eax, cr0
    or eax, 1
    mov cr0, eax
    jmp 0x08:pm32_poll_return

[BITS 32]
pm32_poll_return:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax
    lidt [bios_saved_idtr]
    mov esp, [bios_saved_esp]
    pop edi
    pop esi
    pop ebx
    pop ebp
    movzx eax, byte [bios_key_ready]
    ret

section .data
bios_saved_esp dd 0
bios_lba       dd 0
bios_status    db 0
bios_video_mode dw 0
bios_key        dw 0
bios_key_ready  db 0
bios_saved_idtr times 6 db 0
bios_real_idtr dw 0x03FF
                dd 0
