#include "console.h"
#include "fat32.h"
#include "memory.h"
#include "native_runtime.h"
#include "ph_posix.h"
#include "runtime.h"
#include "timer.h"
int ph_errno;
static struct {
    uint8_t *data;
    size_t size, pos;
    int used;
} files[16];
/* The deployed standard library is immutable until the next boot. Each open
 * keeps its own cursor, while sharing one disk snapshot across imports. */
static uint8_t *python_zip;
static size_t python_zip_size;
static int fail(int e) {
    ph_errno = e;
    return -1;
}
void *ph_malloc(size_t n) {
    void *p = kmalloc(n ? n : 1);
    if (!p)
        ph_errno = 12;
    return p;
}
void *ph_calloc(size_t n, size_t s) {
    if (s && n > SIZE_MAX / s) {
        ph_errno = 12;
        return 0;
    }
    void *p = ph_malloc(n * s);
    if (p)
        memset(p, 0, n * s);
    return p;
}
void *ph_realloc(void *p, size_t n) {
    void *r = krealloc(p, n);
    if (!r && n)
        ph_errno = 12;
    return r;
}
void ph_free(void *p) { kfree(p); }
static int valid(int fd) { return fd >= 3 && fd < 19 && files[fd - 3].used; }
int ph_fd_size(int fd, uint64_t *size) {
    if (!size)
        return fail(22);
    if (!valid(fd))
        return fail(9);
    *size = files[fd - 3].size;
    return 0;
}
int ph_mkdir(const char *path) {
    if (!path || !*path)
        return fail(22);
    ph_stat_t st;
    if (ph_stat(path, &st) == 0)
        return fail(17);
    if (fat32_mkdir(path) != 0)
        return fail(5);
    return 0;
}
int ph_open(const char *path, int flags) {
    FAT32File f;
    int i;
    if (!path || flags != PH_O_RDONLY)
        return fail(22);
    for (i = 0; i < 16 && files[i].used; i++) {
    }
    if (i == 16)
        return fail(24);
    size_t path_length = strlen(path);
    int archive = (path_length == 11 && !memcmp(path, "/PYTHON.ZIP", 11)) ||
                  (path_length == 10 && !memcmp(path, "PYTHON.ZIP", 10));
    if (archive && python_zip) {
        files[i].data = python_zip;
        files[i].size = python_zip_size;
        files[i].pos = 0;
        files[i].used = 1;
        return i + 3;
    }
    if (fat32_open(path, &f) != 0)
        return fail(2);
    if (f.attributes & FAT32_ATTR_DIRECTORY)
        return fail(21);
    if (f.size > 32 * 1024 * 1024)
        return fail(27);
    uint8_t *p = ph_malloc(f.size);
    if (!p)
        return -1;
    if (f.size && fat32_read(&f, p, f.size) != (int)f.size) {
        ph_free(p);
        return fail(5);
    }
    if (archive) {
        python_zip = p;
        python_zip_size = f.size;
    }
    files[i].data = p;
    files[i].size = f.size;
    files[i].pos = 0;
    files[i].used = 1;
    return i + 3;
}
int ph_close(int fd) {
    if (!valid(fd))
        return fail(9);
    if (files[fd - 3].data != python_zip)
        ph_free(files[fd - 3].data);
    files[fd - 3].used = 0;
    return 0;
}
int64_t ph_read(int fd, void *buf, size_t n) {
    if (!valid(fd))
        return fail(9);
    if (!buf && n)
        return fail(22);
    int i = fd - 3;
    size_t left = files[i].size - files[i].pos;
    if (n > left)
        n = left;
    if (n)
        memcpy(buf, files[i].data + files[i].pos, n);
    files[i].pos += n;
    return n;
}
int64_t ph_write(int fd, const void *buf, size_t n) {
    if (fd != 1 && fd != 2)
        return fail(9);
    if ((!buf && n) || n > INT64_MAX)
        return fail(22);
    for (size_t i = 0; i < n; i++)
        console_putchar(((const char *)buf)[i]);
    return n;
}
int64_t ph_lseek(int fd, int64_t off, int whence) {
    if (!valid(fd))
        return fail(9);
    int i = fd - 3;
    int64_t base;
    if (whence == 0)
        base = 0;
    else if (whence == 1)
        base = files[i].pos;
    else if (whence == 2)
        base = files[i].size;
    else
        return fail(22);
    if (off < -base || off > (int64_t)files[i].size - base)
        return fail(22);
    return files[i].pos = base + off;
}
uint32_t ph_monotonic_ms(void) { return timer_get_ticks(); }
const char *ph_getenv(const char *name) {
    if (!name)
        return 0;
    if (strlen(name) == 4 && !memcmp(name, "HOME", 4))
        return "/";
    if (strlen(name) == 4 && !memcmp(name, "PATH", 4))
        return "/";
    return 0;
}
/* This cache saves work and creates new ways to be wrong. Worth it. */
