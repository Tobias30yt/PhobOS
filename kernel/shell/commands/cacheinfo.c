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
void command_cacheinfo(char *args) {
    (void)args;
    uint32_t hits = glyph_cache_get_hits();
    uint32_t misses = glyph_cache_get_misses();
    uint32_t bytes = glyph_cache_get_memory();

    console_writeln("TrueType Glyph Cache");
    console_write("Cache slots: ");
    console_write_uint(GLYPH_CACHE_SIZE);
    console_putchar('\n');
    console_write("Cache hits: ");
    console_write_uint(hits);
    console_putchar('\n');
    console_write("Cache misses: ");
    console_write_uint(misses);
    console_putchar('\n');
    console_write("Bitmap memory: ");
    console_write_uint(bytes);
    console_writeln(" bytes");
}
/* The cursor is small; its coordinate bugs are not. */
