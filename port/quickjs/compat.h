/* Additional libc declarations for the freestanding QuickJS port. */
#include <stddef.h>
#include <sys/time.h>
#define alloca(n) __builtin_alloca(n)
int gettimeofday(struct timeval *, void *);
void qsort(void *, size_t, size_t, int (*)(const void *, const void *));
double strtod(const char *, char **);
double acos(double), asin(double), tan(double), sinh(double), cosh(double), tanh(double);
double acosh(double), asinh(double), atanh(double), expm1(double), log1p(double);
double log2(double), log10(double), cbrt(double), nearbyint(double);
int abs(int);
long lrint(double);
double fmin(double, double), fmax(double, double);
