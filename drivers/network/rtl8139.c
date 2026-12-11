/* RTL8139 PCI network driver for QEMU's rtl8139 device.
 * DMA buffers are in identity-mapped kernel BSS below 4 GiB, like AC97.
 * IRQs remain masked; the cooperative network pump owns the device. */
#include "rtl8139.h"

#include "io.h"
#include "runtime.h"
#include "timer.h"

#define RX_SIZE 8192u

static uint8_t rx[RX_SIZE + 16 + 2048] __attribute__((aligned(256)));
static uint8_t tx[4][1536] __attribute__((aligned(256)));
static uint16_t base;
static unsigned rx_offset;
static unsigned tx_slot;
static uint32_t received;
static uint32_t sent;
static uint32_t dropped;

static uint32_t config(unsigned bus, unsigned device, unsigned function, unsigned reg) {
    outl(0xcf8, 0x80000000u | (bus << 16) | (device << 11) | (function << 8) | (reg & 0xfc));
    return inl(0xcfc);
}

static void reset_rx(void) {
    outb(base + 0x37, 4); /* Stop RX while leaving TX enabled. */
    rx_offset = 0;
    outl(base + 0x30, (uint32_t)(uintptr_t)rx);
    outw(base + 0x38, 0xfff0);
    outb(base + 0x37, 12);

    /* Accept matching, multicast, and broadcast frames; wrap RX for contiguous copies. */
    outl(base + 0x44, (7u << 8) | (7u << 13) | 0x80 | 0x0e);
}

int rtl8139_init(uint8_t mac[6]) {
    if (base) {
        return -1;
    }

    if ((uintptr_t)rx + sizeof(rx) > UINT32_MAX || (uintptr_t)tx + sizeof(tx) > UINT32_MAX) {
        return -1;
    }

    for (unsigned bus = 0; bus < 256; bus++) {
        for (unsigned device = 0; device < 32; device++) {
            if ((config(bus, device, 0, 0) & 0xffff) == 0xffff) {
                continue;
            }

            unsigned functions = (config(bus, device, 0, 12) & 0x800000) ? 8 : 1;
            for (unsigned function = 0; function < functions; function++) {
                if (config(bus, device, function, 0) != 0x813910ec) {
                    continue;
                }

                uint32_t bar = config(bus, device, function, 0x10);
                if (!(bar & 1) || !(bar & 0xfffc) || (bar & 0xffff0000)) {
                    continue;
                }

                uint32_t command = config(bus, device, function, 4);
                outl(0xcf8, 0x80000000u | (bus << 16) | (device << 11) | (function << 8) | 4);
                outl(0xcfc, (command & 0xffff) | 5u | 0x400u); /* Disable PCI INTx. */

                base = (uint16_t)(bar & 0xfffc);
                outb(base + 0x52, 0);
                outb(base + 0x37, 0x10);

                uint32_t start = timer_get_ticks();
                while (inb(base + 0x37) & 0x10) {
                    if ((uint32_t)(timer_get_ticks() - start) > 100) {
                        base = 0;
                        return -1;
                    }
                }

                outw(base + 0x3c, 0);
                outw(base + 0x3e, 0xffff);
                for (unsigned i = 0; i < 6; i++) {
                    mac[i] = inb(base + i);
                }
                for (unsigned i = 0; i < 4; i++) {
                    outl(base + 0x20 + i * 4, (uint32_t)(uintptr_t)tx[i]);
                }

                outl(base + 8, 0xffffffff);
                outl(base + 12, 0xffffffff); /* Accept all IPv6 multicast frames. */
                reset_rx();
                outl(base + 0x40, (3u << 24) | (6u << 8));
                return 0;
            }
        }
    }

    return -1;
}

int rtl8139_link(void) { return base && !(inb(base + 0x58) & 4); }

int rtl8139_send(const void *frame, size_t length) {
    if (!base || !frame || length < 14 || length > 1514) {
        return -1;
    }

    uint32_t status = inl(base + 0x10 + tx_slot * 4);
    if (!(status & 0x2000)) {
        return -1; /* DMA still owns this descriptor. */
    }
    if (status & (1u << 30)) {
        outl(base + 0x40, inl(base + 0x40) | 1); /* Clear the abort status. */
    }

    memcpy(tx[tx_slot], frame, length);
    if (length < 60) {
        memset(tx[tx_slot] + length, 0, 60 - length);
        length = 60;
    }

    __asm__ volatile("mfence" ::: "memory");
    outl(base + 0x10 + tx_slot * 4, (uint32_t)length | (8u << 16));
    tx_slot = (tx_slot + 1) % 4;
    sent++;
    return 0;
}

void rtl8139_poll(void (*receive)(const void *, size_t)) {
    if (!base) {
        return;
    }

    uint16_t irq = inw(base + 0x3e);
    outw(base + 0x3e, irq);
    if (irq & 0x50) {
        dropped++;
        reset_rx();
    }

    /* Bound polling work to keep packet floods from monopolizing the caller. */
    for (unsigned budget = 0; budget < 64 && !(inb(base + 0x37) & 1); budget++) {
        __asm__ volatile("lfence" ::: "memory");
        const uint8_t *packet = rx + rx_offset;
        unsigned status = packet[0] | (unsigned)packet[1] << 8;
        unsigned length = packet[2] | (unsigned)packet[3] << 8;

        if (length == 0xfff0) {
            break; /* The NIC is mid-copy. Give it a moment; we are not psychic. */
        }
        if (!(status & 1) || (status & 0x3e) || length < 18 || length > 1518) {
            dropped++;
            reset_rx();
            break;
        }

        receive(packet + 4, length - 4); /* Strip the Ethernet FCS. */
        received++;
        rx_offset = (rx_offset + length + 4 + 3) & ~3u;
        rx_offset %= RX_SIZE;
        outw(base + 0x38, (uint16_t)(rx_offset - 16));
    }
}

void rtl8139_stats(uint32_t *r, uint32_t *s, uint32_t *d) {
    *r = received;
    *s = sent;
    *d = dropped;
}
/* If this branch looks dramatic, it has earned that reputation. */
