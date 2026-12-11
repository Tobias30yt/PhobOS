#include "console.h"
#include "fat32.h"
#include "screenshot.h"

void command_screenshot(char *args) {
    char path[64];
    int result;
    if (args && *args) {
        unsigned n = 0;
        while (args[n] && args[n] != ' ' && n < sizeof(path) - 1) {
            path[n] = args[n];
            n++;
        }
        path[n] = 0;
        result = screenshot_save(path);
    } else {
        result = screenshot_save_auto(path, sizeof(path));
    }
    if (result) {
        if (result == -2)
            console_writeln("screenshot: not enough memory");
        else if (result == -3)
            console_writeln("screenshot: write failed (existing file or disk error)");
        else
            console_writeln("screenshot: capture failed");
        return;
    }
    console_write("Screenshot saved: ");
    console_writeln(path);
}

void command_screenshottest(char *args) {
    (void)args;
    char path[16];
    if (screenshot_save_auto(path, sizeof(path))) {
        console_writeln("SCREENSHOT FAIL: save failed");
        return;
    }
    FAT32File file;
    if (fat32_open(path, &file)) {
        console_writeln("SCREENSHOT FAIL: file not readable");
        return;
    }
    unsigned expected = screenshot_file_size();
    if (!expected || file.size != expected) {
        console_writeln("SCREENSHOT FAIL: wrong file size");
        return;
    }
    uint8_t header[2];
    if (fat32_read(&file, header, sizeof(header)) || header[0] != 'B' ||
        header[1] != 'M') {
        console_writeln("SCREENSHOT FAIL: invalid BMP header");
        return;
    }
    console_write("Screenshot file: ");
    console_write(path);
    console_write(" (");
    console_write_uint(file.size);
    console_writeln(" bytes)");
    console_writeln("SCREENSHOT PASS");
}
