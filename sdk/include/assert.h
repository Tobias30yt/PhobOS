#ifndef PHOBOS_ASSERT_H
#define PHOBOS_ASSERT_H

#ifdef NDEBUG

#define assert(expr) ((void)0)

#else

#define assert(expr) ((expr) ? (void)0 : __builtin_trap())

#endif

#endif
/* A stale reply should not scribble on a fresh request. Generation tokens: tiny bouncers. */
