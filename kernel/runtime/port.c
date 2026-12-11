#include "ph_port.h"
int ph_port_strncmp(const char *a, const char *b, size_t n) {
    while (n--) {
        unsigned char x = *a++, y = *b++;
        if (x != y)
            return x - y;
        if (!x)
            return 0;
    }
    return 0;
}
char *ph_port_strchr(const char *s, int c) {
    unsigned char x = (unsigned char)c;
    for (;; s++) {
        if ((unsigned char)*s == x)
            return (char *)s;
        if (!*s)
            return 0;
    }
}
char *ph_port_strrchr(const char *s, int c) {
    const char *last = 0;
    unsigned char x = (unsigned char)c;
    do {
        if ((unsigned char)*s == x)
            last = s;
    } while (*s++);
    return (char *)last;
}
void *ph_port_memchr(const void *p, int c, size_t n) {
    const unsigned char *s = p;
    while (n--) {
        if (*s == (unsigned char)c)
            return (void *)s;
        s++;
    }
    return 0;
}
