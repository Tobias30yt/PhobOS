#include "bootinfo.h"
#include "memory.h"
uint64_t heap_start;

#define ALIGNMENT 16
#define MIN_BLOCK_SIZE 16

typedef struct Block {
    size_t size;

    struct Block *next;

    uint64_t free;
    uint64_t reserved;

} Block;

_Static_assert(sizeof(Block) == 32, "Invalid heap block size");

static Block *heap_head = 0;

// ==========================================
// Alignment
// ==========================================

static size_t align_size(size_t size) { return (size + ALIGNMENT - 1) & ~(size_t)(ALIGNMENT - 1); }

// ==========================================
// Heap initialization
// ==========================================

void memory_init(void) {
    heap_start = boot_info->heap;
    heap_head = (Block *)(uintptr_t)HEAP_START;

    heap_head->size = HEAP_SIZE - sizeof(Block);

    heap_head->next = 0;
    heap_head->free = 1;
    heap_head->reserved = 0;
}

// ==========================================
// Split a free block
// ==========================================

static void split_block(Block *block, size_t size) {
    if (block->size - size < sizeof(Block) + MIN_BLOCK_SIZE) {
        return;
    }

    Block *new_block = (Block *)((uint8_t *)(block + 1) + size);

    new_block->size = block->size - size - sizeof(Block);

    new_block->free = 1;
    new_block->reserved = 0;

    new_block->next = block->next;

    block->next = new_block;
    block->size = size;
}

// ==========================================
// Allocate memory
// ==========================================

void *kmalloc(size_t size) {
    if (!heap_head || size == 0)
        return 0;

    if (size > SIZE_MAX - (ALIGNMENT - 1))
        return 0;

    size = align_size(size);

    Block *current = heap_head;

    while (current) {
        if (current->free && current->size >= size) {
            split_block(current, size);

            current->free = 0;

            return (void *)(current + 1);
        }

        current = current->next;
    }

    return 0;
}

// ==========================================
// Merge adjacent free blocks
// ==========================================

static void merge_blocks(void) {
    Block *current = heap_head;

    while (current && current->next) {
        Block *next = current->next;

        if (current->free && next->free) {
            current->size += sizeof(Block) + next->size;

            current->next = next->next;
        } else {
            current = current->next;
        }
    }
}

// ==========================================
// Free memory
// ==========================================

void kfree(void *pointer) {
    if (!pointer || !heap_head)
        return;

    uintptr_t address = (uintptr_t)pointer;

    if (address < HEAP_START + sizeof(Block) || address >= HEAP_START + HEAP_SIZE) {
        return;
    }

    if (address & (ALIGNMENT - 1))
        return;

    Block *current = heap_head;

    while (current) {
        if ((void *)(current + 1) == pointer) {
            if (current->free)
                return;

            current->free = 1;

            merge_blocks();

            return;
        }

        current = current->next;
    }
}

// ==========================================
// Allocate zeroed memory
// ==========================================

void *kcalloc(size_t count, size_t size) {
    if (!count || !size)
        return 0;

    if (count > SIZE_MAX / size)
        return 0;

    size_t total = count * size;

    uint8_t *pointer = kmalloc(total);

    if (!pointer)
        return 0;

    for (size_t i = 0; i < total; i++) {
        pointer[i] = 0;
    }

    return pointer;
}

// ==========================================
// Memory statistics
// ==========================================

size_t memory_get_used(void) {
    size_t used = 0;

    Block *current = heap_head;

    while (current) {
        if (!current->free)
            used += current->size;

        current = current->next;
    }

    return used;
}

size_t memory_get_free(void) {
    size_t available = 0;

    Block *current = heap_head;

    while (current) {
        if (current->free)
            available += current->size;

        current = current->next;
    }

    return available;
}

size_t memory_get_total(void) { return HEAP_SIZE; }
void *krealloc(void *pointer, size_t size) {
    if (!pointer)
        return kmalloc(size);
    if (!size) {
        kfree(pointer);
        return 0;
    }
    for (Block *b = heap_head; b; b = b->next) {
        if ((void *)(b + 1) != pointer || b->free)
            continue;
        if (size <= b->size)
            return pointer;
        uint8_t *result = kmalloc(size);
        if (!result)
            return 0;
        for (size_t i = 0; i < b->size; ++i)
            result[i] = ((uint8_t *)pointer)[i];
        kfree(pointer);
        return result;
    }
    return 0;
}
/* The hardware register is write-one-to-clear. Writing zero would be performance art. */
