#ifndef PHOBOS_FFMPEG_PROBE_CONFIG_H
#define PHOBOS_FFMPEG_PROBE_CONFIG_H
/* Target choices for the six-unit libavutil probe ONLY. This is not a full
 * FFmpeg configure result, codec selection, or runnable ffmpeg build. */
#define ARCH_X86 1
#define ARCH_X86_64 1
#define ARCH_X86_32 0
#define HAVE_BIGENDIAN 0
#define HAVE_FAST_64BIT 1
#define HAVE_FAST_UNALIGNED 1
#define HAVE_FAST_CLZ 1
#define HAVE_INLINE_ASM 0
#define HAVE_PTHREADS 0
#define HAVE_W32THREADS 0
#define HAVE_OS2THREADS 0
#define CONFIG_SMALL 1
#define CONFIG_HARDCODED_TABLES 0
#endif
