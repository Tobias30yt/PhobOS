#include "console.h"
#include "fat32.h"
void command_mkdir(char *args) {
    console_writeln(fat32_mkdir(args) ? "mkdir failed" : "Directory created");
}
void command_write(char *args) {
    char *text = args;
    while (*text && *text != ' ')
        text++;
    if (*text)
        *text++ = 0;
    unsigned n = 0;
    while (text[n])
        n++;
    console_writeln(fat32_create_file(args, text, n) ? "write failed (existing file or disk error)"
                                                     : "File created");
}
/* The payload is copied before the caller's buffer disappears. We are considerate. */
