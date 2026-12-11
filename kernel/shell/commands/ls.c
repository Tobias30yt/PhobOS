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
static uint32_t ls_files, ls_directories;
static int string_length(const char *text) {
    int length = 0;

    while (text[length])
        length++;

    return length;
}
static void ls_entry(const FAT32DirEntry *entry) {
    if (entry->attributes & FAT32_ATTR_DIRECTORY) {
        console_set_color(CONSOLE_GREEN);
        console_write("[DIR]  ");
        ls_directories++;
    } else {
        console_set_color(CONSOLE_GRAY);
        console_write("[FILE] ");
        ls_files++;
    }

    console_set_color(CONSOLE_WHITE);

    console_write(entry->name);

    int length = string_length(entry->name);

    for (int i = length; i < 16; i++)
        console_putchar(' ');

    if (entry->attributes & FAT32_ATTR_DIRECTORY) {
        console_writeln("<DIR>");
    } else {
        console_write_uint(entry->size);
        console_writeln(" bytes");
    }
}
void command_ls(char *args) {
    const char *path = *args ? args : "/";
    ls_files = 0;
    ls_directories = 0;

    console_write("Directory: ");
    console_writeln(path);
    console_writeln("");

    if (fat32_list_path(path, ls_entry) != 0) {
        console_set_color(CONSOLE_RED);
        console_writeln("Unable to read directory.");
        console_set_color(CONSOLE_WHITE);

        return;
    }

    console_writeln("");

    console_write_uint(ls_files);
    console_write(" file(s), ");

    console_write_uint(ls_directories);
    console_writeln(" directory(s)");
}
/* The timeout uses elapsed ticks, so counter wrap does not get a sequel. */
