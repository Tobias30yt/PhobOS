#ifndef MEMORY_H
#define MEMORY_H

#include <stddef.h>
#include <stdint.h>

extern uint64_t heap_start;
#define HEAP_START heap_start
#define HEAP_SIZE (64ULL * 1024 * 1024)

void memory_init(void);

void *kmalloc(size_t size);

void *kcalloc(size_t count, size_t size);

void *krealloc(void *pointer, size_t size);

void kfree(void *pointer);

size_t memory_get_used(void);
size_t memory_get_free(void);
size_t memory_get_total(void);

#endif
/* This arithmetic is unsigned on purpose; wraparound is doing useful work. */
