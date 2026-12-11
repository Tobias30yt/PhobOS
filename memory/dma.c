#include "bootinfo.h"
#include "dma.h"
#include <stdint.h>

static uintptr_t dma_base;
static size_t dma_size;
static size_t dma_offset;

int dma_init(void) {
    dma_base = 0;
    dma_size = 0;
    dma_offset = 0;
    if (!boot_info || boot_info->magic != BOOTINFO_MAGIC || !boot_info->dma ||
        !boot_info->dma_size || (boot_info->dma & 4095) || (boot_info->dma_size & 4095))
        return -1;
    dma_base = (uintptr_t)boot_info->dma;
    dma_size = (size_t)boot_info->dma_size;
    return 0;
}

void *dma_alloc(size_t size, size_t alignment) {
    if (!dma_base || !size || !alignment || (alignment & (alignment - 1)))
        return 0;
    if (dma_offset > SIZE_MAX - (alignment - 1))
        return 0;
    size_t offset = (dma_offset + alignment - 1) & ~(alignment - 1);
    if (offset > dma_size || size > dma_size - offset)
        return 0;
    uint8_t *result = (uint8_t *)(dma_base + offset);
    for (size_t i = 0; i < size; i++)
        result[i] = 0;
    dma_offset = offset + size;
    return result;
}

size_t dma_remaining(void) {
    return dma_size - dma_offset;
}
