#include "png.h"
#include "fat32.h"
#include "memory.h"
#include "runtime.h"
#include <stddef.h>

/* Bounded RFC 1951 decoder, including stored, fixed and dynamic blocks. */
typedef struct {
    const uint8_t *p;
    size_t n, pos;
    uint32_t bits, count;
    int error;
} Bits;
typedef struct {
    uint16_t count[16], symbol[288];
} Huff;
static unsigned take(Bits *b, unsigned n) {
    while (b->count < n) {
        if (b->pos == b->n) {
            b->error = 1;
            return 0;
        }
        b->bits |= (uint32_t)b->p[b->pos++] << b->count;
        b->count += 8;
    }
    unsigned v = b->bits & ((1u << n) - 1);
    b->bits >>= n;
    b->count -= n;
    return v;
}
static int build(Huff *h, const uint8_t *length, unsigned n) {
    unsigned offsets[16] = {0};
    memset(h, 0, sizeof *h);
    for (unsigned i = 0; i < n; i++) {
        if (length[i] > 15)
            return -1;
        h->count[length[i]]++;
    }
    int left = 1;
    for (unsigned i = 1; i <= 15; i++) {
        left = left * 2 - h->count[i];
        if (left < 0)
            return -1;
        if (i < 15)
            offsets[i + 1] = offsets[i] + h->count[i];
    }
    for (unsigned i = 0; i < n; i++)
        if (length[i])
            h->symbol[offsets[length[i]]++] = i;
    return 0;
}
static int decode(Bits *b, const Huff *h) {
    unsigned code = 0, first = 0, index = 0;
    for (unsigned len = 1; len <= 15; len++) {
        code |= take(b, 1);
        if (b->error)
            return -1;
        unsigned count = h->count[len];
        if (code >= first && code - first < count)
            return h->symbol[index + code - first];
        index += count;
        first = (first + count) << 1;
        code <<= 1;
    }
    return -1;
}
static int inflate(const uint8_t *src, size_t n, uint8_t *out, size_t cap) {
    static const uint16_t lb[] = {3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23, 27,
                                  31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
    static const uint8_t le[] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2,
                                 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    static const uint16_t db[] = {1,    2,    3,    4,    5,    7,    9,    13,    17,    25,
                                  33,   49,   65,   97,   129,  193,  257,  385,   513,   769,
                                  1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
    static const uint8_t order[] = {16, 17, 18, 0, 8,  7, 9,  6, 10, 5,
                                    11, 4,  12, 3, 13, 2, 14, 1, 15};
    if (n < 6 || (src[0] & 15) != 8 || (src[0] >> 4) > 7 || ((src[0] * 256u + src[1]) % 31) ||
        (src[1] & 32))
        return -1;
    Bits b = {.p = src + 2, .n = n - 6};
    size_t pos = 0;
    unsigned final;
    do {
        final = take(&b, 1);
        unsigned type = take(&b, 2);
        if (b.error || type == 3)
            return -1;
        if (!type) {
            b.bits = 0;
            b.count = 0;
            unsigned len = take(&b, 16), inv = take(&b, 16);
            if ((len ^ inv) != 65535 || len > cap - pos)
                return -1;
            while (len--)
                out[pos++] = take(&b, 8);
            if (b.error)
                return -1;
            continue;
        }
        Huff lit, dist, cl;
        uint8_t lengths[320] = {0};
        unsigned nl = 288, nd = 32;
        if (type == 1) {
            for (unsigned i = 0; i < 288; i++)
                lengths[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
            for (unsigned i = 288; i < 320; i++)
                lengths[i] = 5;
        } else {
            nl = take(&b, 5) + 257;
            nd = take(&b, 5) + 1;
            unsigned nc = take(&b, 4) + 4;
            uint8_t codes[19] = {0};
            if (nl > 286 || b.error)
                return -1;
            for (unsigned i = 0; i < nc; i++)
                codes[order[i]] = take(&b, 3);
            if (build(&cl, codes, 19))
                return -1;
            for (unsigned i = 0; i < nl + nd;) {
                int s = decode(&b, &cl);
                if (s < 0)
                    return -1;
                if (s < 16) {
                    lengths[i++] = s;
                    continue;
                }
                unsigned repeat;
                uint8_t value = 0;
                if (s == 16) {
                    if (!i)
                        return -1;
                    value = lengths[i - 1];
                    repeat = take(&b, 2) + 3;
                } else if (s == 17)
                    repeat = take(&b, 3) + 3;
                else
                    repeat = take(&b, 7) + 11;
                if (b.error || repeat > nl + nd - i)
                    return -1;
                while (repeat--)
                    lengths[i++] = value;
            }
        }
        if (!lengths[256] || build(&lit, lengths, nl) || build(&dist, lengths + nl, nd))
            return -1;
        for (;;) {
            int s = decode(&b, &lit);
            if (s < 0 || s > 285)
                return -1;
            if (s == 256)
                break;
            if (s < 256) {
                if (pos == cap)
                    return -1;
                out[pos++] = s;
                continue;
            }
            unsigned len = lb[s - 257] + take(&b, le[s - 257]);
            int d = decode(&b, &dist);
            if (d < 0 || d >= 30)
                return -1;
            unsigned distance = db[d] + take(&b, d < 4 ? 0 : (d / 2 - 1));
            if (b.error || distance > pos || len > cap - pos)
                return -1;
            while (len--) {
                out[pos] = out[pos - distance];
                pos++;
            }
        }
    } while (!final);
    if (pos != cap || b.error)
        return -1;
    uint32_t a = 1, c = 0;
    for (size_t i = 0; i < cap; i++) {
        a = (a + out[i]) % 65521;
        c = (c + a) % 65521;
    }
    uint32_t expected = ((uint32_t)src[n - 4] << 24) | ((uint32_t)src[n - 3] << 16) |
                        ((uint32_t)src[n - 2] << 8) | src[n - 1];
    return ((c << 16) | a) == expected ? 0 : -1;
}
static uint32_t be(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}
static unsigned absdiff(int x) { return x < 0 ? -x : x; }
static int paeth(int a, int b, int c) {
    int p = a + b - c;
    unsigned x = absdiff(p - a), y = absdiff(p - b), z = absdiff(p - c);
    return x <= y && x <= z ? a : y <= z ? b : c;
}
static int png_decode_impl(const uint8_t *file, size_t file_size, PngImage *image,
                           int preserve_alpha, size_t pixel_limit) {
    uint8_t *compressed = 0, *raw = 0;
    uint32_t *pixels = 0;
    uint32_t w = 0, h = 0, channels = 0;
    size_t used = 0;
    int end = 0, result = -1;
    static const uint8_t signature[] = {137, 80, 78, 71, 13, 10, 26, 10};
    if (!image || !file)
        return -1;
    *image = (PngImage){0};
    if (file_size < 33 || file_size > 8u * 1024 * 1024)
        return -1;
    compressed = kmalloc(file_size);
    if (!compressed || memcmp(file, signature, 8))
        goto done;
    for (size_t pos = 8; pos + 12 <= file_size;) {
        uint32_t n = be(file + pos);
        const uint8_t *type = file + pos + 4, *p = type + 4;
        if (n > file_size - pos - 12)
            goto done;
        uint32_t crc = 0xffffffffu;
        for (size_t i = 0; i < (size_t)n + 4; i++) {
            crc ^= type[i];
            for (int j = 0; j < 8; j++)
                crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1)));
        }
        if (~crc != be(p + n))
            goto done;
        if (!memcmp(type, "IHDR", 4)) {
            if (pos != 8 || n != 13)
                goto done;
            w = be(p);
            h = be(p + 4);
            if (!w || !h || w > 4096 || h > 4096 ||             (uint64_t)w * h > pixel_limit || p[8] != 8 ||
                (p[9] != 2 && p[9] != 6) || p[10] || p[11] || p[12])
                goto done;
            channels = p[9] == 2 ? 3 : 4;
        } else if (!memcmp(type, "IDAT", 4)) {
            if (!channels || n > file_size - used)
                goto done;
            memcpy(compressed + used, p, n);
            used += n;
        } else if (!memcmp(type, "IEND", 4)) {
            if (n)
                goto done;
            end = 1;
            break;
        } else if (!(type[0] & 32) && memcmp(type, "PLTE", 4))
            goto done;
        pos += (size_t)n + 12;
    }
    if (!end || !channels || !used)
        goto done;
    size_t stride = (size_t)w * channels + 1;
    raw = kmalloc(stride * h);
    if (!raw || inflate(compressed, used, raw, stride * h))
        goto done;
    kfree(compressed);
    compressed = 0;
    pixels = kmalloc((size_t)w * h * 4);
    if (!pixels)
        goto done;
    for (uint32_t y = 0; y < h; y++) {
        uint8_t *row = raw + y * stride + 1;
        unsigned filter = row[-1];
        if (filter > 4)
            goto done;
        for (size_t x = 0; x < stride - 1; x++) {
            int a = x >= channels ? row[x - channels] : 0, b = y ? (row - stride)[x] : 0,
                c = y && x >= channels ? (row - stride)[x - channels] : 0;
            row[x] += (uint8_t)(filter == 1   ? a
                                : filter == 2 ? b
                                : filter == 3 ? (a + b) / 2
                                : filter == 4 ? paeth(a, b, c)
                                              : 0);
        }
        for (uint32_t x = 0; x < w; x++) {
            uint8_t *p = row + x * channels;
            unsigned a = channels == 4 ? p[3] : 255;
            pixels[(size_t)y * w + x] =
                preserve_alpha
                    ? ((uint32_t)a << 24) | ((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8) | p[2]
                    : ((p[0] * a + 16 * (255 - a)) / 255 << 16) |
                          ((p[1] * a + 20 * (255 - a)) / 255 << 8) |
                          ((p[2] * a + 28 * (255 - a)) / 255);
        }
    }
    *image = (PngImage){w, h, pixels};
    pixels = 0;
    result = 0;
done:
    if (compressed)
        kfree(compressed);
    if (raw)
        kfree(raw);
    if (pixels)
        kfree(pixels);
    return result;
}

static int png_load_impl(const char *name, PngImage *image, int preserve_alpha) {
    FAT32File f;
    uint8_t *file;
    int result;
    if (!image || fat32_open(name, &f) || f.size < 33 || f.size > 8u * 1024 * 1024)
        return -1;
    file = kmalloc(f.size);
    if (!file)
        return -1;
    if (fat32_read(&f, file, f.size) != (int)f.size) {
        kfree(file);
        return -1;
    }
    result = png_decode_impl(file, f.size, image, preserve_alpha, 4194304);
    kfree(file);
    return result;
}

int png_load(const char *name, PngImage *image) { return png_load_impl(name, image, 0); }
int png_load_rgba(const char *name, PngImage *image) { return png_load_impl(name, image, 1); }
int png_decode(const uint8_t *data, size_t length, PngImage *image) {
    return png_decode_impl(data, length, image, 1, 1048576);
}
/* This conversion is boring until one byte is signed. Then it is a thriller. */
