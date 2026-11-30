#include <stdint.h>
#include "syscall.h"

#define BUFFER_CAPACITY 4096u
#define SCREEN_COLUMNS 80u
#define DOCUMENT_ROWS 22u

static char text_buffer[BUFFER_CAPACITY + 1];

static uint32_t text_length(const char *text) {
    uint32_t length = 0;
    while (text[length]) ++length;
    return length;
}

static void print(const char *text) {
    (void)slopos_call(SYS_VGA_WRITE, (uint32_t)text, 0x0F, 0);
}

static void print_line(const char *text) {
    print(text);
    print("\n");
}

static void place_text(char *row, uint32_t column, const char *text,
                       uint32_t limit) {
    for (uint32_t i = 0; text[i] && i < limit && column + i < SCREEN_COLUMNS; ++i)
        row[column + i] = text[i];
}

static uint32_t line_start(uint32_t line) {
    uint32_t current = 0;
    for (uint32_t i = 0; i < text_length(text_buffer); ++i) {
        if (current == line) return i;
        if (text_buffer[i] == '\n') ++current;
    }
    return text_length(text_buffer);
}

static uint32_t line_end(uint32_t start) {
    while (text_buffer[start] && text_buffer[start] != '\n') ++start;
    return start;
}

static void cursor_line_column(uint32_t cursor, uint32_t *line, uint32_t *column) {
    *line = 0;
    uint32_t start = 0;
    for (uint32_t i = 0; i < cursor; ++i) {
        if (text_buffer[i] == '\n') {
            ++*line;
            start = i + 1;
        }
    }
    *column = cursor - start;
}

static void render(const char *path, uint32_t cursor, uint32_t top_line,
                   uint32_t left_column, int modified, const char *message) {
    char frame[25][SCREEN_COLUMNS + 1];
    uint32_t line, column;
    cursor_line_column(cursor, &line, &column);
    for (uint32_t row = 0; row < 25; ++row) {
        for (uint32_t col = 0; col < SCREEN_COLUMNS; ++col) frame[row][col] = ' ';
        frame[row][SCREEN_COLUMNS] = '\0';
    }
    place_text(frame[0], 0, "SlopTxt | ", SCREEN_COLUMNS);
    place_text(frame[0], 10, path, SCREEN_COLUMNS - 10);

    for (uint32_t row = 0; row < DOCUMENT_ROWS; ++row) {
        uint32_t start = line_start(top_line + row);
        uint32_t end = line_end(start);
        if (start + left_column < end) {
            uint32_t visible_start = start + left_column;
            uint32_t count = end - visible_start;
            place_text(frame[row + 1], 0, text_buffer + visible_start, count);
        }
    }

    place_text(frame[23], 0, modified ? "[modified] " : "[saved] ", SCREEN_COLUMNS);
    if (message)
        place_text(frame[23], modified ? 11 : 8, message, SCREEN_COLUMNS);
    place_text(frame[24], 0,
               "Ctrl-S Save | Ctrl-Q Quit (press twice to discard) | Arrows/Home/End/Del",
               SCREEN_COLUMNS - 1);
    frame[24][SCREEN_COLUMNS - 1] = '\0';

    (void)slopos_call(SYS_VGA_CLEAR, 0x07, 0, 0);
    for (uint32_t row = 0; row < 24; ++row) {
        print(frame[row]);
        (void)slopos_call(SYS_VGA_CURSOR, (row + 1) * SCREEN_COLUMNS, 0, 0);
    }
    print(frame[24]);

    uint32_t screen_row = line >= top_line ? line - top_line + 1 : 1;
    uint32_t screen_column = column >= left_column ? column - left_column : 0;
    if (screen_row >= DOCUMENT_ROWS + 1) screen_row = DOCUMENT_ROWS;
    if (screen_column >= SCREEN_COLUMNS) screen_column = SCREEN_COLUMNS - 1;
    (void)slopos_call(SYS_VGA_CURSOR,
                      screen_row * SCREEN_COLUMNS + screen_column, 0, 0);
}

static int load_file(const char *path, uint32_t *length) {
    int32_t fd = slopos_call(SYS_FILE_OPEN, (uint32_t)path,
                             FILE_READ | FILE_WRITE | FILE_CREATE, 0);
    if (fd < 0) return -1;

    int32_t total = 0;
    while ((uint32_t)total < BUFFER_CAPACITY) {
        int32_t count = slopos_call(SYS_FILE_READ, (uint32_t)fd,
                                    (uint32_t)(text_buffer + total),
                                    BUFFER_CAPACITY - (uint32_t)total);
        if (count <= 0) break;
        total += count;
    }
    char overflow;
    int32_t extra = slopos_call(SYS_FILE_READ, (uint32_t)fd,
                                (uint32_t)&overflow, 1);
    (void)slopos_call(SYS_FILE_CLOSE, (uint32_t)fd, 0, 0);
    if (extra > 0) return -2;
    *length = (uint32_t)total;
    text_buffer[*length] = '\0';
    return 0;
}

static int save_file(const char *path, uint32_t length) {
    int32_t fd = slopos_call(SYS_FILE_OPEN, (uint32_t)path,
                             FILE_READ | FILE_WRITE | FILE_TRUNCATE, 0);
    if (fd < 0) return -1;
    int32_t result = length
        ? slopos_call(SYS_FILE_WRITE, (uint32_t)fd, (uint32_t)text_buffer, length)
        : 0;
    (void)slopos_call(SYS_FILE_CLOSE, (uint32_t)fd, 0, 0);
    return result == (int32_t)length ? 0 : -1;
}

static void insert_byte(uint32_t *length, uint32_t *cursor, char value) {
    if (*length >= BUFFER_CAPACITY) return;
    for (uint32_t i = *length; i > *cursor; --i) text_buffer[i] = text_buffer[i - 1];
    text_buffer[*cursor] = value;
    ++*length;
    ++*cursor;
    text_buffer[*length] = '\0';
}

static void delete_range(uint32_t *length, uint32_t position) {
    if (position >= *length) return;
    for (uint32_t i = position; i + 1 < *length; ++i)
        text_buffer[i] = text_buffer[i + 1];
    --*length;
    text_buffer[*length] = '\0';
}

void __attribute__((section(".text.start"))) _start(uint32_t argc, char **argv) {
    if (argc < 2 || !argv || !argv[1]) {
        print_line("usage: sloptxt path");
        return;
    }

    const char *path = argv[1];
    uint32_t length = 0;
    int loaded = load_file(path, &length);
    if (loaded == -2) {
        print_line("sloptxt: file exceeds the 4096 byte editor limit");
        return;
    }
    if (loaded < 0) {
        print_line("sloptxt: cannot open file");
        return;
    }

    uint32_t cursor = 0, top_line = 0, left_column = 0;
    int modified = 0, quit_armed = 0;
    const char *message = "";

    for (;;) {
        uint32_t line, column;
        cursor_line_column(cursor, &line, &column);
        if (line < top_line) top_line = line;
        if (line >= top_line + DOCUMENT_ROWS) top_line = line - DOCUMENT_ROWS + 1;
        if (column < left_column) left_column = column;
        if (column >= left_column + SCREEN_COLUMNS)
            left_column = column - SCREEN_COLUMNS + 1;
        render(path, cursor, top_line, left_column, modified, message);
        message = "";

        uint32_t key = (uint32_t)slopos_call(SYS_KEY_EVENT, 0, 0, 0);
        uint8_t ascii = (uint8_t)key;
        uint8_t scan = (uint8_t)(key >> 8);
        uint32_t old_cursor = cursor;

        if (ascii == 19) { /* Ctrl-S */
            if (save_file(path, length) == 0) { modified = 0; message = "saved"; }
            else message = "save failed";
            quit_armed = 0;
        } else if (ascii == 17) { /* Ctrl-Q */
            if (!modified || quit_armed) return;
            quit_armed = 1;
            message = "unsaved changes: Ctrl-Q again discards";
        } else if (scan == 0x4B) { /* Left */
            if (cursor) --cursor;
            quit_armed = 0;
        } else if (scan == 0x4D) { /* Right */
            if (cursor < length) ++cursor;
            quit_armed = 0;
        } else if (scan == 0x48) { /* Up */
            if (line) {
                uint32_t previous_start = line_start(line - 1);
                uint32_t previous_end = line_end(previous_start);
                cursor = previous_start + (column < previous_end - previous_start
                                               ? column : previous_end - previous_start);
            }
            quit_armed = 0;
        } else if (scan == 0x50) { /* Down */
            uint32_t next_start = line_end(line_start(line));
            if (text_buffer[next_start] == '\n') {
                ++next_start;
                uint32_t next_end = line_end(next_start);
                cursor = next_start + (column < next_end - next_start
                                           ? column : next_end - next_start);
            }
            quit_armed = 0;
        } else if (scan == 0x47) { /* Home */
            cursor -= column;
            quit_armed = 0;
        } else if (scan == 0x4F) { /* End */
            cursor = line_end(cursor - column);
            quit_armed = 0;
        } else if (scan == 0x53) { /* Delete */
            if (cursor < length) { delete_range(&length, cursor); modified = 1; }
            quit_armed = 0;
        } else if (ascii == '\b') {
            if (cursor) { --cursor; delete_range(&length, cursor); modified = 1; }
            quit_armed = 0;
        } else if (ascii == '\r' || ascii == '\n') {
            insert_byte(&length, &cursor, '\n');
            modified = 1;
            quit_armed = 0;
        } else if (ascii >= 32 && ascii < 127) {
            insert_byte(&length, &cursor, (char)ascii);
            if (cursor != old_cursor) modified = 1;
            quit_armed = 0;
        } else if (ascii) {
            quit_armed = 0;
        }
    }
}
