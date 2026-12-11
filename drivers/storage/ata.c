#include "ata.h"
#include "bootinfo.h"
#include "io.h"
#include <string.h>

#define ATA_DATA 0x1F0
#define ATA_ERROR 0x1F1
#define ATA_COUNT 0x1F2
#define ATA_LBA_LOW 0x1F3
#define ATA_LBA_MID 0x1F4
#define ATA_LBA_HIGH 0x1F5
#define ATA_DRIVE 0x1F6
#define ATA_STATUS 0x1F7
#define ATA_COMMAND 0x1F7
#define ATA_CONTROL 0x3F6
#define ATA_BSY 0x80
#define ATA_DRQ 0x08
#define ATA_DF 0x20
#define ATA_ERR 0x01

static AtaDeviceInfo device_info;
static int probed, available;

static void ata_delay(void) {
    for (int i = 0; i < 4; i++) (void)inb(ATA_CONTROL);
}
static int wait_status(int data, uint8_t *final) {
    for (uint32_t i = 0; i < 1000000; i++) {
        uint8_t status = inb(ATA_STATUS);
        if (status == 0xff || !status) return -1;
        if (status & ATA_BSY) continue;
        if (status & (ATA_ERR | ATA_DF)) return -1;
        if (!data || (status & ATA_DRQ)) {
            if (final) *final = status;
            return 0;
        }
    }
    return -1;
}
static int probe(unsigned unit) {
    uint16_t id[256];
    outb(ATA_CONTROL, 0x02);
    outb(ATA_DRIVE, (uint8_t)(0xA0 | (unit << 4)));
    ata_delay();
    outb(ATA_COUNT, 0);
    outb(ATA_LBA_LOW, 0);
    outb(ATA_LBA_MID, 0);
    outb(ATA_LBA_HIGH, 0);
    outb(ATA_COMMAND, 0xEC);
    if (!inb(ATA_STATUS) || inb(ATA_STATUS) == 0xff || wait_status(0, 0)) return -1;
    /* ATAPI devices announce themselves through these signature bytes. */
    if (inb(ATA_LBA_MID) || inb(ATA_LBA_HIGH) || wait_status(1, 0)) return -1;
    for (unsigned i = 0; i < 256; i++) id[i] = inw(ATA_DATA);
    if (!(id[49] & (1u << 9))) return -1;
    uint64_t sectors = (uint32_t)id[60] | ((uint32_t)id[61] << 16);
    int lba48 = (id[83] & (1u << 10)) && (id[86] & (1u << 10));
    if (lba48) {
        uint64_t extended = (uint64_t)id[100] | ((uint64_t)id[101] << 16) |
                            ((uint64_t)id[102] << 32) | ((uint64_t)id[103] << 48);
        if (extended) sectors = extended;
    }
    if (!sectors) return -1;
    memset(&device_info, 0, sizeof(device_info));
    /* IDENTIFY strings are byte-swapped within each ATA word. */
    for (unsigned i = 0; i < 20; i++) {
        device_info.model[i * 2] = (char)(id[27 + i] >> 8);
        device_info.model[i * 2 + 1] = (char)id[27 + i];
    }
    device_info.model[40] = 0;
    unsigned first = 0, end = 40;
    while (first < end && device_info.model[first] == ' ') first++;
    while (end > first && device_info.model[end - 1] == ' ') end--;
    if (first) memmove(device_info.model, device_info.model + first, end - first);
    device_info.model[end - first] = 0;
    device_info.sectors = sectors;
    device_info.sector_size = 512;
    device_info.device = unit;
    device_info.lba = 1;
    device_info.lba48 = (uint8_t)lba48;
    return 0;
}
int ata_init(void) {
    if (probed) return available ? 0 : -1;
    probed = 1;
    available = 0;
    for (unsigned unit = 0; unit < 2; unit++) {
        if (!probe(unit)) { available = 1; return 0; }
    }
    return -1;
}
int ata_get_info(AtaDeviceInfo *info) {
    if (!info || ata_init()) return -1;
    *info = device_info;
    return 0;
}
static int bounds(uint64_t lba) {
    if (ata_init()) return -1;
    if (lba >= device_info.sectors) return -1;
    return lba > 0x0fffffff && !device_info.lba48 ? -1 : 0;
}
static void select_lba28(uint32_t lba) {
    outb(ATA_DRIVE, (uint8_t)(0xE0 | (device_info.device << 4) | ((lba >> 24) & 0x0f)));
    ata_delay();
}
static void taskfile(uint64_t lba, uint8_t command28, uint8_t command48) {
    if (lba <= 0x0fffffff) {
        select_lba28((uint32_t)lba);
        outb(ATA_COUNT, 1);
        outb(ATA_LBA_LOW, (uint8_t)lba);
        outb(ATA_LBA_MID, (uint8_t)(lba >> 8));
        outb(ATA_LBA_HIGH, (uint8_t)(lba >> 16));
        outb(ATA_COMMAND, command28);
        return;
    }
    outb(ATA_DRIVE, (uint8_t)(0x40 | (device_info.device << 4)));
    ata_delay();
    outb(ATA_COUNT, 0);
    outb(ATA_LBA_LOW, (uint8_t)(lba >> 24));
    outb(ATA_LBA_MID, (uint8_t)(lba >> 32));
    outb(ATA_LBA_HIGH, (uint8_t)(lba >> 40));
    outb(ATA_COUNT, 1);
    outb(ATA_LBA_LOW, (uint8_t)lba);
    outb(ATA_LBA_MID, (uint8_t)(lba >> 8));
    outb(ATA_LBA_HIGH, (uint8_t)(lba >> 16));
    outb(ATA_COMMAND, command48);
}
int ata_read_sector(uint64_t lba, void *buffer) {
    if (!buffer) return -1;
    if (boot_info && boot_info->magic == BOOTINFO_MAGIC && boot_info->storage) {
        if ((uint64_t)lba >= boot_info->storage_size / 512) return -1;
        const uint8_t *source = (const uint8_t *)boot_info->storage + (uint64_t)lba * 512;
        memcpy(buffer, source, 512);
        return 0;
    }
    if (bounds(lba)) return -1;
    outb(ATA_CONTROL, 2);
    if (wait_status(0, 0)) return -1;
    taskfile(lba, 0x20, 0x24);
    ata_delay();
    if (wait_status(1, 0)) return -1;
    uint8_t *bytes = buffer;
    for (unsigned i = 0; i < 256; i++) {
        uint16_t word = inw(ATA_DATA);
        bytes[i * 2] = (uint8_t)word;
        bytes[i * 2 + 1] = (uint8_t)(word >> 8);
    }
    ata_delay();
    return wait_status(0, 0);
}
int ata_write_sector(uint64_t lba, const void *buffer) {
    if (!buffer) return -1;
    if (boot_info && boot_info->magic == BOOTINFO_MAGIC && boot_info->storage) {
        if ((uint64_t)lba >= boot_info->storage_size / 512) return -1;
        uint8_t *destination = (uint8_t *)boot_info->storage + (uint64_t)lba * 512;
        memcpy(destination, buffer, 512);
        return 0;
    }
    if (bounds(lba)) return -1;
    outb(ATA_CONTROL, 2);
    if (wait_status(0, 0)) return -1;
    taskfile(lba, 0x30, 0x34);
    ata_delay();
    if (wait_status(1, 0)) return -1;
    const uint8_t *bytes = buffer;
    for (unsigned i = 0; i < 512; i += 2)
        outw(ATA_DATA, (uint16_t)(bytes[i] | ((uint16_t)bytes[i + 1] << 8)));
    ata_delay();
    if (wait_status(0, 0)) return -1;
    outb(ATA_COMMAND, 0xE7);
    ata_delay();
    return wait_status(0, 0);
}
