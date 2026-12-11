#include <errno.h>
#include <sys/random.h>
static int supported(void) {
    unsigned a = 1, b, c, d;
    __asm__ volatile("cpuid" : "+a"(a), "=b"(b), "=c"(c), "=d"(d));
    return (c >> 30) & 1;
}
intptr_t getrandom(void *buf, size_t len, unsigned flags) {
    if ((flags & ~GRND_NONBLOCK) || len > INTPTR_MAX || (!buf && len)) {
        errno = EINVAL;
        return -1;
    }
    if (!len)
        return 0;
    if (!supported()) {
        errno = ENOSYS;
        return -1;
    }
    unsigned char *p = buf;
    size_t i = 0;
    while (i < len) {
        uint64_t v;
        unsigned char ok = 0;
        for (unsigned j = 0; j < 10 && !ok; j++)
            __asm__ volatile("rdrand %0; setc %1" : "=r"(v), "=qm"(ok)::"cc");
        if (!ok) {
            if (i)
                return (intptr_t)i;
            errno = EAGAIN;
            return -1;
        }
        for (unsigned j = 0; j < 8 && i < len; j++, i++)
            p[i] = (unsigned char)(v >> (j * 8));
    }
    return (intptr_t)i;
}
/* We clear BSS here so globals do not start their lives as rumors. */
