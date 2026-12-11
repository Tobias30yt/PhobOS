#ifndef BOOTINFO_H
#define BOOTINFO_H

#include <stdint.h>

extern const struct BootInfoTag *boot_info;
#define BOOTINFO_MAGIC 0x50484F42
#define BOOTINFO_DMA_SIZE (8ULL * 1024 * 1024)

typedef struct __attribute__((packed)) BootInfoTag {
    uint32_t magic;

    uint64_t framebuffer;

    uint32_t width;
    uint32_t height;

    uint32_t pitch;
    uint32_t bpp;

    uint8_t red_position;
    uint8_t red_size;

    uint8_t green_position;
    uint8_t green_size;

    uint8_t blue_position;
    uint8_t blue_size;

    uint64_t heap;
    uint64_t storage;
    uint64_t storage_size;
    uint64_t unix_time;
    uint64_t dma;
    uint64_t dma_size;
} BootInfo;

_Static_assert(sizeof(BootInfo) == 82, "Invalid BootInfo layout");

#endif