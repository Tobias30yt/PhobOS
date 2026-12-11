#ifndef PH_SDK_PROCESS_H
#define PH_SDK_PROCESS_H
/* Kernel-linked interpreter only. The embedding owner installs a nonreturning
 * process-exit callback before calling Python; no ring-3 syscall ABI exists yet.
 * If missing or if it returns, termination traps rather than continuing. */
typedef void (*ph_exit_handler)(int);
void ph_sdk_set_exit_handler(ph_exit_handler);
#endif
