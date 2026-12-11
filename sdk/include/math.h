#ifndef PH_SDK_MATH_H
#define PH_SDK_MATH_H
typedef double double_t;
typedef float float_t;
#define HUGE_VAL (__builtin_huge_val())
#define INFINITY (__builtin_inff())
#define NAN (__builtin_nanf(""))
#define isfinite(x) __builtin_isfinite(x)
#define isinf(x) __builtin_isinf(x)
#define isnan(x) __builtin_isnan(x)
#define signbit(x) __builtin_signbit(x)
double frexp(double, int *);
double ldexp(double, int);
double modf(double, double *);
double log(double);
double copysign(double, double);
double round(double);
double fmod(double, double);
double pow(double, double);
double hypot(double, double);
double atan2(double, double);
double atan(double);
double exp(double);
double sin(double);
double cos(double);
double scalbn(double, int);
double sqrt(double);
double fabs(double);
double floor(double);
float floorf(float);
double ceil(double);
double trunc(double);
#endif
