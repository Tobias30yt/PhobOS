#ifndef PH_USERSPACE_H
#define PH_USERSPACE_H
int userspace_init(void);
int userspace_test(void);
int userspace_process(const char *arg, unsigned *pid, int *status);
#endif
