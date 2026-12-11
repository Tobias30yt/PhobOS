#include "fat32.h"
#include "ph_libc.h"
#include "runtime.h"
#include "timer.h"
#define LIMIT (8u * 1024u * 1024u)
struct PH_FILE {
    int fd, eof, error, writing, pushed, pushback;
    size_t pos, size, cap;
    char path[256];
    unsigned char *data;
};
int ph_strcmp(const char *a, const char *b) {
    while (*a && *a == *b) {
        a++;
        b++;
    }
    return (unsigned char)*a - (unsigned char)*b;
}
int ph_isdigit(int c) { return c >= '0' && c <= '9'; }
int ph_isalpha(int c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
int ph_isspace(int c) { return c == ' ' || (c >= 9 && c <= 13); }
int ph_tolower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
double ph_sqrt(double x) {
    double r;
    __asm__("sqrtsd %1,%0" : "=x"(r) : "x"(x));
    return r;
}
void ph_sleep_ms(uint32_t ms) { timer_sleep(ms); }
PH_FILE *ph_fopen(const char *path, const char *mode) {
    if (!path || !mode || strlen(path) >= 256) {
        ph_errno = 22;
        return 0;
    }
    int w = !ph_strcmp(mode, "wx") || !ph_strcmp(mode, "wbx");
    if (!w && ph_strcmp(mode, "r") && ph_strcmp(mode, "rb")) {
        ph_errno = 22;
        return 0;
    }
    PH_FILE *f = ph_calloc(1, sizeof *f);
    if (!f)
        return 0;
    f->writing = w;
    f->fd = -1;
    if (w) {
        FAT32File old;
        if (!fat32_open(path, &old)) {
            ph_errno = 17;
            ph_free(f);
            return 0;
        }
        memcpy(f->path, path, strlen(path) + 1);
    } else {
        f->fd = ph_open(path, PH_O_RDONLY);
        if (f->fd < 0) {
            ph_free(f);
            return 0;
        }
    }
    return f;
}
PH_FILE *ph_fdopen(int fd, const char *mode) {
    uint64_t size;
    if (!mode || (ph_strcmp(mode, "r") && ph_strcmp(mode, "rb"))) {
        ph_errno = 22;
        return 0;
    }
    if (ph_fd_size(fd, &size))
        return 0;
    PH_FILE *f = ph_calloc(1, sizeof *f);
    if (f)
        f->fd = fd;
    return f;
}
int ph_fclose(PH_FILE *f) {
    if (!f) {
        ph_errno = 22;
        return -1;
    }
    int r;
    if (f->writing) {
        r = f->error ? -1 : fat32_create_file(f->path, f->data, (uint32_t)f->size);
        if (r)
            ph_errno = 5;
        ph_free(f->data);
    } else
        r = ph_close(f->fd);
    ph_free(f);
    return r;
}
size_t ph_fread(void *p, size_t s, size_t n, PH_FILE *f) {
    if (!s || !n)
        return 0;
    if (!f || f->writing || !p || n > SIZE_MAX / s) {
        ph_errno = 22;
        if (f)
            f->error = 1;
        return 0;
    }
    size_t done = 0, total = s * n;
    if (f->pushed) {
        ((unsigned char *)p)[done++] = (unsigned char)f->pushback;
        f->pushed = 0;
    }
    if (done < total) {
        int64_t r = ph_read(f->fd, (unsigned char *)p + done, total - done);
        if (r < 0) {
            f->error = 1;
            return done / s;
        }
        if ((uint64_t)r < total - done)
            f->eof = 1;
        done += (size_t)r;
    }
    return done / s;
}
size_t ph_fwrite(const void *p, size_t s, size_t n, PH_FILE *f) {
    if (!s || !n)
        return 0;
    if (!f || !f->writing || !p || n > LIMIT / s || s * n > LIMIT - f->pos) {
        ph_errno = 22;
        if (f)
            f->error = 1;
        return 0;
    }
    size_t end = f->pos + s * n;
    if (end > f->cap) {
        size_t cap = f->cap ? f->cap : 256;
        while (cap < end)
            cap *= 2;
        void *b = ph_realloc(f->data, cap);
        if (!b) {
            f->error = 1;
            return 0;
        }
        f->data = b;
        f->cap = cap;
    }
    memcpy(f->data + f->pos, p, s * n);
    f->pos = end;
    if (end > f->size)
        f->size = end;
    return n;
}
int ph_fseek(PH_FILE *f, int64_t off, int whence) {
    if (!f) {
        ph_errno = 22;
        return -1;
    }
    if (!f->writing) {
        if (whence == PH_SEEK_CUR && f->pushed) {
            if (off == INT64_MIN) {
                ph_errno = 22;
                return -1;
            }
            off--;
        }
        if (ph_lseek(f->fd, off, whence) < 0)
            return -1;
    } else {
        int64_t base = whence == 0   ? 0
                       : whence == 1 ? (int64_t)f->pos
                       : whence == 2 ? (int64_t)f->size
                                     : -1;
        if (base < 0 || off < -base || off > (int64_t)f->size - base) {
            ph_errno = 22;
            return -1;
        }
        f->pos = base + off;
    }
    f->eof = 0;
    f->pushed = 0;
    return 0;
}
int64_t ph_ftell(PH_FILE *f) {
    if (!f) {
        ph_errno = 22;
        return -1;
    }
    if (f->writing)
        return (int64_t)f->pos;
    int64_t p = ph_lseek(f->fd, 0, PH_SEEK_CUR);
    return p < 0 ? p : p - f->pushed;
}
int ph_feof(PH_FILE *f) { return f ? f->eof : 0; }
int ph_ferror(PH_FILE *f) { return f ? f->error : 1; }
int ph_fileno(PH_FILE *f) {
    if (!f || f->writing) {
        ph_errno = 9;
        return -1;
    }
    return f->fd;
}
int ph_ungetc(int c, PH_FILE *f) {
    if (c == -1)
        return -1;
    if (!f || f->writing || f->pushed) {
        ph_errno = 22;
        return -1;
    }
    f->pushback = (unsigned char)c;
    f->pushed = 1;
    f->eof = 0;
    return f->pushback;
}
void ph_clearerr(PH_FILE *f) {
    if (f) {
        f->eof = 0;
        f->error = 0;
    }
}
