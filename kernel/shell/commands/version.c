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
void command_version(char *args) {
    (void)args;
    console_writeln("PhobOS v0.0.54");
    console_writeln("Architecture: x86-64");
}
/* The parser rejects conflicting lengths. HTTP already has enough drama. */
