#include "explorer.h"
#include "fat32.h"
#include "keyboard.h"
#include "timer.h"
#include <stdio.h>
#include <string.h>

#define TEXT_CAPACITY 2048
#define ENTRY_CAPACITY (GD_LINES - 2)
enum { BROWSE, PREVIEW, FOLDER_NAME, TEXT_NAME, TEXT_EDIT, DISCARD };
static char directory[256] = "/", name[13], text[TEXT_CAPACITY + 1];
static char status[GD_COLUMNS];
static FAT32DirEntry entries[ENTRY_CAPACITY];
static unsigned count, length, cursor, name_cursor, name_length, columns = 60;
static unsigned preview_first, preview_lines;
static int mode, previous_mode, selected = -1, clipped, cursor_row = -1;
static uint32_t last_click;

int explorer_scroll_preview(int delta) {
    if (mode != PREVIEW) return 0;
    int maximum = preview_lines > 16 ? (int)preview_lines - 16 : 0;
    int next = (int)preview_first + delta;
    preview_first = next < 0 ? 0 : next > maximum ? (unsigned)maximum : (unsigned)next;
    return 1;
}

static void message(const char *s) { snprintf(status, sizeof(status), "%s", s); }
static void collect(const FAT32DirEntry *entry) {
    if (entry->name[0] == '.') return;
    if (count == ENTRY_CAPACITY) { clipped = 1; return; }
    entries[count++] = *entry;
}
static int before(const FAT32DirEntry *a, const FAT32DirEntry *b) {
    int ad = !!(a->attributes & FAT32_ATTR_DIRECTORY);
    int bd = !!(b->attributes & FAT32_ATTR_DIRECTORY);
    return ad != bd ? ad > bd : strcmp(a->name, b->name) < 0;
}
static void refresh(void) {
    count = 0;
    clipped = 0;
    selected = -1;
    mode = BROWSE;
    int result = fat32_list_path(directory, collect);
    for (unsigned i = 1; i < count; i++) {
        FAT32DirEntry entry = entries[i];
        unsigned j = i;
        while (j && before(&entry, &entries[j - 1])) {
            entries[j] = entries[j - 1];
            j--;
        }
        entries[j] = entry;
    }
    message(result ? "Cannot read folder. Try Refresh."
            : clipped ? "Folder listing limited to 62 entries."
            : "Enter: open | Backspace: up | Ctrl+N: text | Ctrl+Shift+N: folder");
}
void explorer_init(void) { refresh(); }
int explorer_modal(void) { return mode >= FOLDER_NAME; }
int explorer_selected_row(void) { return mode == BROWSE && selected >= 0 ? selected + 2 : -1; }
int explorer_cursor_row(void) { return cursor_row; }
const char *explorer_status(void) { return status; }
const char *explorer_primary_label(void) { return mode == TEXT_EDIT ? "Save" : "Continue"; }

static int full_path(const char *leaf, char *out) {
    int n = snprintf(out, 256, "%s%s%s", directory, strcmp(directory, "/") ? "/" : "", leaf);
    return n >= 0 && n < 256;
}
static void parent(void) {
    unsigned n = strlen(directory);
    while (n > 1 && directory[n - 1] != '/') n--;
    if (n > 1) n--;
    directory[n] = 0;
    refresh();
}
static int valid_name(void) {
    unsigned base = 0, extension = 0;
    int dot = 0;
    for (unsigned i = 0; name[i]; i++) {
        char c = name[i];
        if (c == '.') {
            if (dot || !base) return 0;
            dot = 1;
        } else {
            if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-'))
                return 0;
            if (dot) extension++; else base++;
        }
    }
    return base && base <= 8 && extension <= 3 && (!dot || extension);
}
static void begin(int next) {
    mode = next;
    name[0] = text[0] = 0;
    length = cursor = name_length = name_cursor = 0;
    message("Name: 1-8 letters/digits, optional . plus 1-3 characters. Enter: continue");
}
static void save(void) {
    char full[256];
    FAT32File existing;
    if (!valid_name()) { message("Invalid name. Use 8.3 letters/digits, '-' or '_'."); return; }
    if (!full_path(name, full)) { message("Path is too long. Choose a shallower folder."); return; }
    if (!fat32_open(full, &existing)) {
        message("Name already exists. Choose another name; existing files are kept.");
        if (mode == TEXT_EDIT) { mode = TEXT_NAME; name_cursor = name_length; }
        return;
    }
    if (mode == TEXT_NAME) {
        mode = TEXT_EDIT;
        message("Write text | Arrows/Home/End: move | Ctrl+S: save | Esc: cancel");
        return;
    }
    int result = mode == FOLDER_NAME ? fat32_mkdir(full) : fat32_create_file(full, text, length);
    if (result) { message("Could not save (disk full, read-only or I/O error). Draft retained."); return; }
    int folder = mode == FOLDER_NAME;
    refresh();
    for (unsigned i = 0; i < count; i++)
        if (!strcmp(entries[i].name, name)) selected = i;
    snprintf(status, sizeof(status), "%s created: %s", folder ? "Folder" : "Text file", name);
}
void explorer_action(int action) {
    if (action == EXPLORER_CANCEL) {
        if (mode == DISCARD || mode == PREVIEW) { refresh(); return; }
        if (explorer_modal()) {
            if (length || name_length) {
                previous_mode = mode;
                mode = DISCARD;
                message("Discard this draft? Enter: keep editing | Esc or Cancel: discard");
            } else refresh();
        }
        return;
    }
    if (mode == DISCARD) {
        if (action == EXPLORER_SAVE) {
            mode = previous_mode;
            message("Draft retained. Ctrl+S: save | Esc: cancel");
        }
        return;
    }
    if (explorer_modal()) {
        if (action == EXPLORER_SAVE) save();
        return;
    }
    if (action == EXPLORER_UP) { if (mode == PREVIEW) refresh(); else parent(); }
    else if (action == EXPLORER_FOLDER) begin(FOLDER_NAME);
    else if (action == EXPLORER_TEXT) begin(TEXT_NAME);
    else if (action == EXPLORER_REFRESH) refresh();
}
static void open_selected(void) {
    if (selected < 0 || (unsigned)selected >= count) return;
    char full[256];
    FAT32DirEntry *entry = &entries[selected];
    if (!full_path(entry->name, full)) { message("Path is too long."); return; }
    if (entry->attributes & FAT32_ATTR_DIRECTORY) {
        snprintf(directory, sizeof(directory), "%s", full);
        refresh();
        return;
    }
    FAT32File file;
    if (fat32_open(full, &file) || file.size > TEXT_CAPACITY ||
        fat32_read(&file, text, TEXT_CAPACITY) != (int)file.size) {
        message("Preview unavailable. Maximum file size: 2 KiB.");
        return;
    }
    snprintf(name, sizeof(name), "%s", entry->name);
    length = file.size;
    text[length] = 0;
    cursor = 0;
    preview_first = 0;
    mode = PREVIEW;
    message("Preview | Page Up/Down: more text | Esc or Backspace: folder");
}
void explorer_click(int row) {
    if (mode != BROWSE) return;
    if (row == 1) { parent(); return; }
    if (row < 2 || (unsigned)(row - 2) >= count) return;
    uint32_t now = timer_get_ticks();
    int twice = selected == row - 2 && now - last_click < 500;
    selected = row - 2;
    last_click = now;
    if (twice) open_selected();
}
static unsigned line_start(unsigned pos) {
    while (pos && text[pos - 1] != '\n') pos--;
    return pos;
}
static unsigned line_end(unsigned pos) {
    while (pos < length && text[pos] != '\n') pos++;
    return pos;
}
static void edit(unsigned key, char *buffer, unsigned *size, unsigned *position, unsigned capacity) {
    unsigned p = *position, n = *size;
    if (key == KEY_LEFT && p) p--;
    else if (key == KEY_RIGHT && p < n) p++;
    else if (key == KEY_HOME) p = mode == TEXT_EDIT ? line_start(p) : 0;
    else if (key == KEY_END) p = mode == TEXT_EDIT ? line_end(p) : n;
    else if ((key == KEY_UP || key == KEY_DOWN) && mode == TEXT_EDIT) {
        unsigned start = line_start(p), column = p - start;
        if (key == KEY_UP && start) {
            unsigned end = start - 1;
            p = line_start(end) + column;
            if (p > end) p = end;
        } else if (key == KEY_DOWN && line_end(p) < n) {
            unsigned next = line_end(p) + 1, end = line_end(next);
            p = next + column;
            if (p > end) p = end;
        }
    } else if (key == 8 && p) {
        memmove(buffer + p - 1, buffer + p, n - p + 1); p--; n--;
    } else if (key == KEY_DELETE && p < n) {
        memmove(buffer + p, buffer + p + 1, n - p); n--;
    } else if ((key >= 32 && key < 127) || (key == '\n' && mode == TEXT_EDIT)) {
        if (n == capacity) message("Input limit reached. Delete text to make room.");
        else {
            memmove(buffer + p + 1, buffer + p, n - p + 1);
            buffer[p++] = (char)key; n++;
        }
    }
    *position = p; *size = n;
}
int explorer_key(unsigned key) {
    if (key == 27) {
        if (mode == BROWSE) return 0;
        explorer_action(EXPLORER_CANCEL); return 1;
    }
    if (key == KEY_NEW_FILE || key == KEY_NEW_FOLDER) {
        explorer_action(key == KEY_NEW_FILE ? EXPLORER_TEXT : EXPLORER_FOLDER); return 1;
    }
    if (key == KEY_SAVE) { if (explorer_modal()) explorer_action(EXPLORER_SAVE); return 1; }
    if (key >= KEY_OPEN_TERMINAL) return 0;
    if (mode == DISCARD) {
        if (key == '\n' || key == '\r') explorer_action(EXPLORER_SAVE);
        return 1;
    }
    if (mode == FOLDER_NAME || mode == TEXT_NAME) {
        if (key == '\n' || key == '\r') save();
        else {
            if (key >= 'a' && key <= 'z') key -= 'a' - 'A';
            edit(key, name, &name_length, &name_cursor, sizeof(name) - 1);
        }
        return 1;
    }
    if (mode == TEXT_EDIT) {
        if (key == '\r') key = '\n';
        edit(key, text, &length, &cursor, TEXT_CAPACITY);
        return 1;
    }
    if (key == 8) { explorer_action(EXPLORER_UP); return 1; }
    if (mode == PREVIEW) {
        unsigned step = key == KEY_UP || key == KEY_DOWN ? 1 : 16;
        if (key == KEY_UP || key == KEY_PAGEUP)
            preview_first = preview_first > step ? preview_first - step : 0;
        else if (key == KEY_DOWN || key == KEY_PAGEDOWN) {
            unsigned maximum = preview_lines > 16 ? preview_lines - 16 : 0;
            preview_first = preview_first + step < maximum ? preview_first + step : maximum;
        } else if (key == KEY_HOME) preview_first = 0;
        else if (key == KEY_END) preview_first = preview_lines > 16 ? preview_lines - 16 : 0;
        else return 0;
        return 1;
    }
    if (key == '\n' || key == '\r') { open_selected(); return 1; }
    if (key == KEY_UP || key == KEY_DOWN || key == KEY_HOME || key == KEY_END) {
        if (count) {
            if (key == KEY_HOME) selected = 0;
            else if (key == KEY_END) selected = count - 1;
            else if (key == KEY_DOWN && selected < (int)count - 1) selected++;
            else if (key == KEY_UP && selected > 0) selected--;
            else if (selected < 0) selected = 0;
        }
        return 1;
    }
    return 0;
}
static void line(GD_Output *out, const char *s) {
    if (out->count < GD_LINES) snprintf(out->lines[out->count++], GD_COLUMNS, "%s", s);
}
void explorer_render(GD_Output *out, unsigned width) {
    columns = width < 8 ? 8 : width > GD_COLUMNS - 2 ? GD_COLUMNS - 2 : width;
    out->count = 0;
    cursor_row = 0;
    line(out, directory);
    if (mode == BROWSE) {
        line(out, "[..] Parent directory");
        for (unsigned i = 0; i < count; i++) {
            char row[GD_COLUMNS];
            if (entries[i].attributes & FAT32_ATTR_DIRECTORY)
                snprintf(row, sizeof(row), "[DIR] %s", entries[i].name);
            else snprintf(row, sizeof(row), "      %-12s  %u bytes", entries[i].name, entries[i].size);
            line(out, row);
        }
        return;
    }
    if (mode == DISCARD) {
        line(out, "Discard unsaved draft?");
        line(out, "Enter / Continue: keep editing");
        line(out, "Esc / Cancel: discard draft");
        return;
    }
    if (mode == FOLDER_NAME || mode == TEXT_NAME) {
        line(out, mode == FOLDER_NAME ? "New folder name (8.3):" : "New text file name (8.3):");
        char shown[16];
        memcpy(shown, name, name_cursor);
        shown[name_cursor] = '|';
        memcpy(shown + name_cursor + 1, name + name_cursor, name_length - name_cursor + 1);
        line(out, shown);
        line(out, "Enter / Continue: next | Esc / Cancel: cancel");
        cursor_row = 2;
        return;
    }
    char heading[GD_COLUMNS];
    snprintf(heading, sizeof(heading), "%s | %u / 2048 bytes%s", name, length,
             mode == TEXT_EDIT ? " | New text" : " | Preview");
    line(out, heading);
    /* Keep a bounded slice around the caret even for thousands of empty lines. */
    unsigned caret_line = 0, col = 0;
    for (unsigned i = 0; i < cursor; i++) {
        if (text[i] == '\n') { caret_line++; col = 0; }
        else if (text[i] != '\r' && ++col == columns) { caret_line++; col = 0; }
    }
    unsigned first = mode == PREVIEW ? preview_first :
        caret_line >= GD_LINES - 3 ? caret_line - (GD_LINES - 4) : 0;
    unsigned row = 0;
    int caret_in_row = 0;
    char rendered[GD_COLUMNS];
    col = 0;
    for (unsigned i = 0; i <= length; i++) {
        if (mode == TEXT_EDIT && i == cursor) {
            if (row >= first && row - first < GD_LINES - 2) cursor_row = 2 + row - first;
            rendered[col++] = '|';
            caret_in_row = 1;
        }
        char c = text[i];
        if (i == length || c == '\n') {
            rendered[col] = 0;
            if (row >= first) line(out, rendered);
            col = 0; row++; caret_in_row = 0;
            if (i == length) break;
        } else if (c != '\r') {
            rendered[col++] = c >= 32 && c < 127 ? c : '.';
            /* The caret is an extra display character, not a byte in the file. */
            if (col >= columns + caret_in_row) {
                rendered[col] = 0;
                if (row >= first) line(out, rendered);
                col = 0; row++; caret_in_row = 0;
            }
        }
    }
    if (mode == PREVIEW) preview_lines = row;
}
