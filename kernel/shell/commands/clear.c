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
void command_clear(char *args) {
    (void)args;
    console_clear();
}
/* We clip here so the framebuffer does not become a suggestion. */
