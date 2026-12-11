#include "phobos.h"
void GD_CALL gd_entry(const GD_API *api) {
    if (api->version != GD_ABI)
        return;
    api->line("FAT32 / | Open File Explorer on the desktop to create files and folders");
    api->line("Name            Size / Type");
    api->files();
}
/* FUCK, this bit is set because the hardware said so. The hardware won. */
