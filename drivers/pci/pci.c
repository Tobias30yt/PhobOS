#include "pci.h"
#include "io.h"

static uint32_t read_config(unsigned bus, unsigned dev, unsigned fn, unsigned reg) {
    outl(0xcf8, 0x80000000u | (bus << 16) | (dev << 11) | (fn << 8) | (reg & 0xfc));
    return inl(0xcfc);
}

static void write_config16(unsigned bus, unsigned dev, unsigned fn, unsigned reg, uint16_t value) {
    outl(0xcf8, 0x80000000u | (bus << 16) | (dev << 11) | (fn << 8) | (reg & 0xfc));
    outw((uint16_t)(0xcfc + (reg & 2)), value);
}

static int read_device(unsigned bus, unsigned dev, unsigned fn, PciDevice *result) {
    uint32_t identity = read_config(bus, dev, fn, 0);
    if ((identity & 0xffff) == 0xffff)
        return 0;
    uint32_t class_revision = read_config(bus, dev, fn, 8);
    result->vendor_id = (uint16_t)identity;
    result->device_id = (uint16_t)(identity >> 16);
    result->bus = (uint8_t)bus;
    result->device = (uint8_t)dev;
    result->function = (uint8_t)fn;
    result->revision = (uint8_t)class_revision;
    result->programming_interface = (uint8_t)(class_revision >> 8);
    result->subclass = (uint8_t)(class_revision >> 16);
    result->class_code = (uint8_t)(class_revision >> 24);
    return 1;
}

unsigned pci_display_count(void) {
    unsigned count = 0;
    for (unsigned b = 0; b < 256; b++)
        for (unsigned d = 0; d < 32; d++) {
            if ((read_config(b, d, 0, 0) & 0xffff) == 0xffff)
                continue;
            unsigned n = (read_config(b, d, 0, 12) & 0x800000) ? 8 : 1;
            for (unsigned f = 0; f < n; f++) {
                if ((read_config(b, d, f, 0) & 0xffff) == 0xffff)
                    continue;
                if ((read_config(b, d, f, 8) >> 24) == 3)
                    count++;
            }
        }
    return count;
}

int pci_find_class(uint8_t class_code, uint8_t subclass, uint8_t programming_interface,
                   PciDevice *result) {
    if (!result)
        return -1;
    for (unsigned b = 0; b < 256; b++)
        for (unsigned d = 0; d < 32; d++) {
            PciDevice device;
            if (!read_device(b, d, 0, &device))
                continue;
            unsigned functions = (read_config(b, d, 0, 12) & 0x800000) ? 8 : 1;
            for (unsigned f = 0; f < functions; f++) {
                if (f && !read_device(b, d, f, &device))
                    continue;
                if (device.class_code == class_code && device.subclass == subclass &&
                    device.programming_interface == programming_interface) {
                    *result = device;
                    return 0;
                }
            }
        }
    return -1;
}

uint64_t pci_mmio_bar(const PciDevice *device, unsigned bar_index) {
    if (!device || bar_index >= 6)
        return 0;
    uint32_t low = read_config(device->bus, device->device, device->function,
                               0x10 + bar_index * 4);
    if (low & 1)
        return 0;
    unsigned type = (low >> 1) & 3;
    if (type == 2) {
        if (bar_index >= 5)
            return 0;
        uint32_t high = read_config(device->bus, device->device, device->function,
                                    0x10 + (bar_index + 1) * 4);
        uint64_t address = ((uint64_t)high << 32) | (low & 0xfffffff0);
        return address ? address : 0;
    }
    if (type != 0 && type != 1)
        return 0;
    uint32_t address = low & 0xfffffff0;
    return address ? address : 0;
}

int pci_enable_mmio_bus_master(const PciDevice *device) {
    if (!device)
        return -1;
    if (!pci_mmio_bar(device, 0))
        return -1;
    outl(0xcf8, 0x80000000u | ((uint32_t)device->bus << 16) |
                    ((uint32_t)device->device << 11) | ((uint32_t)device->function << 8) | 4);
    uint16_t command = inw(0xcfc) | 0x0006;
    write_config16(device->bus, device->device, device->function, 4, command);
    return 0;
}
/* Yes, the buffer is bounded. Infinite buffers are still not in the budget. */
