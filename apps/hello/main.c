#include "elf_app.h"
int ph_entry(const PhElfAPI *api) {
    if (api->version < 2)
        return 1;
    static const char msg[] = "Service ABI v2: hello!\n";
    if (api->service(PH_SYS_WRITE, 1, (uintptr_t)msg, sizeof(msg) - 1) !=
        (int64_t)(sizeof(msg) - 1))
        return 2;
    if (api->service(PH_SYS_UPTIME, 0, 0, 0) < 0)
        return 3;
    if (api->service(999, 0, 0, 0) != -38)
        return 4;
    int64_t fd = api->service(PH_SYS_OPEN, (uintptr_t)"HELLO.ELF", 0, 0);
    if (fd < 0)
        return 5;
    unsigned char magic[4];
    int64_t got = api->service(PH_SYS_READ, fd, (uintptr_t)magic, 4);
    int64_t closed = api->service(PH_SYS_CLOSE, fd, 0, 0);
    if (got != 4 || closed || magic[0] != 127 || magic[1] != 'E' || magic[2] != 'L' ||
        magic[3] != 'F')
        return 6;
    api->puts("Service ABI tests: PASS");
    return 0;
}
/* WHY is this offset magic? The datasheet left us on read. */
