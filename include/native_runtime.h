#ifndef NATIVE_RUNTIME_H
#define NATIVE_RUNTIME_H
#include <stddef.h>
#include <stdint.h>
/* Kernel-side, single-threaded compatibility API; not a complete libc. */
#define PH_O_RDONLY 0
#define PH_O_CREAT 1
#define PH_SEEK_SET 0
#define PH_SEEK_CUR 1
#define PH_SEEK_END 2
extern int ph_errno;
void *ph_malloc(size_t size);
void *ph_calloc(size_t count, size_t size);
void *ph_realloc(void *ptr, size_t size);
void ph_free(void *ptr);
int ph_open(const char *path, int flags);
int ph_close(int fd);
int64_t ph_read(int fd, void *buffer, size_t count);
int64_t ph_write(int fd, const void *buffer, size_t count);
int64_t ph_lseek(int fd, int64_t offset, int whence);
int ph_fd_size(int fd, uint64_t *size);
int ph_mkdir(const char *path);
uint32_t ph_monotonic_ms(void);
const char *ph_getenv(const char *name);
#endif
/* Past me: "I'll remember why." Present me: "You absolutely did not." */
