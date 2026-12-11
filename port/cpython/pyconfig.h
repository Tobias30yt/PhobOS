#ifndef PHOBOS_PYCONFIG_H
#define PHOBOS_PYCONFIG_H
/* Explicit LP64 configuration for the single-thread, kernel-linked port. */
#define SIZEOF_VOID_P 8
#define SIZEOF_SIZE_T 8
#define SIZEOF_LONG 8
#define SIZEOF_LONG_LONG 8
#define SIZEOF_INT 4
#define SIZEOF_SHORT 2
#define SIZEOF_DOUBLE 8
#define SIZEOF_FLOAT 4
#define SIZEOF_WCHAR_T 4
#define HAVE_STDINT_H 1
#define HAVE_INTTYPES_H 1
#define HAVE_STDDEF_H 1
#define HAVE_LONG_LONG 1
/* Use CPython's upstream single-thread backend until PhobOS has pthreads.
 * ELF compiler TLS is initialized by kernel/runtime/tls.c. */
#define HAVE_PTHREAD_STUBS 1
#define WITH_PYMALLOC 1
#define SIZEOF_PTHREAD_T 4
/* Upstream pthread_stubs.h expects clockid_t and timespec in scope. */
#include <time.h>
#define HAVE_WCHAR_H 1
#define HAVE_UNISTD_H 1
#define HAVE_SYS_TYPES_H 1
#define HAVE_SYS_STAT_H 1
#define HAVE_SIGNAL_H 1
#define HAVE_CLOCK_T 1
#define HAVE_CLOCK_GETTIME 1
#define HAVE_CLOCK 1
#define HAVE_FCNTL_H 1
#define ALIGNOF_SIZE_T 8
#define ALIGNOF_LONG 8
#define HAVE_SYS_TIME_H 1
#define HAVE_SYS_TIMES_H 1
#define HAVE_DIRENT_H 1
#define HAVE_LANGINFO_H 1
#define HAVE_UTIME_H 1
#define HAVE_NANOSLEEP 1
#define HAVE_GETRANDOM 1
#define HAVE_SYS_RANDOM_H 1
#define SIZEOF_TIME_T 8
#define SIZEOF_OFF_T 8
#define DOUBLE_IS_LITTLE_ENDIAN_IEEE754 1
#define PY_FORMAT_SIZE_T "z"
#define _PYTHONFRAMEWORK ""
#endif
