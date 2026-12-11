#include "pic.h"
#include "io.h"
#include <stdint.h>

#define PIC1_COMMAND 0x20
#define PIC1_DATA 0x21

#define PIC2_COMMAND 0xA0
#define PIC2_DATA 0xA1

#define PIC_EOI 0x20

#define ICW1_INIT 0x10
#define ICW1_ICW4 0x01
#define ICW4_8086 0x01

static void pic_wait(void) { outb(0x80, 0); }

void pic_init(void) {
    // Mask all hardware interrupts
    outb(PIC1_DATA, 0xFF);
    outb(PIC2_DATA, 0xFF);

    // Start initialization
    outb(PIC1_COMMAND, ICW1_INIT | ICW1_ICW4);
    pic_wait();

    outb(PIC2_COMMAND, ICW1_INIT | ICW1_ICW4);
    pic_wait();

    // Remap interrupt vectors
    // Master PIC: 0x20 - 0x27
    // Slave PIC:  0x28 - 0x2F

    outb(PIC1_DATA, 0x20);
    pic_wait();

    outb(PIC2_DATA, 0x28);
    pic_wait();

    // Configure master/slave connection
    outb(PIC1_DATA, 0x04);
    pic_wait();

    outb(PIC2_DATA, 0x02);
    pic_wait();

    // Enable 8086 mode
    outb(PIC1_DATA, ICW4_8086);
    pic_wait();

    outb(PIC2_DATA, ICW4_8086);
    pic_wait();

    // Enable IRQ0 (PIT) and IRQ1 (Keyboard)
    outb(PIC1_DATA, 0xFC);

    // Disable all slave interrupts
    outb(PIC2_DATA, 0xFF);
}

void pic_eoi(uint8_t irq) {
    // Acknowledge slave PIC first
    if (irq >= 8)
        outb(PIC2_COMMAND, PIC_EOI);

    // Acknowledge master PIC
    outb(PIC1_COMMAND, PIC_EOI);
}

void pic_mask(uint8_t irq) {
    if (irq >= 16)
        return;

    uint16_t port;

    if (irq < 8) {
        port = PIC1_DATA;
    } else {
        port = PIC2_DATA;
        irq -= 8;
    }

    uint8_t mask = inb(port);

    mask |= (1 << irq);

    outb(port, mask);
}

void pic_unmask(uint8_t irq) {
    if (irq >= 16)
        return;

    uint16_t port;

    if (irq < 8) {
        port = PIC1_DATA;
    } else {
        port = PIC2_DATA;
        irq -= 8;

        // Enable cascade IRQ2 on master PIC
        outb(PIC1_DATA, inb(PIC1_DATA) & ~(1 << 2));
    }

    uint8_t mask = inb(port);

    mask &= ~(1 << irq);

    outb(port, mask);
}