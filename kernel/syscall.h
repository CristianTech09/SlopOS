#ifndef SLOPOS_SYSCALL_H
#define SLOPOS_SYSCALL_H

enum {
    SYS_GETPID = 1,
    SYS_YIELD,
    SYS_EXIT,
    SYS_MEM_ALLOC,
    SYS_MEM_FREE,
    SYS_FILE_OPEN,
    SYS_FILE_READ,
    SYS_FILE_WRITE,
    SYS_FILE_SEEK,
    SYS_FILE_CLOSE,
    SYS_FB_CLEAR,
    SYS_FB_PIXEL,
    SYS_FB_RECT,
    SYS_DIR_MKDIR,
    SYS_DIR_READ,
    SYS_PROC_SPAWN,
    SYS_PROC_WAIT,
    SYS_VIDEO_SET,
    SYS_VGA_CLEAR,
    SYS_VGA_WRITE,
    SYS_KEY_READ,
    SYS_PROC_EXEC,
    SYS_FILE_DELETE,
    SYS_DIR_RMDIR,
    SYS_SHUTDOWN,
    SYS_REBOOT,
    SYS_VGA_CURSOR,
    SYS_KEY_EVENT,
    SYS_SYSINFO,
    SYS_KEY_POLL,
    SYS_MOUSE_READ,
    SYS_FB_CAPTURE,
    SYS_FB_PASTE,
    SYS_VTY_CREATE,
    SYS_VTY_READ,
    SYS_VTY_KEY,
    SYS_VTY_CLOSE,
    SYS_PROC_POLL,
    SYS_PROC_GUI_CHILD
};

enum { SLOPOS_VIDEO_TEXT = 0, SLOPOS_VIDEO_FRAMEBUFFER = 1 };

enum {
    FILE_READ = 1,
    FILE_WRITE = 2,
    FILE_CREATE = 4,
    FILE_TRUNCATE = 8
};

#define SLOPOS_FB_WIDTH 320u
#define SLOPOS_FB_HEIGHT 200u
#define SLOPOS_FB_PIXELS (SLOPOS_FB_WIDTH * SLOPOS_FB_HEIGHT)

enum { SLOPOS_ENTRY_FILE = 0, SLOPOS_ENTRY_DIRECTORY = 1 };

typedef struct __attribute__((packed)) {
    char name[32];
    uint32_t size_bytes;
    uint8_t type;
} slopos_dirent_t;

typedef struct __attribute__((packed)) {
    int16_t dx;
    int16_t dy;
    uint8_t buttons;
} slopos_mouse_event_t;

typedef struct __attribute__((packed)) {
    uint16_t cells[2000];
    uint16_t cursor;
} slopos_vty_snapshot_t;

typedef struct __attribute__((packed)) {
    char os_name[16];
    char kernel_name[24];
    uint32_t heap_used_bytes;
    uint32_t heap_total_bytes;
    uint32_t floppy_used_bytes;
    uint32_t floppy_total_bytes;
} slopos_sysinfo_t;

static inline int32_t slopos_call(uint32_t number, uint32_t a,
                                 uint32_t b, uint32_t c) {
    uint32_t result = number;
    __asm__ volatile("int $0x40"
                     : "+a"(result)
                     : "b"(a), "c"(b), "d"(c)
                     : "memory", "cc");
    return (int32_t)result;
}

#endif
