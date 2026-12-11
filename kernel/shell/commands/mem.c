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
void command_mem(char *args) {
    (void)args;
    uint32_t used = memory_get_used();
    uint32_t free = memory_get_free();

    console_write("Heap used: ");
    console_write_uint(used / 1024);
    console_writeln(" KiB");

    console_write("Heap free: ");
    console_write_uint(free / 1024);
    console_writeln(" KiB");

    console_write("Heap total: ");
    console_write_uint((used + free) / 1024);
    console_writeln(" KiB");
}
