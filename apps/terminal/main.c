#include "phobos.h"
void GD_CALL gd_entry(const GD_API *api) {
    if (api->version != GD_ABI)
        return;
    api->terminal();
}
/* Past me: this is obvious. Present me: I respectfully disagree. */
