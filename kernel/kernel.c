#include <stdint.h>
#include "syscall.h"

#define SECTOR_SIZE 512u
#define FS_ADDRESS 0x10000u
#define FS_START_LBA 33u
#define FS_SECTORS 832u
#define FS_DIRECTORY_SECTORS 8u
#define FS_DATA_START (2u + FS_DIRECTORY_SECTORS)
#define FS_BYTES (FS_SECTORS * SECTOR_SIZE)
#define FLOPPY_TOTAL_BYTES 1474560u
#define INIT_ADDRESS 0x80000u
#define INIT_LIMIT 0x10000u
#define SHELL_ADDRESS 0x200000u
#define DESKTOP_ADDRESS 0x180000u
#define EDITOR_ADDRESS 0x280000u
#define APP_TERMINAL_ADDRESS 0x300000u
#define APP_PAINT_ADDRESS 0x310000u
#define APP_FILES_ADDRESS 0x340000u
#define APP_TEXT_ADDRESS 0x350000u
#define APP_TRIS_ADDRESS 0x360000u
#define APP_SNAKE_ADDRESS 0x370000u
#define APP_FLAPPY_ADDRESS 0x380000u
#define APP_MINES_ADDRESS 0x390000u
#define FETCH_ADDRESS 0x3A0000u
#define BRAINFUCK_ADDRESS 0x3B0000u
#define EXEC_LIMIT 0x10000u
#define VGA_MEMORY ((volatile uint8_t *)0xA0000)
#define VGA_TEXT_MEMORY ((volatile uint16_t *)0xB8000)
#define HEAP_BLOCK_SIZE 512u
#define HEAP_BLOCKS 32768u
#define HEAP_METADATA_ADDRESS 0x500000u
#define HEAP_ADDRESS 0x520000u
#define HEAP_USED ((uint8_t *)HEAP_METADATA_ADDRESS)
#define HEAP_LENGTH ((uint16_t *)(HEAP_METADATA_ADDRESS + HEAP_BLOCKS))
#define MAX_FILES 8
#define MAX_OPEN_FILES 8
#define MAX_VTYS 4u
#define VTY_INPUT_SIZE 128u
#define PROCESS_STACK_SIZE 4096u
#define PROCESS_STACK_BASE 0x400000u
#define DIRECTORY_ENTRIES ((FS_DIRECTORY_SECTORS * SECTOR_SIZE) / sizeof(fs_entry_t))

typedef struct __attribute__((packed)) {
    char name[64];
    uint32_t first_sector;
    uint32_t size_bytes;
    uint8_t attributes;
} fs_entry_t;

typedef struct __attribute__((packed)) {
    uint16_t offset_low;
    uint16_t selector;
    uint8_t zero;
    uint8_t flags;
    uint16_t offset_high;
} idt_gate_t;

typedef struct __attribute__((packed)) {
    uint16_t limit;
    uint32_t base;
} idt_pointer_t;

typedef struct {
    uint16_t entry_index;
    uint32_t offset;
    uint8_t flags;
    uint8_t used;
} open_file_t;

typedef struct {
    uint32_t saved_stack;
    void (*entry)(void);
    uint32_t argument_count;
    char **arguments;
    int32_t exit_status;
    uint8_t state; /* 0 free, 1 runnable, 2 exited */
    uint8_t vty_id;
    uint8_t parent_id;
} process_t;

extern void syscall_stub(void);
extern void switch_context(uint32_t *saved_stack, uint32_t next_stack);
extern int32_t bios_write_sector(uint32_t lba, const void *source);
extern int32_t bios_set_video_mode(uint32_t mode);
extern uint32_t bios_read_key(void);
extern int32_t bios_poll_key(void);
static void machine_shutdown(void) __attribute__((noreturn));

static idt_gate_t idt[256];
#define file_system ((uint8_t *)FS_ADDRESS)
static open_file_t open_files[MAX_OPEN_FILES];
static uint8_t fs_mounted;
static uint8_t video_mode;
static uint32_t text_cursor;
static process_t processes[MAX_PROCESSES];
static uint32_t current_process;
static uint32_t process_count;
static uint8_t mouse_packet[3];
static uint8_t mouse_packet_index;
static uint8_t keyboard_shift, keyboard_caps, keyboard_control, keyboard_extended;
typedef struct {
    uint16_t cells[2000];
    uint16_t cursor;
    uint16_t input[VTY_INPUT_SIZE];
    uint8_t input_head;
    uint8_t input_count;
    uint8_t active;
} vty_t;
static vty_t vtys[MAX_VTYS];

static void zero_bytes(void *destination, uint32_t length) {
    uint8_t *out = (uint8_t *)destination;
    for (uint32_t i = 0; i < length; ++i) out[i] = 0;
}

static void copy_bytes(void *destination, const void *source, uint32_t length) {
    uint8_t *out = (uint8_t *)destination;
    const uint8_t *in = (const uint8_t *)source;
    for (uint32_t i = 0; i < length; ++i) out[i] = in[i];
}

static void copy_string(char *destination, uint32_t capacity, const char *source) {
    uint32_t i = 0;
    if (!capacity) return;
    while (i + 1 < capacity && source[i]) {
        destination[i] = source[i];
        ++i;
    }
    destination[i] = '\0';
}

static void initialize_heap(void) {
    zero_bytes(HEAP_USED, HEAP_BLOCKS);
    zero_bytes(HEAP_LENGTH, HEAP_BLOCKS * sizeof(uint16_t));
}

static void set_gate(uint8_t vector, void (*handler)(void)) {
    uint32_t address = (uint32_t)handler;
    idt[vector].offset_low = (uint16_t)address;
    idt[vector].selector = 0x08;
    idt[vector].zero = 0;
    idt[vector].flags = 0x8E;
    idt[vector].offset_high = (uint16_t)(address >> 16);
}

static void initialize_idt(void) {
    idt_pointer_t pointer;
    zero_bytes(idt, sizeof(idt));
    set_gate(0x40, syscall_stub);
    pointer.limit = sizeof(idt) - 1;
    pointer.base = (uint32_t)idt;
    __asm__ volatile("lidt %0" : : "m"(pointer));
}

static int fs_is_valid(void) {
    if (fs_mounted) return 1;
    uint8_t *fs = (uint8_t *)FS_ADDRESS;
    if (fs[0] != 'S' || fs[1] != 'L' || fs[2] != 'O' || fs[3] != 'P')
        return 0;
    fs_mounted = 1;
    return 1;
}

static int flush_directory(void) {
    for (uint32_t i = 0; i < FS_DIRECTORY_SECTORS; ++i)
        if (bios_write_sector(FS_START_LBA + 2 + i, file_system + (2 + i) * SECTOR_SIZE) != 0) return -1;
    return 0;
}

static fs_entry_t *directory(void) {
    return (fs_entry_t *)(file_system + 2u * SECTOR_SIZE);
}

static int name_equal(const char stored[64], const char *path) {
    uint32_t i = 0;
    while (i < 64 && path[i] && stored[i] == path[i]) ++i;
    return i < 64 && stored[i] == '\0' && path[i] == '\0';
}

static int valid_path(const char *path) {
    if (!path || path[0] != '/') return 0;
    if (path[1] == '\0') return 1;
    uint32_t length = 0, component_start = 1;
    while (length < 64 && path[length]) {
        if (length && path[length] == '/') {
            uint32_t component_length = length - component_start;
            if (!component_length || (component_length == 1 && path[component_start] == '.') ||
                (component_length == 2 && path[component_start] == '.' && path[component_start + 1] == '.')) return 0;
            component_start = length + 1;
        }
        ++length;
    }
    if (length < 2 || length >= 64 || component_start == length) return 0;
    uint32_t component_length = length - component_start;
    return !(component_length == 1 && path[component_start] == '.') &&
           !(component_length == 2 && path[component_start] == '.' && path[component_start + 1] == '.');
}

static fs_entry_t *find_entry(const char *path) {
    fs_entry_t *entries = directory();
    for (uint32_t i = 0; i < DIRECTORY_ENTRIES; ++i)
        if (entries[i].name[0] && name_equal(entries[i].name, path))
            return &entries[i];
    return 0;
}

static int path_equals(const char *left, const char *right) {
    uint32_t i = 0;
    while (left[i] && left[i] == right[i]) ++i;
    return left[i] == right[i];
}

static int parent_exists(const char *path) {
    char parent[64];
    uint32_t length = 0, last_slash = 0;
    while (path[length]) { if (path[length] == '/') last_slash = length; ++length; }
    if (last_slash == 0 || last_slash == 1) return 1;
    for (uint32_t i = 0; i < last_slash; ++i) parent[i] = path[i];
    parent[last_slash] = '\0';
    fs_entry_t *entry = find_entry(parent);
    return entry && entry->attributes == SLOPOS_ENTRY_DIRECTORY;
}

static int32_t make_directory(const char *path) {
    if (!valid_path(path) || !parent_exists(path)) return -1;
    fs_entry_t *existing = find_entry(path);
    if (existing) return existing->attributes == SLOPOS_ENTRY_DIRECTORY ? 0 : -1;
    fs_entry_t *entries = directory();
    for (uint32_t i = 0; i < DIRECTORY_ENTRIES; ++i) {
        if (!entries[i].name[0]) {
            zero_bytes(&entries[i], sizeof(entries[i]));
            for (uint32_t j = 0; path[j]; ++j) entries[i].name[j] = path[j];
            entries[i].attributes = SLOPOS_ENTRY_DIRECTORY;
            return flush_directory();
        }
    }
    return -1;
}

static int32_t delete_file(const char *path) {
    if (!valid_path(path) || !parent_exists(path)) return -1;
    fs_entry_t *entry = find_entry(path);
    if (!entry || entry->attributes == SLOPOS_ENTRY_DIRECTORY) return -1;
    for (uint32_t i = 0; i < MAX_OPEN_FILES; ++i)
        if (open_files[i].used && &directory()[open_files[i].entry_index] == entry) return -1;
    zero_bytes(entry, sizeof(*entry));
    return flush_directory();
}

static int32_t remove_directory(const char *path) {
    if (!valid_path(path) || path[1] == '\0' || !parent_exists(path)) return -1;
    fs_entry_t *entry = find_entry(path);
    if (!entry || entry->attributes != SLOPOS_ENTRY_DIRECTORY) return -1;
    uint32_t length = 0;
    while (path[length]) ++length;
    fs_entry_t *entries = directory();
    for (uint32_t i = 0; i < DIRECTORY_ENTRIES; ++i) {
        if (!entries[i].name[0] || &entries[i] == entry) continue;
        uint32_t j = 0;
        while (j < length && entries[i].name[j] == path[j]) ++j;
        if (j == length && entries[i].name[j] == '/') return -1;
    }
    zero_bytes(entry, sizeof(*entry));
    return flush_directory();
}

static int path_is_immediate_child(const char *path, const char *parent, uint32_t *base) {
    uint32_t plen = 0, length = 0;
    while (parent[plen]) ++plen;
    while (path[length]) ++length;
    if (plen == 1 && parent[0] == '/') {
        if (path[0] != '/' || length < 2) return 0;
        *base = 1;
    } else {
        if (length <= plen + 1) return 0;
        for (uint32_t i = 0; i < plen; ++i) if (path[i] != parent[i]) return 0;
        if (path[plen] != '/') return 0;
        *base = plen + 1;
    }
    for (uint32_t i = *base; i < length; ++i) if (path[i] == '/') return 0;
    return 1;
}

static int32_t read_directory(const char *path, uint32_t index, slopos_dirent_t *out) {
    if (!valid_path(path) || !out) return -1;
    if (path[1] && (!find_entry(path) || find_entry(path)->attributes != SLOPOS_ENTRY_DIRECTORY)) return -1;
    uint32_t seen = 0;
    fs_entry_t *entries = directory();
    for (uint32_t i = 0; i < DIRECTORY_ENTRIES; ++i) {
        uint32_t base;
        if (!entries[i].name[0] || !path_is_immediate_child(entries[i].name, path, &base)) continue;
        if (seen++ != index) continue;
        zero_bytes(out, sizeof(*out));
        uint32_t j = 0;
        while (entries[i].name[base + j] && j < sizeof(out->name) - 1) { out->name[j] = entries[i].name[base + j]; ++j; }
        out->size_bytes = entries[i].size_bytes;
        out->type = entries[i].attributes;
        return 1;
    }
    return 0;
}

static int32_t open_file(const char *path, uint32_t flags) {
    if (!valid_path(path) || !parent_exists(path) || !(flags & (FILE_READ | FILE_WRITE))) return -1;
    fs_entry_t *entries = directory();
    int index = -1;
    int free_index = -1;
    int metadata_changed = 0;
    for (uint32_t i = 0; i < DIRECTORY_ENTRIES; ++i) {
        if (entries[i].name[0] == '\0') {
            if (free_index < 0) free_index = (int)i;
        } else if (name_equal(entries[i].name, path)) {
            index = (int)i;
            break;
        }
    }

    if (index < 0 && (flags & FILE_CREATE) && free_index >= 0) {
        index = free_index;
        zero_bytes(&entries[index], sizeof(entries[index]));
        for (uint32_t i = 0; path[i]; ++i) entries[index].name[i] = path[i];
        metadata_changed = 1;
    }
    if (index < 0) return -1;
    if (entries[index].attributes == SLOPOS_ENTRY_DIRECTORY) return -1;
    if ((flags & FILE_TRUNCATE) && (flags & FILE_WRITE)) {
        entries[index].first_sector = 0;
        entries[index].size_bytes = 0;
        metadata_changed = 1;
    }
    if (metadata_changed &&
        flush_directory() != 0)
        return -1;

    for (uint32_t fd = 0; fd < MAX_OPEN_FILES; ++fd) {
        if (!open_files[fd].used) {
            open_files[fd].entry_index = (uint16_t)index;
            open_files[fd].offset = 0;
            open_files[fd].flags = (uint8_t)flags;
            open_files[fd].used = 1;
            return (int32_t)fd;
        }
    }
    return -1;
}

static uint32_t sectors_for_bytes(uint32_t size) {
    return (size + SECTOR_SIZE - 1) / SECTOR_SIZE;
}

static int extent_is_free(uint32_t start, uint32_t count, int ignore) {
    fs_entry_t *entries = directory();
    uint32_t end = start + count;
    for (uint32_t i = 0; i < DIRECTORY_ENTRIES; ++i) {
        if ((int)i == ignore || entries[i].size_bytes == 0 || entries[i].first_sector < FS_DATA_START)
            continue;
        uint32_t other_start = entries[i].first_sector;
        uint32_t other_end = other_start + sectors_for_bytes(entries[i].size_bytes);
        if (start < other_end && other_start < end) return 0;
    }
    return 1;
}

static int ensure_file_capacity(fs_entry_t *entry, uint32_t size) {
    uint32_t required = sectors_for_bytes(size);
    if (required == 0 || required > FS_SECTORS - FS_DATA_START) return 0;
    uint32_t current = sectors_for_bytes(entry->size_bytes);
    if (entry->first_sector >= 2 && current >= required &&
        extent_is_free(entry->first_sector, required, (int)(entry - directory())))
        return 1;

    for (uint32_t start = FS_DATA_START; start + required <= FS_SECTORS; ++start) {
        if (extent_is_free(start, required, (int)(entry - directory()))) {
            uint8_t *old_data = entry->first_sector >= 2
                ? file_system + entry->first_sector * SECTOR_SIZE : 0;
            uint8_t *new_data = file_system + start * SECTOR_SIZE;
            uint32_t old_size = entry->size_bytes;
            if (old_data && old_size) copy_bytes(new_data, old_data, old_size);
            entry->first_sector = start;
            return 1;
        }
    }
    return 0;
}

static int32_t read_file(int32_t fd, void *buffer, uint32_t length) {
    if (fd < 0 || fd >= MAX_OPEN_FILES || !open_files[fd].used || !buffer ||
        !(open_files[fd].flags & FILE_READ)) return -1;
    fs_entry_t *entry = &directory()[open_files[fd].entry_index];
    if (open_files[fd].offset >= entry->size_bytes) return 0;
    uint32_t amount = entry->size_bytes - open_files[fd].offset;
    if (amount > length) amount = length;
    const uint8_t *source = file_system + entry->first_sector * SECTOR_SIZE + open_files[fd].offset;
    copy_bytes(buffer, source, amount);
    open_files[fd].offset += amount;
    return (int32_t)amount;
}

static int32_t write_file(int32_t fd, const void *buffer, uint32_t length) {
    if (fd < 0 || fd >= MAX_OPEN_FILES || !open_files[fd].used || !buffer ||
        !(open_files[fd].flags & FILE_WRITE)) return -1;
    if (length == 0) return 0;
    uint32_t offset = open_files[fd].offset;
    if (length > (FS_SECTORS - FS_DATA_START) * SECTOR_SIZE - offset) return -1;
    uint32_t end = offset + length;
    fs_entry_t *entry = &directory()[open_files[fd].entry_index];
    if (!ensure_file_capacity(entry, end)) return -1;
    uint8_t *data = file_system + entry->first_sector * SECTOR_SIZE;
    if (offset > entry->size_bytes) zero_bytes(data + entry->size_bytes, offset - entry->size_bytes);
    copy_bytes(data + offset, buffer, length);
    if (end > entry->size_bytes) entry->size_bytes = end;
    open_files[fd].offset = end;

    /* Persist payload sectors first, then atomically publish the new directory entry. */
    uint32_t sector_count = sectors_for_bytes(entry->size_bytes);
    for (uint32_t i = 0; i < sector_count; ++i) {
        uint32_t sector = entry->first_sector + i;
        if (bios_write_sector(FS_START_LBA + sector,
                              file_system + sector * SECTOR_SIZE) != 0)
            return -1;
    }
    if (flush_directory() != 0)
        return -1;
    return (int32_t)length;
}

static uint32_t allocate_memory(uint32_t bytes) {
    if (!bytes || bytes > HEAP_BLOCKS * HEAP_BLOCK_SIZE) return 0;
    uint32_t count = (bytes + HEAP_BLOCK_SIZE - 1) / HEAP_BLOCK_SIZE;
    for (uint32_t start = 0; start + count <= HEAP_BLOCKS; ++start) {
        uint32_t i = 0;
        while (i < count && !HEAP_USED[start + i]) ++i;
        if (i == count) {
            for (i = 0; i < count; ++i) HEAP_USED[start + i] = 1;
            HEAP_LENGTH[start] = (uint16_t)count;
            return HEAP_ADDRESS + start * HEAP_BLOCK_SIZE;
        }
        start += i;
    }
    return 0;
}

static int free_memory(uint32_t address) {
    if (address < HEAP_ADDRESS || address >= HEAP_ADDRESS + HEAP_BLOCKS * HEAP_BLOCK_SIZE ||
        (address - HEAP_ADDRESS) % HEAP_BLOCK_SIZE) return -1;
    uint32_t start = (address - HEAP_ADDRESS) / HEAP_BLOCK_SIZE;
    uint32_t count = HEAP_LENGTH[start];
    if (!count || start + count > HEAP_BLOCKS) return -1;
    for (uint32_t i = 0; i < count; ++i) HEAP_USED[start + i] = 0;
    HEAP_LENGTH[start] = 0;
    return 0;
}

static int32_t get_system_info(slopos_sysinfo_t *info) {
    if (!info || !fs_is_valid()) return -1;
    zero_bytes(info, sizeof(*info));
    copy_string(info->os_name, sizeof(info->os_name), "SlopOS");
    copy_string(info->kernel_name, sizeof(info->kernel_name), "SlopOS i386 kernel");

    uint32_t used_blocks = 0;
    for (uint32_t i = 0; i < HEAP_BLOCKS; ++i)
        if (HEAP_USED[i]) ++used_blocks;
    info->heap_used_bytes = used_blocks * HEAP_BLOCK_SIZE;
    info->heap_total_bytes = HEAP_BLOCKS * HEAP_BLOCK_SIZE;

    uint8_t occupied[FS_SECTORS];
    zero_bytes(occupied, sizeof(occupied));
    occupied[0] = occupied[1] = 1; /* filesystem header and directory table */
    fs_entry_t *entries = directory();
    for (uint32_t i = 0; i < DIRECTORY_ENTRIES; ++i) {
        fs_entry_t *entry = &entries[i];
        if (!entry->name[0] || entry->attributes == SLOPOS_ENTRY_DIRECTORY ||
            !entry->size_bytes || entry->first_sector < FS_DATA_START ||
            entry->first_sector >= FS_SECTORS) continue;
        uint32_t sector_count = sectors_for_bytes(entry->size_bytes);
        for (uint32_t j = 0; j < sector_count && entry->first_sector + j < FS_SECTORS; ++j)
            occupied[entry->first_sector + j] = 1;
    }
    uint32_t used_fs_sectors = 0;
    for (uint32_t i = 0; i < FS_SECTORS; ++i)
        if (occupied[i]) ++used_fs_sectors;
    info->floppy_used_bytes = (FS_START_LBA + used_fs_sectors) * SECTOR_SIZE;
    info->floppy_total_bytes = FLOPPY_TOTAL_BYTES;
    return 0;
}

static uint8_t io_in8(uint16_t port) {
    uint8_t value;
    __asm__ volatile("inb %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

static void io_out8(uint16_t port, uint8_t value) {
    __asm__ volatile("outb %0, %1" : : "a"(value), "Nd"(port));
}

static int mouse_wait_input(void) {
    for (uint32_t i = 0; i < 100000u; ++i)
        if (!(io_in8(0x64) & 2u)) return 1;
    return 0;
}

static int mouse_wait_output(void) {
    for (uint32_t i = 0; i < 100000u; ++i)
        if (io_in8(0x64) & 1u) return 1;
    return 0;
}

static void initialize_mouse(void) {
    if (!mouse_wait_input()) return;
    io_out8(0x64, 0xA8); /* enable the auxiliary PS/2 port */
    if (!mouse_wait_input()) return;
    io_out8(0x64, 0x20);
    if (!mouse_wait_output()) return;
    uint8_t config = io_in8(0x60);
    config = (uint8_t)((config | 2u) & (uint8_t)~0x20u);
    if (!mouse_wait_input()) return;
    io_out8(0x64, 0x60);
    if (!mouse_wait_input()) return;
    io_out8(0x60, config);
    if (!mouse_wait_input()) return;
    io_out8(0x64, 0xD4);
    if (!mouse_wait_input()) return;
    io_out8(0x60, 0xF4); /* stream mode */
    if (mouse_wait_output()) (void)io_in8(0x60); /* ACK */
    mouse_packet_index = 0;
}

static int32_t mouse_read(slopos_mouse_event_t *event) {
    if (!event) return -1;
    while (io_in8(0x64) & 1u) {
        uint8_t status = io_in8(0x64);
        if (!(status & 0x20u)) break; /* leave keyboard data for the BIOS thunk */
        uint8_t value = io_in8(0x60);
        if (mouse_packet_index == 0 && (!(value & 0x08u) || (value & 0xC0u))) continue;
        mouse_packet[mouse_packet_index++] = value;
        if (mouse_packet_index == 3) {
            mouse_packet_index = 0;
            event->dx = (int8_t)mouse_packet[1];
            event->dy = (int16_t)-(int8_t)mouse_packet[2];
            event->buttons = mouse_packet[0] & 7u;
            return 1;
        }
    }
    return 0;
}

static int32_t schedule_next(void);

static vty_t *get_vty(uint32_t id) {
    if (!id || id > MAX_VTYS || !vtys[id - 1].active) return 0;
    return &vtys[id - 1];
}

static int32_t vty_write(vty_t *vty, const char *text, uint8_t attribute) {
    if (!vty || !text) return -1;
    int32_t written = 0;
    while (*text) {
        char ch = *text++;
        if (ch == '\n') vty->cursor = (uint16_t)((vty->cursor / 80u + 1u) * 80u);
        else if (ch == '\r') vty->cursor = (uint16_t)((vty->cursor / 80u) * 80u);
        else if (ch == '\b') {
            if (vty->cursor) --vty->cursor;
            vty->cells[vty->cursor] = ((uint16_t)attribute << 8) | ' ';
        } else {
            if (vty->cursor < 2000) vty->cells[vty->cursor] = ((uint16_t)attribute << 8) | (uint8_t)ch;
            ++vty->cursor;
        }
        if (vty->cursor >= 2000) {
            for (uint32_t i = 0; i < 1920; ++i) vty->cells[i] = vty->cells[i + 80];
            for (uint32_t i = 1920; i < 2000; ++i) vty->cells[i] = ((uint16_t)attribute << 8) | ' ';
            vty->cursor = 1920;
        }
        ++written;
    }
    return written;
}

static int32_t vty_read_event(vty_t *vty) {
    if (!vty) return -1;
    while (!vty->input_count) {
        if (schedule_next() < 0) return -1;
    }
    uint16_t key = vty->input[vty->input_head];
    vty->input_head = (uint8_t)((vty->input_head + 1u) % VTY_INPUT_SIZE);
    --vty->input_count;
    return key;
}

static int32_t vty_read_key(vty_t *vty) {
    int32_t event = vty_read_event(vty);
    if (event < 0) return event;
    uint8_t key = (uint8_t)event;
    if (key == '\r') return '\n';
    if (key == 0x7Fu) return '\b';
    return key;
}

static int32_t vty_create(void) {
    for (uint32_t i = 0; i < MAX_VTYS; ++i) {
        if (vtys[i].active) continue;
        zero_bytes(&vtys[i], sizeof(vtys[i]));
        for (uint32_t c = 0; c < 2000; ++c) vtys[i].cells[c] = 0x0F20;
        vtys[i].active = 1;
        processes[current_process].vty_id = (uint8_t)(i + 1);
        return (int32_t)(i + 1);
    }
    return -1;
}

static int32_t keyboard_poll(void) {
    static const char normal[128] = {
        [0x02]='1',[0x03]='2',[0x04]='3',[0x05]='4',[0x06]='5',[0x07]='6',[0x08]='7',[0x09]='8',[0x0A]='9',[0x0B]='0',
        [0x0C]='-',[0x0D]='=',[0x0E]='\b',[0x0F]='\t',[0x10]='q',[0x11]='w',[0x12]='e',[0x13]='r',[0x14]='t',[0x15]='y',[0x16]='u',[0x17]='i',[0x18]='o',[0x19]='p',
        [0x1A]='[',[0x1B]=']',[0x1C]='\r',[0x1E]='a',[0x1F]='s',[0x20]='d',[0x21]='f',[0x22]='g',[0x23]='h',[0x24]='j',[0x25]='k',[0x26]='l',[0x27]=';',[0x28]='\'',[0x29]='`',
        [0x2B]='\\',[0x2C]='z',[0x2D]='x',[0x2E]='c',[0x2F]='v',[0x30]='b',[0x31]='n',[0x32]='m',[0x33]=',',[0x34]='.',[0x35]='/',[0x39]=' ',[0x1D]=0
    };
    static const char shifted[128] = {
        [0x02]='!',[0x03]='@',[0x04]='#',[0x05]='$',[0x06]='%',[0x07]='^',[0x08]='&',[0x09]='*',[0x0A]='(',[0x0B]=')',
        [0x0C]='_',[0x0D]='+',[0x1A]='{',[0x1B]='}',[0x27]=':',[0x28]='"',[0x29]='~',[0x2B]='|',[0x33]='<',[0x34]='>',[0x35]='?'
    };
    while (io_in8(0x64) & 1u) {
        uint8_t status = io_in8(0x64);
        if (status & 0x20u) break;
        uint8_t scan = io_in8(0x60);
        if (scan == 0xE0u) { keyboard_extended = 1; continue; }
        uint8_t extended = keyboard_extended;
        keyboard_extended = 0;
        uint8_t release = scan & 0x80u;
        scan &= 0x7Fu;
        if (!extended && (scan == 0x2A || scan == 0x36)) { keyboard_shift = !release; continue; }
        if (!extended && scan == 0x1D) { keyboard_control = !release; continue; }
        if (!extended && scan == 0x3A && !release) { keyboard_caps ^= 1u; continue; }
        if (release) continue;
        uint8_t ascii = extended ? 0 : (uint8_t)(keyboard_shift && shifted[scan] ? shifted[scan] : normal[scan]);
        if (scan >= 0x10 && scan <= 0x32 && normal[scan] >= 'a' && normal[scan] <= 'z' && (keyboard_shift ^ keyboard_caps))
            ascii = (uint8_t)(normal[scan] - 'a' + 'A');
        if (keyboard_control && ascii >= 'a' && ascii <= 'z') ascii = (uint8_t)(ascii - 'a' + 1);
        return (int32_t)(((uint16_t)scan << 8) | ascii);
    }
    return -1;
}

static int32_t keyboard_read(void) {
    if (processes[current_process].vty_id) return vty_read_key(get_vty(processes[current_process].vty_id));
    uint8_t key = (uint8_t)(bios_read_key() & 0xFFu);
    if (key == '\r') return '\n';
    if (key == 0x7Fu) return '\b';
    return (int32_t)key;
}

static void set_vga_cursor(uint32_t position) {
    if (position >= 2000u) position = 1999u;
    uint16_t port = 0x3D4;
    uint8_t value = 0x0F;
    __asm__ volatile("outb %0, %w1" : : "a"(value), "d"(port));
    port = 0x3D5; value = (uint8_t)position;
    __asm__ volatile("outb %0, %w1" : : "a"(value), "d"(port));
    port = 0x3D4; value = 0x0E;
    __asm__ volatile("outb %0, %w1" : : "a"(value), "d"(port));
    port = 0x3D5; value = (uint8_t)(position >> 8);
    __asm__ volatile("outb %0, %w1" : : "a"(value), "d"(port));
}

static int32_t vga_write(const char *text, uint8_t attribute) {
    if (!text || video_mode != SLOPOS_VIDEO_TEXT) return -1;
    uint32_t written = 0;
    while (*text) {
        char ch = *text++;
        if (ch == '\n') text_cursor = (text_cursor / 80u + 1u) * 80u;
        else if (ch == '\r') text_cursor = (text_cursor / 80u) * 80u;
        else if (ch == '\b') { if (text_cursor) --text_cursor; VGA_TEXT_MEMORY[text_cursor] = ((uint16_t)attribute << 8) | ' '; }
        else { if (text_cursor < 2000) VGA_TEXT_MEMORY[text_cursor] = ((uint16_t)attribute << 8) | (uint8_t)ch; ++text_cursor; }
        if (text_cursor >= 2000) {
            for (uint32_t i = 0; i < 1920; ++i) VGA_TEXT_MEMORY[i] = VGA_TEXT_MEMORY[i + 80];
            for (uint32_t i = 1920; i < 2000; ++i) VGA_TEXT_MEMORY[i] = ((uint16_t)attribute << 8) | ' ';
            text_cursor = 1920;
        }
        ++written;
    }
    set_vga_cursor(text_cursor);
    return (int32_t)written;
}

static int32_t schedule_next(void) {
    for (uint32_t step = 1; step <= MAX_PROCESSES; ++step) {
        uint32_t next = (current_process + step) % MAX_PROCESSES;
        if (processes[next].state == 1) {
            uint32_t previous = current_process;
            if (next == previous) return 0;
            current_process = next;
            switch_context(&processes[previous].saved_stack, processes[next].saved_stack);
            return 0;
        }
    }
    return -1;
}

static void process_start(void) {
    void (*entry)(void) = processes[current_process].entry;
    ((void (*)(uint32_t, char **))entry)(processes[current_process].argument_count,
                                       processes[current_process].arguments);
    processes[current_process].exit_status = 0;
    processes[current_process].state = 2;
    if (process_count) --process_count;
    if (schedule_next() < 0) for (;;) __asm__ volatile("hlt");
    for (;;) __asm__ volatile("hlt");
}

static int32_t spawn_process_args(void (*entry)(void), uint32_t argument_count,
                                  char **arguments) {
    if (!entry || process_count >= MAX_PROCESSES) return -1;
    for (uint32_t i = 1; i < MAX_PROCESSES; ++i) {
        if (processes[i].state != 0) continue;
        uint32_t stack_top = PROCESS_STACK_BASE + (i + 1u) * PROCESS_STACK_SIZE;
        uint32_t *stack = (uint32_t *)stack_top;
        *--stack = (uint32_t)process_start;
        *--stack = 0; /* ebp */
        *--stack = 0; /* ebx */
        *--stack = 0; /* esi */
        *--stack = 0; /* edi */
        processes[i].saved_stack = (uint32_t)stack;
        processes[i].entry = entry;
        processes[i].argument_count = argument_count;
        processes[i].arguments = arguments;
        processes[i].exit_status = 0;
        processes[i].vty_id = processes[current_process].vty_id;
        processes[i].parent_id = (uint8_t)current_process;
        processes[i].state = 1;
        ++process_count;
        return (int32_t)i;
    }
    return -1;
}

static int32_t spawn_process(void (*entry)(void)) {
    return spawn_process_args(entry, 0, 0);
}

static uint32_t executable_address(const char *path) {
    if (path_equals(path, "/bin/slopsh")) return SHELL_ADDRESS;
    if (path_equals(path, "/bin/slopdex")) return DESKTOP_ADDRESS;
    if (path_equals(path, "/bin/sloptxt")) return EDITOR_ADDRESS;
    if (path_equals(path, "/bin/fetch")) return FETCH_ADDRESS;
    if (path_equals(path, "/bin/brainfuck")) return BRAINFUCK_ADDRESS;
    if (path_equals(path, "/apps/terminal")) return APP_TERMINAL_ADDRESS;
    if (path_equals(path, "/apps/paint")) return APP_PAINT_ADDRESS;
    if (path_equals(path, "/apps/filemanager")) return APP_FILES_ADDRESS;
    if (path_equals(path, "/apps/texteditor")) return APP_TEXT_ADDRESS;
    if (path_equals(path, "/apps/tris")) return APP_TRIS_ADDRESS;
    if (path_equals(path, "/apps/snake")) return APP_SNAKE_ADDRESS;
    if (path_equals(path, "/apps/flappybird")) return APP_FLAPPY_ADDRESS;
    if (path_equals(path, "/apps/minesweeper")) return APP_MINES_ADDRESS;
    return 0;
}

static int is_gui_entry(uint32_t address) {
    return address == APP_TERMINAL_ADDRESS || address == APP_PAINT_ADDRESS ||
           address == APP_FILES_ADDRESS || address == APP_TEXT_ADDRESS ||
           address == APP_TRIS_ADDRESS || address == APP_SNAKE_ADDRESS ||
           address == APP_FLAPPY_ADDRESS || address == APP_MINES_ADDRESS;
}

static int process_descends_from(uint32_t child, uint32_t ancestor) {
    for (uint32_t depth = 0; depth < MAX_PROCESSES; ++depth) {
        if (child == ancestor) return 1;
        if (child >= MAX_PROCESSES || processes[child].parent_id == child) return 0;
        uint32_t parent = processes[child].parent_id;
        if (parent == child) return 0;
        child = parent;
    }
    return 0;
}

static int32_t execute_file(const char *path, uint32_t argument_count,
                             char **arguments) {
    if (!fs_is_valid() || !valid_path(path)) return -1;
    if (argument_count > 16 || (argument_count && !arguments)) return -1;
    fs_entry_t *entry = find_entry(path);
    if (!entry || entry->attributes == SLOPOS_ENTRY_DIRECTORY ||
        entry->first_sector < FS_DATA_START || entry->first_sector >= FS_SECTORS ||
        !entry->size_bytes || entry->size_bytes > EXEC_LIMIT) return -1;
    uint32_t sectors = sectors_for_bytes(entry->size_bytes);
    if (sectors > FS_SECTORS - entry->first_sector) return -1;
    uint32_t address = executable_address(path);
    if (!address) return -1;
    for (uint32_t i = 0; i < MAX_PROCESSES; ++i)
        if (processes[i].state == 1 && processes[i].entry == (void (*)(void))address) {
            if (address == SHELL_ADDRESS)
                return spawn_process_args((void (*)(void))address, argument_count, arguments);
            return -1; /* non-shell fixed-address command slots are single-instance */
        }
    zero_bytes((void *)address, address == DESKTOP_ADDRESS ? 256u * 1024u : EXEC_LIMIT);
    copy_bytes((void *)address,
               file_system + entry->first_sector * SECTOR_SIZE,
               entry->size_bytes);
    return spawn_process_args((void (*)(void))address, argument_count, arguments);
}

static void framebuffer_rect(uint32_t xy, uint32_t wh, uint8_t color) {
    uint32_t x = xy & 0xFFFFu;
    uint32_t y = xy >> 16;
    uint32_t width = wh & 0xFFFFu;
    uint32_t height = wh >> 16;
    if (x >= SLOPOS_FB_WIDTH || y >= SLOPOS_FB_HEIGHT) return;
    if (width > SLOPOS_FB_WIDTH - x) width = SLOPOS_FB_WIDTH - x;
    if (height > SLOPOS_FB_HEIGHT - y) height = SLOPOS_FB_HEIGHT - y;
    for (uint32_t row = y; row < y + height; ++row)
        for (uint32_t col = x; col < x + width; ++col)
            VGA_MEMORY[row * SLOPOS_FB_WIDTH + col] = color;
}

int32_t syscall_dispatch(uint32_t number, uint32_t a, uint32_t b, uint32_t c) {
    switch (number) {
    case SYS_GETPID:
        return (int32_t)current_process;
    case SYS_YIELD:
        return schedule_next() < 0 ? 0 : 0;
    case SYS_EXIT:
        processes[current_process].exit_status = (int32_t)a;
        processes[current_process].state = 2;
        if (process_count) --process_count;
        if (schedule_next() < 0) for (;;) __asm__ volatile("hlt");
        return 0;
    case SYS_MEM_ALLOC:
        return (int32_t)allocate_memory(a);
    case SYS_MEM_FREE:
        return free_memory(a);
    case SYS_FILE_OPEN:
        return fs_is_valid() ? open_file((const char *)a, b) : -1;
    case SYS_FILE_READ:
        return fs_is_valid() ? read_file((int32_t)a, (void *)b, c) : -1;
    case SYS_FILE_WRITE:
        return fs_is_valid() ? write_file((int32_t)a, (const void *)b, c) : -1;
    case SYS_FILE_SEEK:
        if ((int32_t)a < 0 || a >= MAX_OPEN_FILES || !open_files[a].used ||
            b > (FS_SECTORS - FS_DATA_START) * SECTOR_SIZE) return -1;
        open_files[a].offset = b;
        return (int32_t)b;
    case SYS_FILE_CLOSE:
        if (a >= MAX_OPEN_FILES || !open_files[a].used) return -1;
        open_files[a].used = 0;
        return 0;
    case SYS_FB_CLEAR:
        if (video_mode != SLOPOS_VIDEO_FRAMEBUFFER) return -1;
        for (uint32_t i = 0; i < SLOPOS_FB_PIXELS; ++i) VGA_MEMORY[i] = (uint8_t)a;
        return 0;
    case SYS_FB_PIXEL: {
        if (video_mode != SLOPOS_VIDEO_FRAMEBUFFER) return -1;
        uint32_t x = a & 0xFFFFu;
        uint32_t y = a >> 16;
        if (x >= SLOPOS_FB_WIDTH || y >= SLOPOS_FB_HEIGHT) return -1;
        VGA_MEMORY[y * SLOPOS_FB_WIDTH + x] = (uint8_t)b;
        return 0;
    }
    case SYS_FB_RECT:
        if (video_mode != SLOPOS_VIDEO_FRAMEBUFFER) return -1;
        framebuffer_rect(a, b, (uint8_t)c);
        return 0;
    case SYS_DIR_MKDIR:
        return fs_is_valid() ? make_directory((const char *)a) : -1;
    case SYS_DIR_READ:
        return fs_is_valid() ? read_directory((const char *)a, b, (slopos_dirent_t *)c) : -1;
    case SYS_PROC_SPAWN:
        return spawn_process((void (*)(void))a);
    case SYS_PROC_WAIT:
        if (a >= MAX_PROCESSES || a == current_process || processes[a].state == 0) return -1;
        while (processes[a].state == 1) (void)schedule_next();
        {
            int32_t status = processes[a].exit_status;
            processes[a].state = 0;
            processes[a].entry = 0;
            return status;
        }
    case SYS_VIDEO_SET:
        if (a > SLOPOS_VIDEO_FRAMEBUFFER) return -1;
        if (processes[current_process].vty_id)
            return a == SLOPOS_VIDEO_TEXT ? 0 : -1;
        if (video_mode == a) return 0;
        if (bios_set_video_mode(a) != 0) return -1;
        video_mode = (uint8_t)a;
        text_cursor = 0;
        if (video_mode == SLOPOS_VIDEO_TEXT) set_vga_cursor(text_cursor);
        return 0;
    case SYS_VGA_CLEAR:
        if (processes[current_process].vty_id) {
            vty_t *vty = get_vty(processes[current_process].vty_id);
            if (!vty) return -1;
            for (uint32_t i = 0; i < 2000; ++i) vty->cells[i] = ((uint16_t)(uint8_t)a << 8) | ' ';
            vty->cursor = 0;
            return 0;
        }
        if (video_mode != SLOPOS_VIDEO_TEXT) return -1;
        for (uint32_t i = 0; i < 2000; ++i) VGA_TEXT_MEMORY[i] = ((uint16_t)(uint8_t)a << 8) | ' ';
        text_cursor = 0;
        set_vga_cursor(text_cursor);
        return 0;
    case SYS_VGA_WRITE:
        return processes[current_process].vty_id
            ? vty_write(get_vty(processes[current_process].vty_id), (const char *)a, (uint8_t)b)
            : vga_write((const char *)a, (uint8_t)b);
    case SYS_KEY_READ:
        return keyboard_read();
    case SYS_VGA_CURSOR:
        if (a >= 2000u) return -1;
        if (processes[current_process].vty_id) {
            vty_t *vty = get_vty(processes[current_process].vty_id);
            if (!vty) return -1;
            vty->cursor = (uint16_t)a;
            return 0;
        }
        if (video_mode != SLOPOS_VIDEO_TEXT) return -1;
        text_cursor = a;
        set_vga_cursor(text_cursor);
        return 0;
    case SYS_KEY_EVENT:
        if (processes[current_process].vty_id)
            return vty_read_event(get_vty(processes[current_process].vty_id));
        return (int32_t)(bios_read_key() & 0xFFFFu);
    case SYS_KEY_POLL:
        return keyboard_poll();
    case SYS_MOUSE_READ:
        return mouse_read((slopos_mouse_event_t *)a);
    case SYS_FB_CAPTURE:
        if (video_mode != SLOPOS_VIDEO_FRAMEBUFFER || !a) return -1;
        copy_bytes((void *)a, (const void *)VGA_MEMORY, SLOPOS_FB_PIXELS);
        return (int32_t)SLOPOS_FB_PIXELS;
    case SYS_FB_PASTE:
        if (video_mode != SLOPOS_VIDEO_FRAMEBUFFER || !a) return -1;
        copy_bytes((void *)VGA_MEMORY, (const void *)a, SLOPOS_FB_PIXELS);
        return (int32_t)SLOPOS_FB_PIXELS;
    case SYS_VTY_CREATE:
        return vty_create();
    case SYS_VTY_READ: {
        vty_t *vty = get_vty(a);
        slopos_vty_snapshot_t *snapshot = (slopos_vty_snapshot_t *)b;
        if (!vty || !snapshot) return -1;
        copy_bytes(snapshot->cells, vty->cells, sizeof(vty->cells));
        snapshot->cursor = vty->cursor;
        return 0;
    }
    case SYS_VTY_KEY: {
        vty_t *vty = get_vty(a);
        if (!vty || vty->input_count >= VTY_INPUT_SIZE) return -1;
        uint32_t tail = (vty->input_head + vty->input_count) % VTY_INPUT_SIZE;
        vty->input[tail] = (uint16_t)b;
        ++vty->input_count;
        return 0;
    }
    case SYS_VTY_CLOSE: {
        vty_t *vty = get_vty(a);
        if (!vty) return -1;
        vty->active = 0;
        if (processes[current_process].vty_id == a) processes[current_process].vty_id = 0;
        return 0;
    }
    case SYS_PROC_POLL:
        if (a >= MAX_PROCESSES || a == current_process || processes[a].state == 0) return -1;
        if (processes[a].state == 1) return 1;
        processes[a].state = 0;
        processes[a].entry = 0;
        return 0;
    case SYS_PROC_GUI_CHILD:
        if (a >= MAX_PROCESSES || processes[a].state == 0) return 0;
        for (uint32_t i = 1; i < MAX_PROCESSES; ++i)
            if (processes[i].state == 1 &&
                is_gui_entry((uint32_t)processes[i].entry) &&
                process_descends_from(i, a)) return 1;
        return 0;
    case SYS_SYSINFO:
        return get_system_info((slopos_sysinfo_t *)a);
    case SYS_PROC_EXEC:
        return execute_file((const char *)a, b, (char **)c);
    case SYS_FILE_DELETE:
        return fs_is_valid() ? delete_file((const char *)a) : -1;
    case SYS_DIR_RMDIR:
        return fs_is_valid() ? remove_directory((const char *)a) : -1;
    case SYS_SHUTDOWN:
        machine_shutdown();
    case SYS_REBOOT: {
        __asm__ volatile("cli" ::: "memory");
        uint8_t command = 0xFE;
        for (uint32_t i = 0; i < 100000u; ++i) {
            uint8_t status;
            __asm__ volatile("inb $0x64, %0" : "=a"(status));
            if (!(status & 2u)) break;
        }
        __asm__ volatile("outb %0, $0x64" : : "a"(command));
        for (uint32_t i = 0; i < 100000u; ++i) __asm__ volatile("pause");
        idt_pointer_t empty = {0, 0};
        __asm__ volatile("lidt %0; int3" : : "m"(empty) : "memory");
        for (;;) __asm__ volatile("hlt");
    }
    default:
        return -1;
    }
}

static void stop_with_color(uint8_t color) {
    for (uint32_t i = 0; i < SLOPOS_FB_PIXELS; ++i) VGA_MEMORY[i] = color;
    for (;;) __asm__ volatile("hlt");
}

static void machine_shutdown(void) {
    __asm__ volatile("cli" ::: "memory");
    __asm__ volatile("outw %0, %1" : : "a"((uint16_t)0x2000), "Nd"((uint16_t)0x0604));
    __asm__ volatile("outw %0, %1" : : "a"((uint16_t)0x2000), "Nd"((uint16_t)0xB004));
    __asm__ volatile("outw %0, %1" : : "a"((uint16_t)0x3400), "Nd"((uint16_t)0x4004));
    for (;;) __asm__ volatile("hlt");
}

void main(void) {
    initialize_heap();
    initialize_idt();
    initialize_mouse();
    video_mode = SLOPOS_VIDEO_FRAMEBUFFER;
    current_process = 0;
    processes[0].state = 1;
    process_count = 1;
    if (!fs_is_valid()) stop_with_color(4);
    fs_entry_t *init = find_entry("/init");
    if (!init || init->first_sector < FS_DATA_START || init->first_sector >= FS_SECTORS ||
        !init->size_bytes || init->size_bytes > INIT_LIMIT ||
        init->size_bytes > FS_BYTES - init->first_sector * SECTOR_SIZE)
        stop_with_color(4);
    copy_bytes((void *)INIT_ADDRESS,
               file_system + init->first_sector * SECTOR_SIZE,
               init->size_bytes);
    if (bios_set_video_mode(SLOPOS_VIDEO_TEXT) != 0) stop_with_color(4);
    video_mode = SLOPOS_VIDEO_TEXT;
    text_cursor = 0;
    for (uint32_t i = 0; i < 2000; ++i) VGA_TEXT_MEMORY[i] = 0x0720;
    set_vga_cursor(0);
    (void)vga_write("SlopOS Kernel Loaded.\n", 0x0F);
    void (*init_entry)(void) = (void (*)(void))INIT_ADDRESS;
    init_entry();
    machine_shutdown();
}
