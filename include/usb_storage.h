#ifndef PH_USB_STORAGE_H
#define PH_USB_STORAGE_H

#include <stdint.h>

#define USB_STORAGE_PARTITIONS_MAX 8

typedef struct {
    uint8_t type;
    uint64_t first_sector;
    uint64_t sector_count;
    char filesystem[8];
} UsbStoragePartition;

typedef struct {
    char vendor[9];
    char product[17];
    uint64_t sector_count;
    uint32_t sector_size;
    unsigned partition_count;
    UsbStoragePartition partitions[USB_STORAGE_PARTITIONS_MAX];
} UsbStorageInfo;

int usb_storage_init(void);
unsigned usb_storage_count(void);
int usb_storage_get_info(unsigned index, UsbStorageInfo *info);
int usb_storage_read_sector(unsigned index, uint64_t lba, void *buffer);

#endif
