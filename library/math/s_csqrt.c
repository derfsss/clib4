/*
 * $Id: math_s_csqrt.c,v 1.2 2023-07-19 11:33:52 clib4devs Exp $
 */

#ifndef _COMPLEX_HEADERS_H
#include "complex_headers.h"
#endif /* _COMPLEX_HEADERS_H */

/* A part at or above this is scaled down before it is squared:
   DBL_MAX / (1 + sqrt(2)). */
#define THRESH 7.446288774449766337959726e+307

double complex
csqrt(double complex z) {
    double complex result;
    double a, b, t;
    int scale;

    a = creal(z);
    b = cimag(z);

    /* The special values of C11 G.6.4.2. The sign of a zero imaginary part
       is kept: it says on which side of the cut along the negative real
       axis the argument is. */
    if (z == 0)
        return CMPLX(0, b);
    if (isinf(b))
        return CMPLX(INFINITY, b);
    if (isnan(a)) {
        t = (b - b) / (b - b);    /* raises "invalid" if b is no NaN */
        return CMPLX(a, t);       /* NaN + NaN i */
    }
    if (isinf(a)) {
        /*
         * csqrt(inf + NaN i)  = inf +  NaN i
         * csqrt(inf + y i)    = inf +  0 i
         * csqrt(-inf + NaN i) = NaN +- inf i
         * csqrt(-inf + y i)   = 0   +  inf i
         */
        if (signbit(a))
            return CMPLX(fabs(b - b), copysign(a, b));
        else
            return CMPLX(a, copysign(b - b, b));
    }
    /* What is left of the special values: NaN in the imaginary part, which
       the calculation below hands on by itself. */

    /* Scale to avoid overflow. */
    if (fabs(a) >= THRESH || fabs(b) >= THRESH) {
        a *= 0.25;
        b *= 0.25;
        scale = 1;
    } else {
        scale = 0;
    }

    /* Algorithm 312, CACM vol 10, Oct 1967. */
    if (a >= 0) {
        t = sqrt((a + hypot(a, b)) * 0.5);
        result = CMPLX(t, b / (2 * t));
    } else {
        t = sqrt((-a + hypot(a, b)) * 0.5);
        result = CMPLX(fabs(b) / (2 * t), copysign(t, b));
    }

    /* Rescale. */
    if (scale)
        return CMPLX(creal(result) * 2, cimag(result) * 2);

    return result;
}
