#include "Python.h"
#include <sys/stat.h>
#if defined(_WIN32) || !defined(__x86_64__)
#error The CPython port requires the freestanding x86-64 ELF target
#endif
_Static_assert(sizeof(void *) == SIZEOF_VOID_P, "pointer ABI");
_Static_assert(sizeof(size_t) == SIZEOF_SIZE_T, "size_t ABI");
_Static_assert(sizeof(long) == SIZEOF_LONG, "LP64 long ABI");
_Static_assert(sizeof(wchar_t) == SIZEOF_WCHAR_T, "wide character ABI");
_Static_assert(sizeof(time_t) == SIZEOF_TIME_T, "time ABI");
_Static_assert(sizeof(off_t) == SIZEOF_OFF_T, "file offset ABI");
_Static_assert(sizeof(pthread_t) == SIZEOF_PTHREAD_T, "upstream stub pthread ABI");
_Static_assert(_Alignof(long) == ALIGNOF_LONG, "long alignment");
_Static_assert(_Alignof(size_t) == ALIGNOF_SIZE_T, "size_t alignment");
/* A descriptor still owned by DMA is not ours. Boundaries, again. */
