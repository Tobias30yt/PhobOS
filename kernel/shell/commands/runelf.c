#include "console.h"
#include "elf_app.h"
#include "ph_libc.h"
#include "runtime.h"
#define MAX_IMAGE (8u * 1024u * 1024u)
static uint64_t get(const unsigned char *p, unsigned n) {
    uint64_t v = 0;
    for (unsigned i = 0; i < n; i++)
        v |= (uint64_t)p[i] << (8 * i);
    return v;
}
#define U(p, n) get((p), (n))
/* Synchronous service ABI; no privilege transition or pointer isolation yet. */
static int owned[16];
static int64_t service(uint64_t n, uint64_t a, uint64_t b, uint64_t c) {
    switch (n) {
    case PH_SYS_WRITE:
        if (a != 1 && a != 2)
            return -1;
        return ph_write((int)a, (const void *)(uintptr_t)b, (size_t)c);
    case PH_SYS_UPTIME:
        return ph_monotonic_ms();
    case PH_SYS_OPEN: {
        if (b != PH_O_RDONLY)
            return -1;
        for (int i = 0; i < 16; i++)
            if (owned[i] < 0) {
                int fd = ph_open((const char *)(uintptr_t)a, PH_O_RDONLY);
                if (fd < 0)
                    return -1;
                owned[i] = fd;
                return i + 3;
            }
        return -1;
    }
    case PH_SYS_READ:
    case PH_SYS_CLOSE:
    case PH_SYS_SEEK: {
        if (a < 3 || a >= 19 || owned[a - 3] < 0)
            return -1;
        int fd = owned[a - 3];
        if (n == PH_SYS_READ)
            return ph_read(fd, (void *)(uintptr_t)b, (size_t)c);
        if (n == PH_SYS_SEEK)
            return ph_lseek(fd, (int64_t)b, (int)c);
        int rc = ph_close(fd);
        owned[a - 3] = -1;
        return rc;
    }
    default:
        return -38;
    }
}
void command_runelf(char *args) {
    if (!*args) {
        console_writeln("Usage: runelf HELLO.ELF");
        return;
    }
    PH_FILE *f = ph_fopen(args, "rb");
    if (!f) {
        console_writeln("ELF: file not found");
        return;
    }
    unsigned char *file = 0, *image = 0;
    const char *error = "ELF: unsupported or malformed image";
    if (ph_fseek(f, 0, 2))
        goto done;
    int64_t size = ph_ftell(f);
    if (size < 64 || size > MAX_IMAGE || ph_fseek(f, 0, 0))
        goto done;
    file = ph_malloc((size_t)size);
    if (!file) {
        error = "ELF: out of memory";
        goto done;
    }
    if (ph_fread(file, 1, (size_t)size, f) != (size_t)size)
        goto done;
    if (memcmp(file, "\177ELF\2\1\1", 7) || U(file + 16, 2) != 2 || U(file + 18, 2) != 62 ||
        U(file + 20, 4) != 1 || U(file + 52, 2) != 64 || U(file + 54, 2) != 56)
        goto done;
    uint64_t off = U(file + 32, 8), count = U(file + 56, 2), entry = U(file + 24, 8), span = 0;
    int executable = 0, loads = 0;
    if (!count || count > 64 || off > (uint64_t)size || count * 56 > (uint64_t)size - off)
        goto done;
    for (uint64_t i = 0; i < count; i++) {
        const unsigned char *p = file + off + i * 56;
        uint64_t type = U(p, 4);
        if (type == 2 || type == 3 || type == 7)
            goto done;
        if (type != 1)
            continue;
        uint64_t pos = U(p + 8, 8), va = U(p + 16, 8), fs = U(p + 32, 8), ms = U(p + 40, 8);
        if (++loads != 1 || va != 0 || !ms || ms > MAX_IMAGE || fs > ms || pos > (uint64_t)size ||
            fs > (uint64_t)size - pos || U(p + 48, 8) > 4096)
            goto done;
        span = ms;
        executable = (U(p + 4, 4) & 1) && entry < fs;
    }
    if (!executable || !span)
        goto done;
    image = ph_calloc(1, (size_t)span + 4095);
    if (!image) {
        error = "ELF: out of memory";
        goto done;
    }
    unsigned char *base = (unsigned char *)(((uintptr_t)image + 4095) & ~(uintptr_t)4095);
    for (uint64_t i = 0; i < count; i++) {
        const unsigned char *p = file + off + i * 56;
        if (U(p, 4) == 1)
            memcpy(base, file + U(p + 8, 8), (size_t)U(p + 32, 8));
    }
    for (int i = 0; i < 16; i++)
        owned[i] = -1;
    const PhElfAPI api = {2, console_putchar, console_writeln, service};
    console_writeln("ELF: running trusted kernel app");
    int rc = ((int (*)(const PhElfAPI *))(uintptr_t)(base + entry))(&api);
    for (int i = 0; i < 16; i++)
        if (owned[i] >= 0) {
            ph_close(owned[i]);
            owned[i] = -1;
        }
    console_write("ELF: exit ");
    if (rc < 0)
        console_putchar('-');
    console_write_uint(rc < 0 ? 0u - (uint32_t)rc : (uint32_t)rc);
    console_putchar('\n');
    error = 0;
done:
    if (image)
        ph_free(image);
    if (file)
        ph_free(file);
    ph_fclose(f);
    if (error)
        console_writeln(error);
}
/* Backpressure is the polite way of saying "slow down, friend." */
