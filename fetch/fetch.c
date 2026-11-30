#include <stdint.h>
#include "syscall.h"

static void print(const char *text) {
    (void)slopos_call(SYS_VGA_WRITE, (uint32_t)text, 0x0F, 0);
}

static void print_number(uint32_t value) {
    char digits[11];
    uint32_t count = 0;
    do {
        digits[count++] = (char)('0' + value % 10u);
        value /= 10u;
    } while (value);
    while (count) {
        char out[2] = {digits[--count], '\0'};
        print(out);
    }
}

static void print_row(const char *logo, const char *detail) {
    print(logo);
    print(detail);
    print("\n");
}

void __attribute__((section(".text.start"))) _start(uint32_t argc, char **argv) {
    (void)argc;
    (void)argv;
    slopos_sysinfo_t info;
    if (slopos_call(SYS_SYSINFO, (uint32_t)&info, 0, 0) < 0) {
        print("fetch: system information unavailable\n");
        return;
    }

    /* Keep the shell's existing video mode; SlopSh invokes fetch in text mode. */
    print_row("   _____             ", info.os_name);
    print("  / ____|            Kernel: ");
    print(info.kernel_name);
    print("\n");

    print(" | (___              RAM heap: ");
    print_number((info.heap_used_bytes + 1023u) / 1024u);
    print(" / ");
    print_number(info.heap_total_bytes / 1024u);
    print(" KiB\n");

    print("  \\___ \\             Floppy: ");
    print_number((info.floppy_used_bytes + 1023u) / 1024u);
    print(" / ");
    print_number(info.floppy_total_bytes / 1024u);
    print(" KiB\n");
    print_row("  ____) |            ", "");
    print_row(" |_____/             ", "");
}
