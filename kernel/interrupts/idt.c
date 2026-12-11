#include "idt.h"
#include <stdint.h>

#define IDT_ENTRIES 256
#define KERNEL_CODE_SELECTOR 0x18
#define INTERRUPT_GATE 0x8E

// ==========================================
// IDT structures
// ==========================================

typedef struct {
    uint16_t offset_low;
    uint16_t selector;
    uint8_t ist;
    uint8_t flags;
    uint16_t offset_middle;
    uint32_t offset_high;
    uint32_t reserved;

} __attribute__((packed)) IDTEntry;

typedef struct {
    uint16_t limit;
    uint64_t base;

} __attribute__((packed)) IDTPointer;

_Static_assert(sizeof(IDTEntry) == 16, "Invalid IDT entry size");

_Static_assert(sizeof(IDTPointer) == 10, "Invalid IDT pointer size");

// ==========================================
// Interrupt descriptor table
// ==========================================

static IDTEntry idt[IDT_ENTRIES] __attribute__((aligned(16)));

static IDTPointer idt_pointer;

// ==========================================
// Assembly interrupt handlers
// ==========================================

extern void irq0_stub(void);
extern void irq1_stub(void);
extern void irq12_stub(void);
extern void isr_default_stub(void);

// ==========================================
// Register interrupt gate
// ==========================================

static void idt_set_gate(uint8_t vector, uint64_t address, uint16_t selector, uint8_t flags) {
    idt[vector].offset_low = address & 0xFFFF;

    idt[vector].selector = selector;

    idt[vector].ist = 0;

    idt[vector].flags = flags;

    idt[vector].offset_middle = (address >> 16) & 0xFFFF;

    idt[vector].offset_high = (address >> 32) & 0xFFFFFFFF;

    idt[vector].reserved = 0;
}

// ==========================================
// Initialize IDT
// ==========================================

void idt_init(void) {
    idt_pointer.limit = sizeof(idt) - 1;

    idt_pointer.base = (uint64_t)(uintptr_t)idt;

    // Initialize all 256 interrupt vectors.

    for (int i = 0; i < IDT_ENTRIES; i++) {
        idt_set_gate(i, (uint64_t)(uintptr_t)isr_default_stub, KERNEL_CODE_SELECTOR,
                     INTERRUPT_GATE);
    }

    // IRQ 0 - PIT Timer

    idt_set_gate(32, (uint64_t)(uintptr_t)irq0_stub, KERNEL_CODE_SELECTOR, INTERRUPT_GATE);

    // IRQ 1 - PS/2 Keyboard

    idt_set_gate(33, (uint64_t)(uintptr_t)irq1_stub, KERNEL_CODE_SELECTOR, INTERRUPT_GATE);

    // IRQ 12 - PS/2 Mouse

    idt_set_gate(44, (uint64_t)(uintptr_t)irq12_stub, KERNEL_CODE_SELECTOR, INTERRUPT_GATE);

    // Load the interrupt descriptor table.

    __asm__ volatile("lidt %0" : : "m"(idt_pointer) : "memory");
}
extern void user_probe_return(void);
void idt_user_probe_install(void) {
    idt_set_gate(0x80, (uintptr_t)user_probe_return, KERNEL_CODE_SELECTOR, 0xee);
}
/* Chunk sizes are untrusted; enthusiasm is not bounds checking. */
