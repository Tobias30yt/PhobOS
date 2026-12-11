#include "vmm.h"
#include <stdint.h>
#define P 1ULL
#define W 2ULL
#define ADDR 0x000ffffffffff000ULL
static uint64_t root[512] __attribute__((aligned(4096)));
static uint64_t pdpt[512] __attribute__((aligned(4096)));
static uint64_t pd[512] __attribute__((aligned(4096)));
static uint64_t pt[512] __attribute__((aligned(4096)));
static uint64_t scratch[512] __attribute__((aligned(4096)));
static uint64_t mmio_pdpt[512] __attribute__((aligned(4096)));
static uint64_t mmio_pd[512] __attribute__((aligned(4096)));
static uint64_t mmio_pt[2][512] __attribute__((aligned(4096)));
static uint64_t mmio_page_regions[2] = {UINT64_MAX, UINT64_MAX};
static uintptr_t alias;
static uintptr_t mmio_alias;
static uint64_t phys(const void *p) { return (uintptr_t)p; }
int vmm_init(void) {
    uint64_t cr3, cr4;
    __asm__ volatile("mov %%cr3,%0" : "=r"(cr3));
    __asm__ volatile("mov %%cr4,%0" : "=r"(cr4));
    /* UEFI x64 handoff uses identity-mapped physical memory. */
    if (cr4 & ((1ULL << 12) | (1ULL << 17)))
        return -1;
    const uint64_t *old = (const uint64_t *)(uintptr_t)(cr3 & ADDR);
    unsigned slot, mmio = 512;
    for (slot = 256; slot < 512; ++slot)
        if (!old[slot])
            break;
    if (slot == 512)
        return -1;
    for (mmio = slot + 1; mmio < 512; ++mmio)
        if (!old[mmio])
            break;
    if (mmio == 512) {
        for (mmio = 256; mmio < slot; ++mmio)
            if (!old[mmio])
                break;
        if (mmio == slot)
            mmio = 512;
    }
    for (unsigned i = 0; i < 512; ++i)
        root[i] = old[i];
    root[slot] = phys(pdpt) | P | W;
    if (mmio < 512)
        root[mmio] = phys(mmio_pdpt) | P | W;
    pdpt[0] = phys(pd) | P | W;
    pd[0] = phys(pt) | P | W;
    pt[0] = phys(scratch) | P | W;
    /* WHY the upper half? This alias needs a canonical high address; lower slots stay untouched. */
    alias = 0xffff000000000000ULL | ((uint64_t)slot << 39);
    mmio_alias = mmio < 512 ? 0xffff000000000000ULL | ((uint64_t)mmio << 39) : 0;
    __asm__ volatile("mov %0,%%cr3" ::"r"(phys(root) | (cr3 & 0x18)) : "memory");
    return 0;
}

void *vmm_map_mmio(uint64_t physical_address, uint64_t size) {
    const uint64_t page_size = 4096;
    const uint64_t address_limit = 0x0010000000000000ULL;
    if (!mmio_alias || !size || physical_address >= address_limit ||
        size > address_limit - physical_address)
        return 0;
    uint64_t first = physical_address & ~(page_size - 1);
    uint64_t end = (physical_address + size + page_size - 1) & ~(page_size - 1);
    uint64_t first_region = first >> 21;
    uint64_t last_region = (end - 1) >> 21;
    if (first_region != last_region)
        return 0;
    if (!mmio_pdpt[0])
        mmio_pdpt[0] = phys(mmio_pd) | P | W;
    unsigned table = 2;
    for (unsigned i = 0; i < 2; ++i)
        if (mmio_page_regions[i] == first_region)
            table = i;
    if (table == 2)
        for (unsigned i = 0; i < 2; ++i)
            if (mmio_page_regions[i] == UINT64_MAX) {
                table = i;
                mmio_page_regions[i] = first_region;
                mmio_pd[i] = phys(mmio_pt[i]) | P | W;
                break;
            }
    if (table == 2)
        return 0;
    for (uint64_t page = first; page < end; page += page_size) {
        unsigned offset = (unsigned)((page >> 12) & 511);
        uint64_t entry = page | P | W | (1ULL << 3) | (1ULL << 4);
        if (mmio_pt[table][offset] && mmio_pt[table][offset] != entry)
            return 0;
        mmio_pt[table][offset] = entry;
        uintptr_t virtual_page = mmio_alias + (uintptr_t)table * 0x200000 +
                                 (uintptr_t)(page & 0x1fffff);
        __asm__ volatile("invlpg (%0)" ::"r"(virtual_page) : "memory");
    }
    return (void *)(mmio_alias + (uintptr_t)table * 0x200000 +
                    (uintptr_t)(physical_address & 0x1fffff));
}
int vmm_test(void) {
    if (!alias)
        return -1;
    volatile uint64_t *a = (volatile uint64_t *)alias;
    volatile uint64_t *b = scratch;
    b[0] = 0x123456789abcdef0ULL;
    if (a[0] != b[0])
        return -1;
    a[0] = 0xfedcba9876543210ULL;
    if (b[0] != 0xfedcba9876543210ULL)
        return -1;
    b[0] = 0;
    return 0;
}

static uint8_t user_code[4096] __attribute__((aligned(4096)));
static uint8_t user_stack[4096] __attribute__((aligned(4096)));
int vmm_user_image(const uint8_t *code, unsigned size, const char *arg, uintptr_t *entry,
                   uintptr_t *stack) {
    if (!alias || !size || size > sizeof(user_code))
        return -1;
    unsigned n = 0;
    while (arg[n] && n < 255)
        ++n;
    if (arg[n])
        return -1;
    for (unsigned i = 0; i < 4096; i++) {
        user_code[i] = 0;
        user_stack[i] = 0;
    }
    for (unsigned i = 0; i < size; i++)
        user_code[i] = code[i];
    unsigned pos = 4096 - n - 1;
    for (unsigned i = 0; i < n; i++)
        user_stack[pos + i] = arg[i];
    uintptr_t top = alias + 8192;
    unsigned sp = (pos - 48) & ~15u;
    uint64_t *words = (uint64_t *)(user_stack + sp);
    words[0] = 1;
    words[1] = top + pos;
    words[2] = 0;
    words[3] = 0;
    words[4] = 0;
    words[5] = 0;
    root[(alias >> 39) & 511] |= 4;
    pdpt[0] |= 4;
    pd[0] |= 4;
    pt[1] = phys(user_code) | P | 4;
    pt[2] = phys(user_stack) | P | W | 4;
    *entry = alias + 4096;
    *stack = top + sp;
    __asm__ volatile("invlpg (%0); invlpg (%1)" ::"r"(*entry), "r"(top) : "memory");
    return 0;
}
int vmm_user_probe(uintptr_t *entry, uintptr_t *stack) {
    const uint8_t code[] = {0xb8, 1, 0, 0, 0, 0x0f, 0x05, 0x89, 0xc7,
                            0xb8, 2, 0, 0, 0, 0x0f, 0x05, 0x0f, 0x0b};
    return vmm_user_image(code, sizeof(code), "probe", entry, stack);
}
void vmm_user_probe_remove(void) {
    pt[1] = 0;
    pt[2] = 0;
    __asm__ volatile("invlpg (%0); invlpg (%1)" ::"r"(alias + 4096), "r"(alias + 8192) : "memory");
}
