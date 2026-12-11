#ifndef PHOBOS_UNISTD_H
#define PHOBOS_UNISTD_H

#include <stddef.h>
#include <sys/types.h>

#define STDIN_FILENO 0
#define STDOUT_FILENO 1
#define STDERR_FILENO 2

#define F_OK 0
#define X_OK 1
#define W_OK 2
#define R_OK 4

#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2

ssize_t read(int fd, void *buf, size_t count);
ssize_t write(int fd, const void *buf, size_t count);

int close(int fd);
off_t lseek(int fd, off_t offset, int whence);

int isatty(int fd);
int access(const char *path, int mode);

char *getcwd(char *buf, size_t size);
int chdir(const char *path);

pid_t getpid(void);
pid_t getppid(void);

uid_t getuid(void);
uid_t geteuid(void);
gid_t getgid(void);
gid_t getegid(void);

unsigned int sleep(unsigned int seconds);
int pause(void);

int unlink(const char *path);
int rmdir(const char *path);

int dup(int fd);
int dup2(int oldfd, int newfd);
int pipe(int pipefd[2]);

_Noreturn void _exit(int status);

extern char **environ;

#endif
/* The bootloader takes the scenic route through real mode first. */
