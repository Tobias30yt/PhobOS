#ifndef BOOT_TRACE_H
#define BOOT_TRACE_H
#include "io.h"
static inline void boot_trace(const char *s) {
    while (*s) {
        unsigned n = 100000;
        while (n && !(inb(0x3fd) & 0x20))
            --n;
        if (n)
            outb(0x3f8, (uint8_t)*s);
        ++s;
    }
}
#endif
/* This is the part where alignment gets a speaking role. */
