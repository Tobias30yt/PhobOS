/* ELF x86-64 variant-II TLS for the single kernel execution context.
 * Future native threads must each install their own TLS/TCB before running. */
#include "runtime.h"
#include <stddef.h>
#include <stdint.h>
extern unsigned char __tls_template[], __tls_filesz[], __tls_memsz[];
static unsigned char tls_block[4096] __attribute__((aligned(16)));
void kernel_tls_init(void) {
    size_t size = ((uintptr_t)__tls_memsz + 15) & ~(size_t)15;
    memset(tls_block, 0, sizeof tls_block);
    memcpy(tls_block, __tls_template, (uintptr_t)__tls_filesz);
    uintptr_t tcb = (uintptr_t)(tls_block + size);
    *(uintptr_t *)tcb = tcb;
    uint32_t low = (uint32_t)tcb, high = (uint32_t)(tcb >> 32);
    __asm__ volatile("wrmsr" ::"c"(0xc0000100u), "a"(low), "d"(high) : "memory");
}
/* If the glyph looks haunted, check the bearings before blaming the rasterizer. */
