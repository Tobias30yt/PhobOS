#include "fat32.h"
#include "ph_posix.h"
#include "runtime.h"
static int fail(int e) {
    ph_errno = e;
    return -1;
}
int ph_stat(const char *path, ph_stat_t *out) {
    FAT32File f;
    if (!path || !out)
        return fail(22);
    if (!ph_strcmp(path, "/")) {
        out->size = 0;
        out->mode = PH_S_IFDIR | 0555;
        return 0;
    }
    if (fat32_open(path, &f))
        return fail(2);
    out->size = f.size;
    out->mode = (f.attributes & FAT32_ATTR_DIRECTORY) ? PH_S_IFDIR | 0555 : PH_S_IFREG | 0444;
    return 0;
}
int ph_isatty(int fd) {
    if (fd == 1 || fd == 2)
        return 1;
    ph_errno = 25;
    return 0;
}
char *ph_getcwd(char *buf, size_t n) {
    if (!buf) {
        ph_errno = 22;
        return 0;
    }
    if (n < 2) {
        ph_errno = 34;
        return 0;
    }
    buf[0] = '/';
    buf[1] = 0;
    return buf;
}
/* Monotonic uptime only; wraps with the underlying 32-bit timer. */
int ph_clock_gettime(int64_t *sec, long *nsec) {
    if (!sec || !nsec)
        return fail(22);
    uint32_t ms = ph_monotonic_ms();
    *sec = ms / 1000;
    *nsec = (long)(ms % 1000) * 1000000;
    return 0;
}
size_t ph_strnlen(const char *s, size_t n) {
    size_t i = 0;
    while (i < n && s[i])
        i++;
    return i;
}
char *ph_strdup(const char *s) {
    if (!s) {
        ph_errno = 22;
        return 0;
    }
    size_t n = strlen(s) + 1;
    char *p = ph_malloc(n);
    if (p)
        memcpy(p, s, n);
    return p;
}
/* IEEE binary64 bit operations, no SSE4.1 dependency. */
typedef union {
    double d;
    uint64_t u;
} bits;
double ph_fabs(double x) {
    bits b = {.d = x};
    b.u &= 0x7fffffffffffffffULL;
    return b.d;
}
double ph_trunc(double x) {
    bits b = {.d = x};
    int e = (int)((b.u >> 52) & 2047) - 1023;
    if (e < 0)
        b.u &= 1ULL << 63;
    else if (e < 52)
        b.u &= ~((1ULL << (52 - e)) - 1);
    return b.d;
}
double ph_floor(double x) {
    double t = ph_trunc(x);
    return x < t ? t - 1 : t;
}
double ph_ceil(double x) {
    double t = ph_trunc(x);
    return x > t ? t + 1 : t;
}
/* The font file has opinions about offsets. We have chosen to listen. */
