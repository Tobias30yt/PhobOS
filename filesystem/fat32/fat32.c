#include "fat32.h"
#include "ata.h"

#define SECTOR_SIZE 512
#define FAT32_EOC 0x0FFFFFF8

static uint32_t fat_start;
static uint32_t data_start;
static uint32_t root_cluster;
static uint32_t cluster_count;
static uint32_t fat_size;

static uint8_t sectors_per_cluster;
static uint8_t mounted;
static uint8_t copies;
static uint16_t fsinfo, backup, reserved_count;
static uint8_t writable;

static uint16_t read16(const uint8_t *p) { return (uint16_t)p[0] | ((uint16_t)p[1] << 8); }

static uint32_t read32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int valid_cluster(uint32_t cluster) { return cluster >= 2 && cluster < cluster_count + 2; }

static uint32_t cluster_to_lba(uint32_t cluster) {
    return data_start + (cluster - 2) * sectors_per_cluster;
}

static uint32_t next_cluster(uint32_t cluster) {
    uint8_t sector[SECTOR_SIZE];

    if (!valid_cluster(cluster))
        return 0;

    uint32_t offset = cluster * 4;
    uint32_t lba = fat_start + offset / SECTOR_SIZE;

    if (lba >= fat_start + fat_size)
        return 0;

    if (ata_read_sector(lba, sector) != 0)
        return 0;

    return read32(sector + offset % SECTOR_SIZE) & 0x0FFFFFFF;
}

int fat32_init(void) {
    uint8_t sector[SECTOR_SIZE];

    mounted = 0;

    if (ata_read_sector(0, sector) != 0)
        return -1;

    if (sector[510] != 0x55 || sector[511] != 0xAA)
        return -1;

    uint16_t bytes_per_sector = read16(sector + 11);
    uint16_t reserved = read16(sector + 14);
    uint8_t fat_count = sector[16];

    sectors_per_cluster = sector[13];

    fat_size = read32(sector + 36);
    root_cluster = read32(sector + 44);

    uint32_t total_sectors = read32(sector + 32);

    if (bytes_per_sector != 512 || sectors_per_cluster == 0 || sectors_per_cluster > 128 ||
        (sectors_per_cluster & (sectors_per_cluster - 1)) != 0 || reserved == 0 || fat_count == 0 ||
        fat_size == 0 || read16(sector + 17) != 0 || read16(sector + 22) != 0)
        return -1;

    copies = fat_count;
    reserved_count = reserved;
    fsinfo = read16(sector + 48);
    backup = read16(sector + 50);
    writable = !(read16(sector + 40) & 0x80) && copies <= 2;
    fat_start = reserved;
    data_start = reserved + fat_count * fat_size;

    if (total_sectors <= data_start)
        return -1;

    cluster_count = (total_sectors - data_start) / sectors_per_cluster;

    if ((uint64_t)fat_size * 128 < (uint64_t)cluster_count + 2 || cluster_count < 65525 ||
        !valid_cluster(root_cluster))
        return -1;

    mounted = 1;

    return 0;
}

static char uppercase(char c) {
    if (c >= 'a' && c <= 'z')
        return c - 32;

    return c;
}

// Convert HELLO.TXT into "HELLO   TXT"
static int format_name(const char *name, char output[11]) {
    if (!name || !*name)
        return -1;

    for (int i = 0; i < 11; i++)
        output[i] = ' ';

    int position = 0;

    while (*name && *name != '.') {
        if (position >= 8)
            return -1;

        output[position++] = uppercase(*name++);
    }

    if (position == 0)
        return -1;

    if (*name == '.') {
        name++;
        position = 8;

        while (*name) {
            if (position >= 11 || *name == '.')
                return -1;

            output[position++] = uppercase(*name++);
        }
    }

    return 0;
}

static int lookup(uint32_t directory, const char *name, FAT32File *file) {
    uint8_t sector[SECTOR_SIZE];
    char target[11];

    if (!mounted || !file)
        return -1;

    if (format_name(name, target) != 0)
        return -1;

    uint32_t cluster = directory;

    for (uint32_t visited = 0; visited < cluster_count && valid_cluster(cluster); visited++) {
        uint32_t lba = cluster_to_lba(cluster);

        for (int s = 0; s < sectors_per_cluster; s++) {
            if (ata_read_sector(lba + s, sector) != 0)
                return -1;

            for (int offset = 0; offset < 512; offset += 32) {
                uint8_t *entry = sector + offset;

                if (entry[0] == 0x00)
                    return -1;

                if (entry[0] == 0xE5)
                    continue;

                // Skip LFN, volume labels and directories
                if (entry[11] & 0x08)
                    continue;

                int match = 1;

                for (int i = 0; i < 11; i++) {
                    if (entry[i] != (uint8_t)target[i]) {
                        match = 0;
                        break;
                    }
                }

                if (!match)
                    continue;

                file->attributes = entry[11];

                file->first_cluster =
                    (((uint32_t)read16(entry + 20) << 16) | read16(entry + 26)) & 0x0FFFFFFF;

                file->size = read32(entry + 28);

                return 0;
            }
        }

        cluster = next_cluster(cluster);

        if (cluster >= FAT32_EOC)
            break;
    }

    return -1;
}

/* Resolve absolute or root-relative 8.3 paths. */
int fat32_open(const char *path, FAT32File *file) {
    if (!mounted || !path || !file)
        return -1;
    uint32_t directory = root_cluster;
    while (*path == '/')
        path++;
    if (!*path) {
        file->first_cluster = directory;
        file->size = 0;
        file->attributes = FAT32_ATTR_DIRECTORY;
        return 0;
    }
    while (*path) {
        char name[13];
        unsigned n = 0;
        while (*path && *path != '/') {
            if (n == 12)
                return -1;
            name[n++] = *path++;
        }
        name[n] = 0;
        if (lookup(directory, name, file))
            return -1;
        if (*path && !(file->attributes & FAT32_ATTR_DIRECTORY))
            return -1;
        while (*path == '/')
            path++;
        if (!*path)
            return 0;
        directory = file->first_cluster;
    }
    return -1;
}

int fat32_read(const FAT32File *file, void *buffer, uint32_t capacity) {
    uint8_t sector[SECTOR_SIZE];

    if (!mounted || !file || !buffer || (file->attributes & FAT32_ATTR_DIRECTORY))
        return -1;

    uint8_t *output = buffer;
    uint32_t remaining = file->size;

    if (remaining > capacity)
        remaining = capacity;

    if (remaining > 0x7FFFFFFF)
        return -1;

    uint32_t copied = 0;
    uint32_t cluster = file->first_cluster;

    for (uint32_t visited = 0; remaining > 0 && valid_cluster(cluster) && visited < cluster_count;
         visited++) {
        uint32_t lba = cluster_to_lba(cluster);

        for (int s = 0; s < sectors_per_cluster && remaining > 0; s++) {
            if (ata_read_sector(lba + s, sector) != 0)
                return -1;

            uint32_t count = remaining < SECTOR_SIZE ? remaining : SECTOR_SIZE;

            for (uint32_t i = 0; i < count; i++)
                output[copied++] = sector[i];

            remaining -= count;
        }

        if (remaining > 0)
            cluster = next_cluster(cluster);
    }

    if (remaining != 0)
        return -1;

    return (int)copied;
}
static void decode_filename(const uint8_t *raw, char *output) {
    int pos = 0;

    // Filename
    for (int i = 0; i < 8; i++) {
        if (raw[i] == ' ')
            break;

        output[pos++] = raw[i];
    }

    // Extension
    if (raw[8] != ' ') {
        output[pos++] = '.';

        for (int i = 8; i < 11; i++) {
            if (raw[i] == ' ')
                break;

            output[pos++] = raw[i];
        }
    }

    output[pos] = '\0';
}

int fat32_list_path(const char *path, FAT32ListCallback callback) {
    FAT32File dir;
    if (!callback || fat32_open(path, &dir) || !(dir.attributes & FAT32_ATTR_DIRECTORY))
        return -1;

    uint8_t sector[512];

    uint32_t cluster = dir.first_cluster;

    // Prevent infinite loops on corrupted FAT chains
    uint32_t visited = 0;

    while (valid_cluster(cluster)) {
        if (++visited > cluster_count)
            return -1;

        uint32_t lba = cluster_to_lba(cluster);

        for (uint32_t s = 0; s < sectors_per_cluster; s++) {
            if (ata_read_sector(lba + s, sector) != 0)
                return -1;

            for (int offset = 0; offset < 512; offset += 32) {
                const uint8_t *raw = sector + offset;

                // End of directory
                if (raw[0] == 0x00)
                    return 0;

                // Deleted entry
                if (raw[0] == 0xE5)
                    continue;

                uint8_t attributes = raw[11];

                // Skip long filenames
                if (attributes == 0x0F)
                    continue;

                // Skip volume labels
                if (attributes & FAT32_ATTR_VOLUME)
                    continue;

                FAT32DirEntry entry;

                decode_filename(raw, entry.name);

                entry.attributes = attributes;

                uint32_t high = (uint32_t)raw[20] | ((uint32_t)raw[21] << 8);

                uint32_t low = (uint32_t)raw[26] | ((uint32_t)raw[27] << 8);

                entry.first_cluster = ((high << 16) | low) & 0x0FFFFFFF;

                entry.size = (uint32_t)raw[28] | ((uint32_t)raw[29] << 8) |
                             ((uint32_t)raw[30] << 16) | ((uint32_t)raw[31] << 24);

                callback(&entry);
            }
        }

        cluster = next_cluster(cluster);

        if (cluster >= 0x0FFFFFF8 && cluster <= 0x0FFFFFFF)
            return 0;
    }

    return -1;
}
int fat32_list(FAT32ListCallback callback) { return fat32_list_path("/", callback); }

/* Create-only writes: never overwrite existing files. */
static void put32(uint8_t *p, uint32_t v) {
    for (unsigned i = 0; i < 4; i++)
        p[i] = (uint8_t)(v >> (8 * i));
}
static void set_entry_cluster(uint8_t *e, uint32_t c) {
    e[20] = c >> 16;
    e[21] = c >> 24;
    e[26] = c;
    e[27] = c >> 8;
}
static int set_fat(uint32_t c, uint32_t v) {
    uint8_t b[512];
    for (unsigned f = 0; f < copies; f++) {
        uint32_t l = fat_start + f * fat_size + c / 128;
        if (ata_read_sector(l, b))
            return -1;
        uint8_t *p = b + (c % 128) * 4;
        put32(p, (read32(p) & 0xF0000000) | (v & 0x0FFFFFFF));
        if (ata_write_sector(l, b))
            return -1;
    }
    return 0;
}
static int invalidate_info(void) {
    uint8_t b[512];
    uint32_t loc[2] = {fsinfo, (uint32_t)backup + fsinfo};
    for (unsigned i = 0; i < 2; i++) {
        if (!loc[i] || loc[i] >= reserved_count || (i && !backup))
            continue;
        if (ata_read_sector(loc[i], b))
            return -1;
        if (read32(b) == 0x41615252 && read32(b + 484) == 0x61417272) {
            put32(b + 488, 0xFFFFFFFF);
            put32(b + 492, 0xFFFFFFFF);
            if (ata_write_sector(loc[i], b))
                return -1;
        }
    }
    return 0;
}
static uint32_t allocate(void) {
    uint8_t b[512];
    for (uint32_t c = 2; c < cluster_count + 2;) {
        // #WHY 128? A 512-byte sector holds 128 four-byte FAT entries. Mystery solved.
        if (ata_read_sector(fat_start + c / 128, b))
            return 0;
        for (; c < cluster_count + 2;) {
            if (!(read32(b + (c % 128) * 4) & 0x0FFFFFFF))
                return set_fat(c, 0x0FFFFFFF) ? 0 : c;
            if (++c % 128 == 0)
                break;
        }
    }
    return 0;
}
static void release_chain(uint32_t c) {
    for (uint32_t i = 0; valid_cluster(c) && i < cluster_count; i++) {
        uint32_t n = next_cluster(c);
        if (set_fat(c, 0))
            break;
        c = n;
    }
}
static int create(const char *path, const void *data, uint32_t size, int directory) {
    if (!mounted || !writable || !path || (!data && size))
        return -1;
    char parent[256], name[13], raw[11];
    unsigned n = 0, last = 0;
    while (path[n]) {
        if (n >= 254)
            return -1;
        if (path[n] == '/')
            last = n + 1;
        n++;
    }
    if (n == last || n - last > 12)
        return -1;
    for (unsigned i = 0; i < last; i++)
        parent[i] = path[i];
    parent[last] = 0;
    for (unsigned i = last; i <= n; i++)
        name[i - last] = path[i];
    for (unsigned i = 0; name[i]; i++) {
        char c = uppercase(name[i]);
        if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.'))
            return -1;
    }
    if (format_name(name, raw))
        return -1;
    FAT32File p;
    if (fat32_open(last ? parent : "/", &p) || !(p.attributes & 16))
        return -1;
    uint8_t b[512];
    uint32_t slot = 0, tail = 0;
    unsigned off = 0;
    int end = 0;
    for (uint32_t c = p.first_cluster, i = 0; valid_cluster(c) && i < cluster_count; i++) {
        tail = c;
        for (unsigned s = 0; s < sectors_per_cluster && !end; s++) {
            uint32_t l = cluster_to_lba(c) + s;
            if (ata_read_sector(l, b))
                return -1;
            for (unsigned o = 0; o < 512; o += 32) {
                if (b[o] == 0 || b[o] == 0xE5) {
                    if (!slot) {
                        slot = l;
                        off = o;
                    }
                    if (!b[o]) {
                        end = 1;
                        break;
                    }
                    continue;
                }
                unsigned k = 0;
                while (k < 11 && b[o + k] == (uint8_t)raw[k])
                    k++;
                if (k == 11)
                    return -1;
            }
        }
        if (end)
            break;
        uint32_t next = next_cluster(c);
        if (next >= FAT32_EOC) {
            end = 1;
            break;
        }
        c = next;
    }
    if (!end || invalidate_info())
        return -1;
    if (!slot) {
        uint32_t c = allocate();
        if (!c)
            return -1;
        for (unsigned i = 0; i < 512; i++)
            b[i] = 0;
        for (unsigned s = 0; s < sectors_per_cluster; s++)
            if (ata_write_sector(cluster_to_lba(c) + s, b)) {
                release_chain(c);
                return -1;
            }
        if (set_fat(tail, c))
            return -1;
        slot = cluster_to_lba(c);
        off = 0;
    }
    uint32_t first = 0, prev = 0, pos = 0;
    while (pos < size || (directory && !first)) {
        uint32_t c = allocate();
        if (!c)
            goto fail;
        if (!first)
            first = c;
        if (prev && set_fat(prev, c))
            return -1;
        prev = c;
        for (unsigned s = 0; s < sectors_per_cluster; s++) {
            for (unsigned i = 0; i < 512; i++)
                b[i] = 0;
            if (directory && s == 0) {
                for (unsigned i = 0; i < 11; i++)
                    b[i] = b[32 + i] = ' ';
                b[0] = '.';
                b[32] = b[33] = '.';
                b[11] = b[43] = 16;
                set_entry_cluster(b, c);
                set_entry_cluster(b + 32, p.first_cluster == root_cluster ? 0 : p.first_cluster);
            } else if (!directory) {
                for (unsigned i = 0; i < 512 && pos < size; i++)
                    b[i] = ((const uint8_t *)data)[pos++];
            }
            if (ata_write_sector(cluster_to_lba(c) + s, b))
                goto fail;
        }
    }
    if (ata_read_sector(slot, b))
        goto fail;
    for (unsigned i = 0; i < 32; i++)
        b[off + i] = 0;
    for (unsigned i = 0; i < 11; i++)
        b[off + i] = raw[i];
    b[off + 11] = directory ? 16 : 32;
    set_entry_cluster(b + off, first);
    put32(b + off + 28, size);
    /* On uncertain commit failure keep allocation to avoid dangling entries. */
    return ata_write_sector(slot, b);
fail:
    /* FUCK, the chain was only half-written. Free it before we leave. */
    release_chain(first);
    return -1;
}
int fat32_create_file(const char *path, const void *data, uint32_t size) {
    return create(path, data, size, 0);
}
int fat32_mkdir(const char *path) { return create(path, 0, 0, 1); }
/* One more guard, because optimism is not a memory-safety strategy. */
