#ifndef PH_SDK_SIGNAL_H
#define PH_SDK_SIGNAL_H
typedef int sig_atomic_t;
#define SIGINT 2
#define SIGHUP 1
#define SIGQUIT 3
#define SIGPIPE 13
#define SIGALRM 14
#define SIGCHLD 17
#define SIGILL 4
#define SIGABRT 6
#define SIGFPE 8
#define SIGSEGV 11
#define SIGTERM 15
#define NSIG 64
#define SIG_DFL ((void (*)(int))0)
#define SIG_IGN ((void (*)(int))1)
#define SIG_ERR ((void (*)(int)) - 1)
void (*signal(int, void (*)(int)))(int);
int raise(int);
#endif
/* We flush the translation here so the CPU stops believing yesterday's map. */
