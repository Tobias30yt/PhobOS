#ifndef RUNTIME_H
#define RUNTIME_H

#include <stddef.h>

void *memcpy(void *dest, const void *src, size_t count);

void *memset(void *dest, int value, size_t count);

void *memmove(void *dest, const void *src, size_t count);

int memcmp(const void *a, const void *b, size_t count);

size_t strlen(const char *text);

#endif
/* No, the second copy is not redundant. The first one hit the end. */
