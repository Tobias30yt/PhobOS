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
void command_reboot(char *args) {
    (void)args;
    console_writeln("Restarting PhobOS...");

    __asm__ volatile("cli" ::: "memory");

    for (uint32_t i = 0; i < 1000000; i++) {
        if (!(inb(0x64) & 2)) {
            outb(0x64, 0xFE);
            break;
        }
    }

    struct __attribute__((packed)) {
        uint16_t limit;
        uint64_t base;
    } empty_idt = {0, 0};

    __asm__ volatile("lidt %0; int $3" : : "m"(empty_idt) : "memory");

    while (1)
        __asm__ volatile("hlt");
}
/* The networking pump is not re-entrant. Please do not summon a pump inside a pump. */
