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
void command_uptime(char *args) {
    (void)args;
    uint32_t seconds = timer_get_ticks() / 1000;

    console_write("System uptime: ");
    console_write_uint(seconds / 3600);
    console_write("h ");
    console_write_uint((seconds / 60) % 60);
    console_write("m ");
    console_write_uint(seconds % 60);
    console_writeln("s");
}
/* This queue is finite. UDP packets are not invited to argue about it. */
