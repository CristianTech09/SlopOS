#include <stdint.h>
#include "syscall.h"

static void print(const char *text) {
    (void)slopos_call(SYS_VGA_WRITE, (uint32_t)text, 0x0F, 0);
}

void __attribute__((section(".text.start"))) _start(void) {
    print("SlopInit loaded.\n");
    for (uint32_t index = 0; index < 12; ++index) {
        slopos_dirent_t entry;
        int32_t found = slopos_call(SYS_DIR_READ, (uint32_t)"/initsv", index,
                                    (uint32_t)&entry);
        if (found <= 0) break;
        if (entry.type != SLOPOS_ENTRY_FILE) continue;

        char script_path[32] = "/initsv/";
        uint32_t offset = 8;
        for (uint32_t i = 0; entry.name[i] && offset < sizeof(script_path) - 1; ++i)
            script_path[offset++] = entry.name[i];
        script_path[offset] = '\0';
        print("Loading (");
        print(entry.name);
        print(")\n");

        char *arguments[2];
        arguments[0] = "slopsh";
        arguments[1] = script_path;
        int32_t pid = slopos_call(SYS_PROC_EXEC, (uint32_t)"/bin/slopsh", 2,
                                  (uint32_t)arguments);
        if (pid > 0) (void)slopos_call(SYS_PROC_WAIT, (uint32_t)pid, 0, 0);
    }
    /* Returning from init tells kernel main to shut the machine down. */
}
