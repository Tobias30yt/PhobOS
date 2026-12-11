#include "console.h"
#include "diagnostics.h"
#include "fat32.h"
#include "framebuffer.h"
#include "gd.h"
#include "glyph_cache.h"
#include "keyboard.h"
#include "memory.h"
#include "phobos.h"
#include "runtime.h"
#include "shell.h"
#include "timer.h"
#include "usb_storage.h"
static uint16_t u16(const uint8_t *p) { return p[0] | (uint16_t)p[1] << 8; }
static uint32_t u32(const uint8_t *p) { return u16(p) | (uint32_t)u16(p + 2) << 16; }
static int range(uint32_t off, uint32_t len, uint32_t size) {
    return off <= size && len <= size - off;
}
static GD_Output *output;
static void GD_CALL line(const char *s) {
    if (output->count >= GD_LINES)
        return;
    char *d = output->lines[output->count++];
    unsigned i = 0;
    while (i < GD_COLUMNS - 1 && s[i]) {
        d[i] = s[i];
        i++;
    }
    d[i] = 0;
}
static void list_entry(const FAT32DirEntry *e) {
    char row[64];
    unsigned i = 0;
    const char *name = e->name;
    while (*name && i < 12)
        row[i++] = *name++;
    while (i < 16)
        row[i++] = ' ';
    if (e->attributes & FAT32_ATTR_DIRECTORY) {
        const char *s = "<DIR>";
        while (*s)
            row[i++] = *s++;
    } else {
        char digits[10];
        unsigned n = 0;
        uint32_t size = e->size;
        do {
            digits[n++] = (char)('0' + size % 10);
            size /= 10;
        } while (size);
        while (n)
            row[i++] = digits[--n];
        row[i++] = ' ';
        row[i++] = 'B';
    }
    row[i] = 0;
    line(row);
}
static void GD_CALL files(void) { fat32_list(list_entry); }
static void GD_CALL system_info(void) {
    line("PhobOS 0.0.33 | x86-64");
    line("Software graphics | FAT32 | GD ABI 1");
}
static void GD_CALL terminal(void) {
    line("PhobOS Terminal");
    line("Interactive shell integration pending.");
}
static void GD_CALL disks(void) {
    unsigned count = usb_storage_count();
    if (!count) {
        line("No supported USB mass-storage devices found.");
        line("Connect a USB drive before booting PhobOS.");
        return;
    }
    for (unsigned index = 0; index < count; ++index) {
        UsbStorageInfo info;
        if (usb_storage_get_info(index, &info) != 0) {
            line("Could not read USB device information.");
            continue;
        }
        line("USB Mass Storage | Read-only");
        char row[GD_COLUMNS];
        unsigned pos = 0;
        for (unsigned i = 0; info.vendor[i] && pos < 8; ++i)
            row[pos++] = info.vendor[i];
        if (pos < sizeof(row) - 1)
            row[pos++] = ' ';
        for (unsigned i = 0; info.product[i] && pos < sizeof(row) - 1; ++i)
            row[pos++] = info.product[i];
        row[pos] = 0;
        line(row);

        uint64_t bytes = info.sector_count * info.sector_size;
        const char *units[] = {"B", "KiB", "MiB", "GiB", "TiB"};
        unsigned unit = 0;
        while (bytes >= 1024 && unit < 4) {
            bytes /= 1024;
            unit++;
        }
        char capacity[GD_COLUMNS];
        pos = 0;
        const char *label = "Capacity: ";
        while (*label)
            capacity[pos++] = *label++;
        char digits[24];
        unsigned digit_count = 0;
        do {
            digits[digit_count++] = (char)('0' + bytes % 10);
            bytes /= 10;
        } while (bytes && digit_count < sizeof(digits));
        while (digit_count)
            capacity[pos++] = digits[--digit_count];
        capacity[pos++] = ' ';
        label = units[unit];
        while (*label)
            capacity[pos++] = *label++;
        capacity[pos] = 0;
        line(capacity);
        line("Partition table | Filesystem | Size");
        if (!info.partition_count)
            line("No supported partition table found.");
        for (unsigned part = 0; part < info.partition_count; ++part) {
            const UsbStoragePartition *partition = &info.partitions[part];
            char partition_row[GD_COLUMNS];
            pos = 0;
            label = "Partition ";
            while (*label)
                partition_row[pos++] = *label++;
            unsigned number = part + 1, number_digits[4], number_count = 0;
            do {
                number_digits[number_count++] = number % 10;
                number /= 10;
            } while (number && number_count < 4);
            while (number_count)
                partition_row[pos++] = (char)('0' + number_digits[--number_count]);
            partition_row[pos++] = ' ';
            for (unsigned i = 0; partition->filesystem[i] && i < sizeof(partition->filesystem); ++i)
                if (pos < sizeof(partition_row) - 1)
                    partition_row[pos++] = partition->filesystem[i];
            uint64_t size = partition->sector_count * info.sector_size;
            unit = 0;
            while (size >= 1024 && unit < 4) {
                size /= 1024;
                unit++;
            }
            partition_row[pos++] = ' ';
            do {
                digits[digit_count++] = (char)('0' + size % 10);
                size /= 10;
            } while (size && digit_count < sizeof(digits));
            while (digit_count)
                partition_row[pos++] = digits[--digit_count];
            partition_row[pos++] = ' ';
            label = units[unit];
            while (*label && pos < sizeof(partition_row) - 1)
                partition_row[pos++] = *label++;
            partition_row[pos] = 0;
            line(partition_row);
        }
    }
}
static const GD_API api = {GD_ABI, line, files, system_info, terminal, disks};
int gd_collect(const char *name, GD_Output *target) {
    if (!target)
        return -1;
    target->count = 0;
    FAT32File f;
    uint8_t *raw = 0, *image = 0;
    int result = -1;
    if (fat32_open(name, &f) || f.size < 256 || f.size > 1024 * 1024)
        return -1;
    raw = kmalloc(f.size);
    if (!raw)
        return -1;
    if (fat32_read(&f, raw, f.size) != (int)f.size || u16(raw) != 0x5a4d)
        goto done;
    uint32_t pe = u32(raw + 60);
    if (!range(pe, 24, f.size) || u32(raw + pe) != 0x4550 || u16(raw + pe + 4) != 0x8664)
        goto done;
    uint32_t n = u16(raw + pe + 6), opt = u16(raw + pe + 20), o = pe + 24;
    if (!n || n > 32 || opt < 112 || !range(o, opt, f.size) || u16(raw + o) != 0x20b)
        goto done;
    uint32_t entry = u32(raw + o + 16), size = u32(raw + o + 56), headers = u32(raw + o + 60),
             dirs = u32(raw + o + 108);
    if (!size || size > 4 * 1024 * 1024 || entry >= size || !range(0, headers, size) ||
        !range(0, headers, f.size))
        goto done;
    /* ABI v1 accepts only position-independent images without imports or relocations. */
    if (dirs > (opt - 112) / 8)
        goto done;
    for (uint32_t i = 0; i < dirs; i++)
        if (u32(raw + o + 112 + i * 8) || u32(raw + o + 116 + i * 8))
            goto done;
    uint32_t st = o + opt;
    if (!range(st, n * 40, f.size))
        goto done;
    image = kcalloc(1, size);
    if (!image)
        goto done;
    memcpy(image, raw, headers);
    int executable = 0;
    for (uint32_t i = 0; i < n; i++) {
        uint8_t *s = raw + st + i * 40;
        uint32_t vs = u32(s + 8), va = u32(s + 12), rs = u32(s + 16), ro = u32(s + 20);
        uint32_t span = vs > rs ? vs : rs;
        if (va < headers || !range(va, span, size) || !range(ro, rs, f.size))
            goto done;
        for (uint32_t j = 0; j < i; j++) {
            uint8_t *t = raw + st + j * 40;
            uint32_t a = u32(t + 12), b = u32(t + 8), c = u32(t + 16);
            if (c > b)
                b = c;
            if (span && b && va < a + b && a < va + span)
                goto done;
        }
        memcpy(image + va, raw + ro, rs);
        if (entry >= va && entry - va < rs && (u32(s + 36) & 0x20000000))
            executable = 1;
    }
    if (!executable)
        goto done;
    output = target;
    ((void(GD_CALL *)(const GD_API *))(image + entry))(&api);
    output = 0;
    result = 0;
done:
    if (image)
        kfree(image);
    if (raw)
        kfree(raw);
    return result;
}

int gd_run(const char *name) {
    static GD_Output scratch;
    return gd_collect(name, &scratch);
}
