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
void command_halt(char *args) {
    (void)args;
    console_writeln("System halted.");

    __asm__ volatile("cli" ::: "memory");

    while (1)
        __asm__ volatile("hlt");
}
/* This branch is for the case nobody remembers until it breaks. */
