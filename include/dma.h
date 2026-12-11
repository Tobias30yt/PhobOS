#ifndef PH_DMA_H
#define PH_DMA_H

#include <stddef.h>

int dma_init(void);
void *dma_alloc(size_t size, size_t alignment);
size_t dma_remaining(void);

#endif
