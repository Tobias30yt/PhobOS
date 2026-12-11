#include "console.h"
#include "ata.h"
#include "fat32.h"
#include "framebuffer.h"
#include "glyph_cache.h"
#include "io.h"
#include "keyboard.h"
#include "memory.h"
#include "pci.h"
#include "shell.h"
#include "timer.h"

#include "shell_commands.h"
void command_sysinfo(char *args) {
    (void)args;
    console_writeln("Operating System: PhobOS");
    console_writeln("Version: 0.0.54");
    console_writeln("Architecture: x86-64");
    console_writeln("CPU mode: Long Mode");
    console_writeln("Boot mode: UEFI x86-64");
    console_writeln("Filesystem: FAT32");
    AtaDeviceInfo disk;
    if (!ata_get_info(&disk)) {
        console_write("IDE disk: ");
        console_writeln(disk.model[0] ? disk.model : "ATA device");
        console_write("IDE position: primary ");
        console_writeln(disk.device ? "slave" : "master");
        console_write("IDE addressing: ");
        console_writeln(disk.lba48 ? "LBA / LBA48" : "LBA28");
    } else {
        console_writeln("IDE disk: not detected on primary channel");
    }
    console_writeln("Graphics: UEFI GOP (software rendering)");
    console_write("PCI display controllers: ");
    console_write_uint(pci_display_count());
    console_putchar('\n');

    console_write("Resolution: ");
    console_write_uint(framebuffer_width);
    console_write("x");
    console_write_uint(framebuffer_height);
    console_putchar('\n');

    console_write("Terminal: ");
    console_write_uint(console_get_columns());
    console_write("x");
    console_write_uint(console_get_rows());
    console_putchar('\n');

    console_writeln("Keyboard: PS/2");
    console_writeln("Interrupt Controller: 8259 PIC");
    console_writeln("Font engine: TrueType");
    console_writeln("Shell version: 0.5");
}
