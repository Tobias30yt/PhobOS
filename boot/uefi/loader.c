#include "boot_trace.h"
#include "bootinfo.h"
#include <stddef.h>
#include <stdint.h>
typedef uint64_t Status;
typedef void *Handle;
#define ERR(x) ((x) >> 63)
#define EFI_ERROR(n) (0x8000000000000000ULL | (n))
typedef struct {
    uint32_t a;
    uint16_t b, c;
    uint8_t d[8];
} Guid;
typedef struct {
    uint32_t version, width, height, format, mask[4], stride;
} ModeInfo;
typedef struct {
    uint16_t year;
    uint8_t month, day, hour, minute, second, padding;
    uint32_t nanosecond;
    int16_t timezone;
    uint8_t daylight, padding2;
} EfiTime;
typedef struct {
    uint32_t max, mode;
    ModeInfo *info;
    uint64_t size, base, bytes;
} Mode;
typedef struct GOP GOP;
struct GOP {
    Status (*query)(GOP *, uint32_t, uint64_t *, ModeInfo **);
    Status (*set)(GOP *, uint32_t);
    void *blt;
    Mode *mode;
};
extern const unsigned char kernel_blob[], kernel_blob_end[];
extern void handoff(uint64_t entry, BootInfo *info, uint64_t stack) __attribute__((noreturn));
static BootInfo info;
static unsigned char map[262144] __attribute__((aligned(16)));
static void *bs;
#define FN(offset, type) (*(type *)((char *)bs + (offset)))
typedef Status (*Allocate)(uint32_t, uint32_t, uint64_t, uint64_t *);
typedef Status (*GetMap)(uint64_t *, void *, uint64_t *, uint64_t *, uint32_t *);
typedef Status (*Exit)(Handle, uint64_t);
typedef Status (*Locate)(Guid *, void *, void **);
typedef Status (*HandleProtocol)(Handle, Guid *, void **);
typedef Status (*Free)(void *);
typedef Status (*Print)(void *, const uint16_t *);
typedef Status (*OpenVolume)(void *, void **);
typedef Status (*OpenFile)(void *, void **, const uint16_t *, uint64_t, uint64_t);
typedef Status (*GetInfo)(void *, Guid *, uint64_t *, void *);
typedef Status (*ReadFile)(void *, uint64_t *, void *);
typedef Status (*CloseFile)(void *);
typedef Status (*FreePages)(uint64_t, uint64_t);
typedef Status (*GetTime)(EfiTime *, void *);

static int leap_year(unsigned year) {
    return year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
}

static uint64_t unix_time(const EfiTime *time) {
    static const uint8_t month_days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (time->year < 2020 || time->year > 9999 || time->month < 1 || time->month > 12 ||
        time->hour > 23 || time->minute > 59 || time->second > 59 ||
        (time->timezone != 2047 && (time->timezone < -1440 || time->timezone > 1440)))
        return 0;
    unsigned days = 0;
    for (unsigned year = 1970; year < time->year; year++)
        days += 365 + leap_year(year);
    for (unsigned month = 1; month < time->month; month++)
        days += month_days[month - 1] + (month == 2 && leap_year(time->year));
    unsigned max_day = month_days[time->month - 1] + (time->month == 2 && leap_year(time->year));
    if (time->day < 1 || time->day > max_day)
        return 0;
    days += time->day - 1;
    int64_t seconds = (int64_t)days * 86400 + time->hour * 3600 + time->minute * 60 + time->second;
    if (time->timezone != 2047)
        seconds -= (int64_t)time->timezone * 60;
    return seconds > 0 ? (uint64_t)seconds : 0;
}

static void load_time(void *system_table) {
    void *runtime = *(void **)((char *)system_table + 88);
    if (!runtime)
        return;
    EfiTime current;
    GetTime get_time = *(GetTime *)((char *)runtime + 24);
    if (!get_time || ERR(get_time(&current, 0)))
        return;
    info.unix_time = unix_time(&current);
    if (info.unix_time)
        boot_trace("[EFI] system clock available\r\n");
}

static void load_storage(Handle image) {
    Guid loaded_guid = {0x5b1b31a1, 0x9562, 0x11d2, {0x8e, 0x3f, 0x00, 0xa0, 0xc9, 0x69, 0x72, 0x3b}};
    Guid fs_guid = {0x964e5b22, 0x6459, 0x11d2, {0x8e, 0x39, 0x00, 0xa0, 0xc9, 0x69, 0x72, 0x3b}};
    Guid file_info_guid = {0x09576e92, 0x6d3f, 0x11d2, {0x8e, 0x39, 0x00, 0xa0, 0xc9, 0x69, 0x72, 0x3b}};
    Handle loaded = 0;
    void *fs = 0, *root = 0, *file = 0;
    boot_trace("[EFI] locating boot volume\r\n");
    if (ERR(FN(152, HandleProtocol)(image, &loaded_guid, (void **)&loaded)))
        goto unavailable;
    boot_trace("[EFI] loaded image located\r\n");
    Handle device = *(Handle *)((char *)loaded + 24);
    if (!device || ERR(FN(152, HandleProtocol)(device, &fs_guid, &fs))) {
        boot_trace("[EFI] boot volume protocol unavailable\r\n");
        goto unavailable;
    }
    boot_trace("[EFI] boot volume protocol located\r\n");
    if (ERR((*(OpenVolume *)((char *)fs + 8))(fs, &root))) {
        boot_trace("[EFI] boot volume open failed\r\n");
        goto unavailable;
    }
    boot_trace("[EFI] boot volume opened\r\n");
    static const uint16_t path[] = {'S','T','O','R','A','G','E','.','I','M','G',0};
    if (ERR((*(OpenFile *)((char *)root + 8))(root, &file, path, 1, 0)))
        goto unavailable;
    boot_trace("[EFI] storage file opened\r\n");
    uint8_t details[512];
    uint64_t details_size = sizeof(details);
    if (ERR((*(GetInfo *)((char *)file + 64))(file, &file_info_guid, &details_size, details)) ||
        details_size < 16)
        goto unavailable;
    boot_trace("[EFI] storage size read\r\n");
    uint64_t size = *(uint64_t *)(details + 8);
    if (!size || size > 0x20000000)
        goto unavailable;
    uint64_t pages = (size + 4095) / 4096;
    uint64_t storage = 0xffffffff;
    if (ERR(FN(40, Allocate)(1, 2, pages, &storage)))
        goto unavailable;
    boot_trace("[EFI] storage memory allocated\r\n");
    uint64_t remaining = size;
    if (ERR((*(ReadFile *)((char *)file + 32))(file, &remaining, (void *)storage)) ||
        remaining != size) {
        FN(48, FreePages)(storage, pages);
        goto unavailable;
    }
    boot_trace("[EFI] storage contents read\r\n");
    info.storage = storage;
    info.storage_size = size;
    (*(CloseFile *)((char *)file + 16))(file);
    (*(CloseFile *)((char *)root + 16))(root);
    boot_trace("[EFI] storage image loaded\r\n");
    return;

unavailable:
    if (file)
        (*(CloseFile *)((char *)file + 16))(file);
    if (root)
        (*(CloseFile *)((char *)root + 16))(root);
    boot_trace("[EFI] no STORAGE.IMG; using ATA disk\r\n");
}

static Status fail(void *st, const uint16_t *msg) {
    boot_trace("[EFI] failure: ");
    for (const uint16_t *p = msg; *p; ++p) {
        char c[2] = {(char)*p, 0};
        boot_trace(c);
    }
    void *out = *(void **)((char *)st + 64);
    if (out)
        (*(Print *)((char *)out + 8))(out, msg);
    return EFI_ERROR(1);
}
Status efi_main(Handle image, void *st) {
    boot_trace("[EFI] entry\r\n");
    bs = *(void **)((char *)st + 96);
    Guid guid = {0x9042a9de, 0x23dc, 0x4a38, {0x96, 0xfb, 0x7a, 0xde, 0xd0, 0x80, 0x51, 0x6a}};
    GOP *g = 0;
    if (ERR(FN(320, Locate)(&guid, 0, (void **)&g)))
        return fail(st, L"GOP unavailable\r\n");
    boot_trace("[EFI] GOP located\r\n");
    uint32_t best = 0xffffffff, full_hd = 0xffffffff;
    uint64_t score = 0;
    for (uint32_t n = 0; n < g->mode->max; n++) {
        ModeInfo *m = 0;
        uint64_t sz = 0;
        if (ERR(g->query(g, n, &sz, &m)))
            continue;
        if (m->format <= 1 && m->width <= 1920 && m->height <= 1080 && m->width >= 640 &&
            m->height >= 480) {
            uint64_t s = (uint64_t)m->width * m->height;
            if (m->width == 1920 && m->height == 1080)
                full_hd = n;
            if (s > score) {
                score = s;
                best = n;
            }
        }
        FN(72, Free)(m);
    }
    if (full_hd != 0xffffffff)
        best = full_hd;
    if (best == 0xffffffff || ERR(g->set(g, best)))
        return fail(st, L"No supported GOP mode\r\n");
    boot_trace("[EFI] GOP mode set\r\n");
    ModeInfo *m = g->mode->info;
    info.magic = BOOTINFO_MAGIC;
    info.framebuffer = g->mode->base;
    info.width = m->width;
    info.height = m->height;
    info.pitch = m->stride * 4;
    info.bpp = 32;
    info.red_position = m->format == 0 ? 0 : 16;
    info.green_position = 8;
    info.blue_position = m->format == 0 ? 16 : 0;
    info.red_size = info.green_size = info.blue_size = 8;
    load_time(st);
    load_storage(image);
    uint64_t dma = 0xffffffff;
    uint64_t dma_pages = BOOTINFO_DMA_SIZE / 4096;
    if (!ERR(FN(40, Allocate)(1, 2, dma_pages, &dma))) {
        info.dma = dma;
        info.dma_size = BOOTINFO_DMA_SIZE;
        boot_trace("[EFI] low DMA memory allocated\r\n");
    } else {
        boot_trace("[EFI] low DMA memory unavailable\r\n");
    }
    uint64_t base = 0x04000000, heap = 0xffffffff, stack = 0xffffffff;
    uint64_t bytes = (uint64_t)(kernel_blob_end - kernel_blob);
    if (bytes > 0x02000000 || ERR(FN(40, Allocate)(2, 1, 8192, &base)))
        return fail(st, L"Kernel allocation failed\r\n");
    if (ERR(FN(40, Allocate)(1, 2, 16384, &heap)) || ERR(FN(40, Allocate)(1, 2, 2048, &stack)))
        return fail(st, L"Heap or stack allocation failed\r\n");
    boot_trace("[EFI] memory allocated\r\n");
    info.heap = heap;
    for (uint64_t i = 0; i < bytes; i++)
        ((volatile unsigned char *)base)[i] = kernel_blob[i];
    boot_trace("[EFI] kernel copied\r\n");
    for (int attempt = 0; attempt < 8; attempt++) {
        uint64_t sz = sizeof(map), key = 0, desc = 0;
        uint32_t ver = 0;
        if (ERR(FN(56, GetMap)(&sz, map, &key, &desc, &ver)))
            return fail(st, L"Memory map failed\r\n");
        if (!ERR(FN(232, Exit)(image, key))) {
            boot_trace("[EFI] ExitBootServices OK\r\n");
            handoff(base, &info, stack + 2048 * 4096);
        }
        boot_trace("[EFI] ExitBootServices retry\r\n");
    }
    for (;;)
        __asm__ volatile("cli; hlt");
}
/* Future me, please check the edge case before deleting this. */
