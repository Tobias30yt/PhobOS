#include <errno.h>
#include <string.h>

char *strcpy(char *d, const char *s) {
    char *start = d;
    while ((*d++ = *s++)) {
    }
    return start;
}
char *strncpy(char *d, const char *s, size_t n) {
    size_t i = 0;
    while (i < n && s[i]) {
        d[i] = s[i];
        i++;
    }
    while (i < n)
        d[i++] = 0;
    return d;
}
char *strcat(char *d, const char *s) {
    strcpy(d + strlen(d), s);
    return d;
}
char *strstr(const char *s, const char *needle) {
    size_t n = strlen(needle);
    if (!n)
        return (char *)s;
    for (; *s; s++)
        if (!strncmp(s, needle, n))
            return (char *)s;
    return NULL;
}
size_t strspn(const char *s, const char *accept) {
    size_t n = 0;
    while (s[n] && strchr(accept, s[n]))
        n++;
    return n;
}
size_t strcspn(const char *s, const char *reject) {
    size_t n = 0;
    while (s[n] && !strchr(reject, s[n]))
        n++;
    return n;
}
char *strpbrk(const char *s, const char *accept) {
    s += strcspn(s, accept);
    return *s ? (char *)s : NULL;
}
char *strerror(int e) {
    switch (e) {
    case 0:
        return "Success";
    case EPERM:
        return "Operation not permitted";
    case ENOENT:
        return "No such file or directory";
    case EINTR:
        return "Interrupted operation";
    case EIO:
        return "Input/output error";
    case EBADF:
        return "Bad file descriptor";
    case ENOMEM:
        return "Out of memory";
    case EACCES:
        return "Permission denied";
    case EEXIST:
        return "File exists";
    case ENOTDIR:
        return "Not a directory";
    case EISDIR:
        return "Is a directory";
    case EINVAL:
        return "Invalid argument";
    case EMFILE:
        return "Too many open files";
    case ENOTTY:
        return "Not a terminal";
    case EFBIG:
        return "File too large";
    case ESPIPE:
        return "Illegal seek";
    case EROFS:
        return "Read-only filesystem";
    case EDOM:
        return "Numerical argument out of domain";
    case ERANGE:
        return "Numerical result out of range";
    case ENOSYS:
        return "Function not implemented";
    case EILSEQ:
        return "Invalid character sequence";
    case EOVERFLOW:
        return "Value too large";
    case EAGAIN:
        return "Resource temporarily unavailable";
    case ETIMEDOUT:
        return "Operation timed out";
    default:
        return "Unknown error";
    }
}
