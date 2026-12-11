#include "fat32.h"
#include "ph_posix.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/times.h>
#include <unistd.h>
#include <utime.h>

struct PH_DIR {
    struct dirent *entries;
    size_t count;
    size_t capacity;
    size_t next;
    int allocation_failed;
};

static DIR *collecting_directory;

static void collect_directory_entry(const FAT32DirEntry *source) {
    DIR *dir = collecting_directory;
    if (dir->allocation_failed)
        return;
    if (dir->count == dir->capacity) {
        size_t capacity = dir->capacity ? dir->capacity * 2 : 8;
        if (capacity < dir->capacity || capacity > SIZE_MAX / sizeof(*dir->entries)) {
            dir->allocation_failed = 1;
            return;
        }
        struct dirent *entries = realloc(dir->entries, capacity * sizeof(*entries));
        if (!entries) {
            dir->allocation_failed = 1;
            return;
        }
        dir->entries = entries;
        dir->capacity = capacity;
    }

    struct dirent *entry = &dir->entries[dir->count++];
    memset(entry, 0, sizeof(*entry));
    entry->d_ino = source->first_cluster;
    entry->d_type = (source->attributes & FAT32_ATTR_DIRECTORY) ? DT_DIR : DT_REG;
    size_t i = 0;
    while (i < sizeof(entry->d_name) - 1 && source->name[i]) {
        entry->d_name[i] = source->name[i];
        i++;
    }
}

DIR *opendir(const char *path) {
    struct stat status;
    if (!path || !*path) {
        errno = EINVAL;
        return 0;
    }
    if (stat(path, &status))
        return 0;
    if (!S_ISDIR(status.st_mode)) {
        errno = ENOTDIR;
        return 0;
    }

    DIR *dir = calloc(1, sizeof(*dir));
    if (!dir) {
        errno = ENOMEM;
        return 0;
    }
    collecting_directory = dir;
    int result = fat32_list_path(path, collect_directory_entry);
    collecting_directory = 0;
    if (result || dir->allocation_failed) {
        int error = dir->allocation_failed ? ENOMEM : EIO;
        free(dir->entries);
        free(dir);
        errno = error;
        return 0;
    }
    return dir;
}

struct dirent *readdir(DIR *dir) {
    if (!dir) {
        errno = EINVAL;
        return 0;
    }
    if (dir->next == dir->count)
        return 0;
    return &dir->entries[dir->next++];
}

int closedir(DIR *dir) {
    if (!dir) {
        errno = EINVAL;
        return -1;
    }
    free(dir->entries);
    free(dir);
    return 0;
}

void rewinddir(DIR *dir) {
    if (!dir) {
        errno = EINVAL;
        return;
    }
    dir->next = 0;
}

int pause(void) {
    for (;;)
        ph_sleep_ms(1000);
}
pid_t getpid(void) { return 1; } /* Single kernel-hosted interpreter process. */
pid_t getppid(void) { return 0; }

/* Kernel adapters are intentionally separate from the ELF user syscall ABI. */
ssize_t read(int fd, void *p, size_t n) { return ph_read(fd, p, n); }
ssize_t write(int fd, const void *p, size_t n) { return ph_write(fd, p, n); }
int close(int fd) { return ph_close(fd); }
off_t lseek(int fd, off_t off, int whence) { return ph_lseek(fd, off, whence); }
int isatty(int fd) { return ph_isatty(fd); }
char *getcwd(char *p, size_t n) { return ph_getcwd(p, n); }
int mkdir(const char *path, mode_t mode) {
    (void)mode;
    if (!path || !*path) {
        errno = EINVAL;
        return -1;
    }
    return ph_mkdir(path);
}
int lstat(const char *path, struct stat *out) { return stat(path, out); }
int unlink(const char *path) {
    (void)path;
    errno = ENOSYS;
    return -1;
}
int rmdir(const char *path) {
    (void)path;
    errno = ENOSYS;
    return -1;
}
int dup2(int oldfd, int newfd) {
    struct stat status;
    if (fstat(oldfd, &status))
        return -1;
    if (newfd < 0 || newfd >= 19) {
        errno = EBADF;
        return -1;
    }
    if (oldfd == newfd)
        return newfd;
    errno = ENOSYS;
    return -1;
}
int rename(const char *old_path, const char *new_path) {
    (void)old_path;
    (void)new_path;
    errno = ENOSYS;
    return -1;
}
int utime(const char *path, const struct utimbuf *times) {
    (void)path;
    (void)times;
    errno = ENOSYS;
    return -1;
}
clock_t times(struct tms *buffer) {
    (void)buffer;
    errno = ENOSYS;
    return (clock_t)-1;
}
static int fd_flags[19];
int open(const char *path, int flags, ...) {
    /* FAT32 has no symlinks, so O_NOFOLLOW is satisfied by every file. */
    if (flags & ~(O_CLOEXEC | O_NOFOLLOW)) {
        errno = EROFS;
        return -1;
    }
    int fd = ph_open(path, PH_O_RDONLY);
    if (fd >= 0)
        fd_flags[fd] = (flags & O_CLOEXEC) ? FD_CLOEXEC : 0;
    return fd;
}
int stat(const char *path, struct stat *out) {
    ph_stat_t st;
    if (!out) {
        errno = EINVAL;
        return -1;
    }
    if (ph_stat(path, &st))
        return -1;
    memset(out, 0, sizeof *out);
    out->st_mode = st.mode;
    out->st_size = (off_t)st.size;
    out->st_nlink = 1;
    return 0;
}
int fstat(int fd, struct stat *out) {
    uint64_t size = 0;
    if (!out) {
        errno = EINVAL;
        return -1;
    }
    if (fd != 1 && fd != 2 && ph_fd_size(fd, &size))
        return -1;
    memset(out, 0, sizeof *out);
    out->st_mode = (fd == 1 || fd == 2) ? S_IFCHR | 0222 : S_IFREG | 0444;
    out->st_size = (off_t)size;
    out->st_nlink = 1;
    return 0;
}
int fcntl(int fd, int cmd, ...) {
    struct stat st;
    if (fstat(fd, &st))
        return -1;
    if (cmd == F_GETFD)
        return fd_flags[fd];
    if (cmd == F_GETFL)
        return (fd == 1 || fd == 2) ? O_WRONLY : O_RDONLY;
    va_list ap;
    va_start(ap, cmd);
    if (cmd == F_SETFD) {
        int flags = va_arg(ap, int);
        va_end(ap);
        if (flags & ~FD_CLOEXEC) {
            errno = EINVAL;
            return -1;
        }
        fd_flags[fd] = flags;
        return 0;
    }
    va_end(ap);
    errno = ENOSYS;
    return -1;
}
int access(const char *path, int mode) {
    struct stat st;
    if (mode & ~(R_OK | W_OK | X_OK)) {
        errno = EINVAL;
        return -1;
    }
    if (stat(path, &st))
        return -1;
    if ((mode & W_OK) || ((mode & X_OK) && !S_ISDIR(st.st_mode))) {
        errno = EACCES;
        return -1;
    }
    return 0;
}
int chdir(const char *path) {
    if (path && !strcmp(path, "/"))
        return 0;
    errno = ENOSYS;
    return -1;
}
/* This interrupt stub saves state because handlers are guests, not roommates. */
