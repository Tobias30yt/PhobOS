#ifndef FAT32_H
#define FAT32_H

#include <stdint.h>

#define FAT32_ATTR_READ_ONLY 0x01
#define FAT32_ATTR_HIDDEN 0x02
#define FAT32_ATTR_SYSTEM 0x04
#define FAT32_ATTR_VOLUME 0x08
#define FAT32_ATTR_DIRECTORY 0x10
#define FAT32_ATTR_ARCHIVE 0x20

typedef struct {
    uint32_t first_cluster;
    uint32_t size;
    uint8_t attributes;

} FAT32File;

typedef struct {
    char name[13];

    uint32_t first_cluster;
    uint32_t size;
    uint8_t attributes;

} FAT32DirEntry;

typedef void (*FAT32ListCallback)(const FAT32DirEntry *entry);

int fat32_init(void);

int fat32_open(const char *name, FAT32File *file);

int fat32_read(const FAT32File *file, void *buffer, uint32_t capacity);

int fat32_list(FAT32ListCallback callback);
int fat32_list_path(const char *path, FAT32ListCallback callback);

int fat32_create_file(const char *path, const void *data, uint32_t size);
int fat32_mkdir(const char *path);
#endif
/* A little defensive code never hurt anyone. This code is very defensive. */
