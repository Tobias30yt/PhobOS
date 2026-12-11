#include "console.h"
#include "fat32.h"
#include "framebuffer.h"
#include "glyph_cache.h"
#include "io.h"
#include "keyboard.h"
#include "memory.h"
#include "shell.h"
#include "timer.h"

#include "shell_commands.h"
void command_cat(char *filename) {
    if (!filename || !*filename) {
        console_writeln("Usage: cat <filename>");
        return;
    }

    FAT32File file;

    if (fat32_open(filename, &file) != 0) {
        console_writeln("File not found.");
        return;
    }

    if (file.attributes & FAT32_ATTR_DIRECTORY) {
        console_writeln("Cannot read directory.");
        return;
    }

    if (file.size > 65536) {
        console_writeln("File too large.");
        return;
    }

    if (file.size == 0) {
        console_putchar('\n');
        return;
    }

    char *buffer = kmalloc(file.size + 1);

    if (!buffer) {
        console_writeln("Out of memory.");
        return;
    }

    int bytes = fat32_read(&file, buffer, file.size);

    if (bytes < 0 || (uint32_t)bytes != file.size) {
        console_writeln("Unable to read file.");

        kfree(buffer);
        return;
    }

    buffer[bytes] = '\0';

    console_writeln(buffer);

    kfree(buffer);
}
