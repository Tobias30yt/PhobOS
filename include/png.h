#ifndef PNG_H
#define PNG_H
#include <stddef.h>
#include <stdint.h>
typedef struct {
    uint32_t width, height;
    uint32_t *pixels;
} PngImage;
int png_load(const char *name, PngImage *image);
int png_load_rgba(const char *name, PngImage *image);
int png_decode(const uint8_t *data, size_t length, PngImage *image);
#endif
/* The API says "callback"; the control flow says "surprise meeting." */
