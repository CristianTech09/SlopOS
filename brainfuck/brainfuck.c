#include <stdint.h>
#include "syscall.h"

#define CODE_CAPACITY 4096u
#define TAPE_SIZE 30000u

static char code[CODE_CAPACITY];
static uint8_t tape[TAPE_SIZE];
static uint32_t brackets[CODE_CAPACITY];
static uint32_t stack[CODE_CAPACITY];

static void print(const char *text) {
    (void)slopos_call(SYS_VGA_WRITE, (uint32_t)text, 0x0F, 0);
}

static void error(const char *message) {
    print("brainfuck: ");
    print(message);
    print("\n");
}

void __attribute__((section(".text.start"))) _start(uint32_t argc, char **argv) {
    if (argc != 2 || !argv || !argv[1] || !argv[1][0]) {
        error("usage: brainfuck <file>");
        return;
    }

    int32_t fd = slopos_call(SYS_FILE_OPEN, (uint32_t)argv[1], FILE_READ, 0);
    if (fd < 0) {
        error("cannot open source file");
        return;
    }
    uint32_t length = 0;
    while (length < CODE_CAPACITY) {
        int32_t n = slopos_call(SYS_FILE_READ, (uint32_t)fd,
                                (uint32_t)(code + length), CODE_CAPACITY - length);
        if (n < 0) {
            (void)slopos_call(SYS_FILE_CLOSE, (uint32_t)fd, 0, 0);
            error("cannot read source file");
            return;
        }
        if (n == 0) break;
        length += (uint32_t)n;
    }
    (void)slopos_call(SYS_FILE_CLOSE, (uint32_t)fd, 0, 0);
    if (length == CODE_CAPACITY) {
        error("source exceeds 4095 bytes");
        return;
    }

    uint32_t depth = 0;
    for (uint32_t i = 0; i < length; ++i) {
        if (code[i] == '[') stack[depth++] = i;
        else if (code[i] == ']') {
            if (!depth) { error("unmatched ]"); return; }
            uint32_t open = stack[--depth];
            brackets[open] = i;
            brackets[i] = open;
        }
    }
    if (depth) { error("unmatched ["); return; }

    uint32_t pointer = 0;
    for (uint32_t pc = 0; pc < length; ++pc) {
        switch (code[pc]) {
        case '>': if (++pointer == TAPE_SIZE) pointer = 0; break;
        case '<': if (pointer == 0) pointer = TAPE_SIZE; --pointer; break;
        case '+': ++tape[pointer]; break;
        case '-': --tape[pointer]; break;
        case '.': { char out[2] = {(char)tape[pointer], '\0'}; print(out); break; }
        case ',': {
            int32_t key = slopos_call(SYS_KEY_READ, 0, 0, 0);
            tape[pointer] = key < 0 ? 0 : (uint8_t)key;
            break;
        }
        case '[': if (!tape[pointer]) pc = brackets[pc]; break;
        case ']': if (tape[pointer]) pc = brackets[pc]; break;
        default: break;
        }
    }
}
