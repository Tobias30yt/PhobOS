#ifndef PH_SDK_ERRNO_H
#define PH_SDK_ERRNO_H
extern int ph_errno;
#define errno ph_errno
#define EINVAL 22
#define ERANGE 34
#define ENOMEM 12
#define ENOSYS 38
#define EAGAIN 11
#define EPERM 1
#define ENOENT 2
#define EINTR 4
#define EIO 5
#define ENXIO 6
#define EBADF 9
#define EACCES 13
#define EEXIST 17
#define ENOTDIR 20
#define EISDIR 21
#define EMFILE 24
#define ENOTTY 25
#define EFBIG 27
#define ENOSPC 28
#define ESPIPE 29
#define EROFS 30
#define EPIPE 32
#define EDOM 33
#define EILSEQ 84
#define EOVERFLOW 75
#define ETIMEDOUT 110
#define EALREADY 114
#define EINPROGRESS 115
#define EWOULDBLOCK EAGAIN
#define ESRCH 3
#define ECHILD 10
#define EBUSY 16
#define ENODEV 19
#define ECONNABORTED 103
#define ECONNRESET 104
#define ECONNREFUSED 111
#define ENOTSUP 95
#define ENOTEMPTY 39
#endif
/* The ring wraps at the end, not at the point where it feels convenient. */
