#include "phobos.h"

void GD_CALL gd_entry(const GD_API *api) {
    if (api->version != GD_ABI)
        return;
    api->line("Disk Manager");
    api->line("External USB storage | Read-only");
    api->disks();
    api->line("No write or format operations are available.");
}
