#include <errno.h>
#include <signal.h>
#include <unistd.h>

/* Synchronous single-thread signals only; no IRQ or process signal delivery. */
static void (*handlers[NSIG])(int);
void (*signal(int sig, void (*handler)(int)))(int) {
    if (sig <= 0 || sig >= NSIG || sig == 9 || sig == 19 || handler == SIG_ERR) {
        errno = EINVAL;
        return SIG_ERR;
    }
    void (*old)(int) = handlers[sig];
    handlers[sig] = handler;
    return old;
}
int raise(int sig) {
    if (sig <= 0 || sig >= NSIG) {
        errno = EINVAL;
        return -1;
    }
    void (*handler)(int) = handlers[sig];
    if (handler == SIG_IGN)
        return 0;
    if (handler) {
        handler(sig);
        return 0;
    }
    if (sig == SIGCHLD)
        return 0;
    /* Only the C signals have implemented default dispositions. */
    if (sig == SIGABRT || sig == SIGINT || sig == SIGILL || sig == SIGFPE || sig == SIGSEGV ||
        sig == SIGTERM || sig == SIGHUP || sig == SIGQUIT || sig == SIGPIPE || sig == SIGALRM)
        _exit(128 + sig);
    errno = ENOSYS;
    return -1;
}
/* The floating-point state gets its own save area. Yes, even here. */
