#include "phobos.h"
void GD_CALL gd_entry(const GD_API *api) {
    if (api->version != GD_ABI)
        return;
    api->line("Settings - system information");
    api->system();
}
