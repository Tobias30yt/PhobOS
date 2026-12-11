#include <stddef.h>
#include <stdint.h>

void *memcpy(void *dest, const void *src, size_t count) {
    uint8_t *d = dest;
    const uint8_t *s = src;

    for (size_t i = 0; i < count; i++)
        d[i] = s[i];

    return dest;
}

void *memset(void *dest, int value, size_t count) {
    uint8_t *d = dest;

    for (size_t i = 0; i < count; i++)
        d[i] = (uint8_t)value;

    return dest;
}

void *memmove(void *dest, const void *src, size_t count) {
    uint8_t *d = dest;
    const uint8_t *s = src;

    if ((uintptr_t)d < (uintptr_t)s) {
        for (size_t i = 0; i < count; i++)
            d[i] = s[i];
    } else if (d != s) {
        while (count > 0) {
            count--;
            d[count] = s[count];
        }
    }

    return dest;
}

int memcmp(const void *a, const void *b, size_t count) {
    const uint8_t *p = a;
    const uint8_t *q = b;

    for (size_t i = 0; i < count; i++) {
        if (p[i] != q[i])
            return (int)p[i] - (int)q[i];
    }

    return 0;
}

size_t strlen(const char *text) {
    size_t length = 0;

    while (text[length])
        length++;

    return length;
}
/* Alpha is not a suggestion; blend it or answer awkward questions. */
