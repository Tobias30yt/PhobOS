#include <errno.h>
#include <math.h>
#include <stdint.h>
typedef union {
    double d;
    uint64_t u;
} fpbits;

double copysign(double x, double y) {
    fpbits a = {.d = x}, b = {.d = y};
    a.u = (a.u & UINT64_C(0x7fffffffffffffff)) | (b.u & (UINT64_C(1) << 63));
    return a.d;
}
double frexp(double x, int *exponent) {
    fpbits b = {.d = x};
    int e = (int)((b.u >> 52) & 2047), adjust = 0;
    *exponent = 0;
    if (e == 2047 || x == 0)
        return x;
    if (!e) {
        b.d = x * 0x1p54;
        e = (int)((b.u >> 52) & 2047);
        adjust = -54;
    }
    *exponent = e - 1022 + adjust;
    b.u = (b.u & UINT64_C(0x800fffffffffffff)) | (UINT64_C(1022) << 52);
    return b.d;
}
double ldexp(double x, int exponent) {
    if (!isfinite(x) || x == 0)
        return x;
    /* Chunk scaling avoids integer overflow for INT_MIN/MAX exponents. */
    if (exponent > 1023) {
        x *= 0x1p1023;
        exponent -= 1023;
        if (exponent > 1023) {
            x *= 0x1p1023;
            exponent -= 1023;
        }
        if (exponent > 1023)
            exponent = 1023;
    } else if (exponent < -1022) {
        /* Leave the last rounding into the subnormal range to the final multiply. */
        x *= 0x1p-969;
        exponent += 969;
        if (exponent < -1022) {
            x *= 0x1p-969;
            exponent += 969;
        }
        if (exponent < -1022)
            exponent = -1022;
    }
    fpbits scale = {.u = (uint64_t)(exponent + 1023) << 52};
    double result = x * scale.d;
    if (!isfinite(result) || result == 0)
        errno = ERANGE;
    return result;
}
double modf(double x, double *integer) {
    *integer = trunc(x);
    if (isnan(x))
        return x;
    if (isinf(x) || x == *integer)
        return copysign(0, x);
    return x - *integer;
}
double log(double x) {
    if (isnan(x))
        return x;
    if (x == 0) {
        errno = ERANGE;
        return -HUGE_VAL;
    }
    if (x < 0) {
        errno = EDOM;
        return NAN;
    }
    if (isinf(x))
        return x;
    int exponent;
    double m = frexp(x, &exponent);
    if (m < 0.70710678118654752440) {
        m *= 2;
        exponent--;
    }
    double z = (m - 1) / (m + 1), z2 = z * z, term = z, sum = z;
    for (int k = 3; k <= 25; k += 2) {
        term *= z2;
        sum += term / k;
    }
    return exponent * 0.69314718055994530942 + 2 * sum;
}
double round(double x) {
    if (!isfinite(x) || fabs(x) >= 0x1p52)
        return x;
    double t = trunc(x), f = x - t;
    return copysign(fabs(t) + (fabs(f) >= 0.5), x);
}
