#ifndef ATA_H
#define ATA_H

#include <stdint.h>

typedef struct {
    char model[41];
    uint64_t sectors;
    uint32_t sector_size;
    unsigned device;
    uint8_t lba;
    uint8_t lba48;
} AtaDeviceInfo;

/* Probe primary-channel master/slave once. RAM-disk boots need no ATA device. */
int ata_init(void);
int ata_get_info(AtaDeviceInfo *info);
int ata_read_sector(uint64_t lba, void *buffer);
int ata_write_sector(uint64_t lba, const void *buffer);

#endif
