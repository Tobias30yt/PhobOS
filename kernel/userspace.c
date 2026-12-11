#include "userspace.h"
#include "idt.h"
#include <stdint.h>
extern int vmm_user_probe(uintptr_t *, uintptr_t *);
extern void vmm_user_probe_remove(void);
extern void idt_user_probe_install(void);
extern int user_probe_enter(uintptr_t, uintptr_t);
static uint64_t gdt[8] __attribute__((aligned(16))) = {0,
                                                       0,
                                                       0x00cf92000000ffffULL,
                                                       0x00af9a000000ffffULL,
                                                       0x00cff2000000ffffULL,
                                                       0x00affa000000ffffULL,
                                                       0,
                                                       0};
static struct __attribute__((packed)) {
    uint32_t reserved;
    uint64_t rsp[3];
    uint64_t reserved2;
    uint64_t ist[7];
    uint64_t reserved3;
    uint16_t reserved4, iomap;
} tss;
_Static_assert(sizeof(tss) == 104, "TSS size");
static uint8_t irq_stack[16384] __attribute__((aligned(16)));
static int ready;
static int active;
static unsigned next_pid = 1;
extern int vmm_user_image(const uint8_t *, unsigned, const char *, uintptr_t *, uintptr_t *);
/* Built-in process checks argc and returns first byte of argv[0]. */
int userspace_process(const char *arg, unsigned *pid, int *status) {
    const uint8_t code[] = {0x48, 0x83, 0x3c, 0x24, 1,    0x75, 0x0a, 0x48, 0x8b, 0x44, 0x24,
                            8,    0x0f, 0xb6, 0x38, 0xeb, 0x05, 0xbf, 0xff, 0xff, 0xff, 0xff,
                            0xb8, 2,    0,    0,    0,    0x0f, 0x05, 0x0f, 0x0b};
    uintptr_t entry, stack;
    if (!ready || active || vmm_user_image(code, sizeof(code), arg, &entry, &stack))
        return -1;
    active = 1;
    *pid = next_pid++;
    *status = user_probe_enter(entry, stack);
    vmm_user_probe_remove();
    active = 0;
    return 0;
}
extern void ph_syscall_entry(void);
static uint64_t rdmsr(uint32_t n) {
    uint32_t lo, hi;
    __asm__ volatile("rdmsr" : "=a"(lo), "=d"(hi) : "c"(n));
    return ((uint64_t)hi << 32) | lo;
}
static void wrmsr(uint32_t n, uint64_t v) {
    __asm__ volatile("wrmsr" ::"c"(n), "a"((uint32_t)v), "d"((uint32_t)(v >> 32)) : "memory");
}
static int syscall_init(void) {
    uint32_t a = 0x80000000, b, c, d;
    __asm__ volatile("cpuid" : "+a"(a), "=b"(b), "=c"(c), "=d"(d));
    if (a < 0x80000001)
        return -1;
    a = 0x80000001;
    __asm__ volatile("cpuid" : "+a"(a), "=b"(b), "=c"(c), "=d"(d));
    if (!(d & (1u << 11)))
        return -1;
    wrmsr(0xc0000081, (0x1bULL << 48) | (0x18ULL << 32));
    wrmsr(0xc0000082, (uintptr_t)ph_syscall_entry);
    wrmsr(0xc0000084, 0x44700); /* mask TF, IF, DF, NT, AC */
    wrmsr(0xc0000080, rdmsr(0xc0000080) | 1);
    return 0;
}
int userspace_init(void) {
    uintptr_t base = (uintptr_t)&tss;
    tss.rsp[0] = (uintptr_t)(irq_stack + sizeof(irq_stack));
    tss.iomap = sizeof(tss);
    gdt[6] = (sizeof(tss) - 1) | ((base & 0xffffffULL) << 16) | (0x89ULL << 40) |
             ((base & 0xff000000ULL) << 32);
    gdt[7] = base >> 32;
    struct __attribute__((packed)) {
        uint16_t limit;
        uint64_t base;
    } gdtr = {sizeof(gdt) - 1, (uintptr_t)gdt};
    __asm__ volatile("lgdt %0; mov $0x30, %%ax; ltr %%ax" ::"m"(gdtr) : "rax", "memory");
    idt_user_probe_install();
    if (syscall_init())
        return -1;
    ready = 1;
    return 0;
}
int userspace_test(void) {
    uintptr_t entry, stack;
    if (!ready || vmm_user_probe(&entry, &stack))
        return -1;
    int result = user_probe_enter(entry, stack);
    vmm_user_probe_remove();
    return result == 0x50484f42 ? 0 : -1;
}
/* Controlled probe only: no arbitrary executable or scheduling. */
__asm__(".text\n"
        ".global user_probe_enter\nuser_probe_enter:\n"
        "pushfq\ncli\nmov %rsp, probe_rsp(%rip)\n"
        "pushq $0x23\npush %rsi\npushq $2\npushq $0x2b\npush %rdi\niretq\n"
        ".global user_probe_return\nuser_probe_return:\n"
        "cmpq $0x2b, 8(%rsp)\njne 1f\n"
        "mov $0x10, %dx\nmov %dx, %ds\nmov %dx, %es\nmov %dx, %ss\n"
        "mov probe_rsp(%rip), %rsp\npopfq\nret\n"
        "1: iretq\n"
        ".global ph_syscall_entry\nph_syscall_entry:\n"
        /* No user stack access, no C calls, interrupts masked. Controlled probe only. */
        "cmp $1, %rax\nje 2f\n"
        "cmp $2, %rax\nje 3f\n"
        "mov $-38, %rax\nsysretq\n"
        "2: mov $0x50484f42, %eax\nsysretq\n"
        "3: mov %edi, %eax\n"
        "mov $0x10, %dx\nmov %dx, %ds\nmov %dx, %es\nmov %dx, %ss\n"
        "mov probe_rsp(%rip), %rsp\npopfq\nret\n"
        ".bss\n.align 8\nprobe_rsp: .quad 0\n.text\n");
/* This is a little state machine. It would like you not to skip states. */
