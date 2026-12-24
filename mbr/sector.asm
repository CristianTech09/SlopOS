;=== Custom MBR Boot Sector for Floppy ===
[BITS 16]
[ORG 0x7C00]

start:
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x7C00
    mov [boot_drive], dl
    mov [0x0500], dl          ; hand the BIOS drive number to the kernel

    mov si, welcome_msg
    call print_string

    ; Reset disk
    mov ah, 0
    mov dl, [boot_drive]
    int 0x13
    push ax
    xor ax, ax
    mov ds, ax
    mov es, ax
    pop ax

    ; Read 32 sectors after the boot sector into 0x0000:0x2000.
    ; The limit keeps the destination below 0x7C00, where this loader lives.
    ; Keep CHS state in memory so BIOS register clobbers cannot corrupt it.
    mov word [sectors_left], 32
    mov word [load_segment], 0
    mov byte [current_sector], 2
    mov byte [current_head], 0
    mov byte [current_cylinder], 0
    mov bx, kernel_load_addr ; 0x2000

read_loop:
    push bx
    mov ch, [current_cylinder]
    mov cl, [current_sector]
    mov dh, [current_head]
    mov dl, [boot_drive]
    ; BIOS may change ES, so reload the destination segment for every sector.
    mov ax, [load_segment]
    mov es, ax
    mov ax, 0x0201      ; AH=0x02 (read), AL=1 sector
    int 0x13
    pushf               ; preserve BIOS carry status while restoring segments
    push ax
    xor ax, ax
    mov ds, ax
    pop ax
    popf
    jc read_error

    pop bx
    add bx, 512         ; advance buffer address by 512 bytes
    jnc .address_ok
    add word [load_segment], 0x1000 ; carry into the next 64 KiB window
.address_ok:

    inc byte [current_sector]
    cmp byte [current_sector], 19
    jb .next_sector
    mov byte [current_sector], 1
    inc byte [current_head]
    cmp byte [current_head], 2
    jb .next_sector
    mov byte [current_head], 0
    inc byte [current_cylinder]
.next_sector:
    dec word [sectors_left]
    jnz read_loop

    ; The kernel is at LBA 1..32. The filesystem starts at LBA 33
    ; (cylinder 0, head 1, sector 16) and is preloaded at 0x10000.
    cmp word [load_segment], 0
    jne filesystem_loaded
    mov word [sectors_left], 832
    mov word [load_segment], 0x1000
    mov byte [current_sector], 16
    mov byte [current_head], 1
    mov byte [current_cylinder], 0
    xor bx, bx
    jmp read_loop

filesystem_loaded:
    mov si, jump_msg
    call print_string
    ; Initialize 320x200x256-color VGA mode before leaving BIOS services.
    mov ax, 0x0013
    int 0x10
    xor ax, ax
    mov ds, ax
    mov es, ax
    jmp 0x0000:kernel_load_addr

read_error:
    mov si, error_msg
    call print_string
    hlt
    jmp read_error

print_string:
    mov ah, 0x0E
.loop:
    lodsb
    cmp al, 0
    je .done
    int 0x10
    jmp .loop
.done:
    ret

welcome_msg   db "Starting SlopOS...", 0x0D, 0x0A, 0
error_msg     db "Disk Read Error!", 0x0D, 0x0A, 0
jump_msg      db "Launching kernel...", 0x0D, 0x0A, 0
boot_drive    db 0
sectors_left  dw 0
load_segment  dw 0
current_sector db 0
current_head   db 0
current_cylinder db 0
kernel_load_addr equ 0x2000

times 510 - ($ - $$) db 0
dw 0xAA55
