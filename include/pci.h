#ifndef PCI_H
#define PCI_H
#include <stdint.h>

typedef struct {
    uint16_t vendor_id;
    uint16_t device_id;
    uint8_t bus;
    uint8_t device;
    uint8_t function;
    uint8_t class_code;
    uint8_t subclass;
    uint8_t programming_interface;
    uint8_t revision;
} PciDevice;

unsigned pci_display_count(void);
int pci_find_class(uint8_t class_code, uint8_t subclass, uint8_t programming_interface,
                   PciDevice *result);
uint64_t pci_mmio_bar(const PciDevice *device, unsigned bar_index);
int pci_enable_mmio_bus_master(const PciDevice *device);
#endif
