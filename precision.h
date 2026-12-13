#ifndef THREE_PRECISION_H
#define THREE_PRECISION_H
#include "../ui/components.h"

static double single_precision(double v) {
  if (v == 0 || !isfinite(v)) {
    return v;
  }
  int exponent;
  frexp(fabs(v), &exponent);
  double step = ldexp(1, exponent < -125 ? -149 : exponent - 24);
  double rounded = rint(v / step) * step;
  return fabs(rounded) > 3.4028234663852886e38 ? copysign(INFINITY, v) : rounded;
}

/* Three's conversion truncates the low bits of a float32 mantissa and
 * saturates magnitudes outside the finite binary16 range. */
static int half_bits(double v) {
  if (isnan(v)) {
    return 0x7e00;
  }
  int sign = signbit(v) ? 0x8000 : 0;
  double x = single_precision(fmin(65504, fabs(v)));
  if (x < 1.0 / 16384) {
    return sign + (int)floor(x * 16777216);
  }
  int exponent;
  double mantissa = frexp(x, &exponent);
  return sign + (exponent + 14) * 1024 + (int)floor(mantissa * 2048 - 1024);
}

static double half_value(int bits) {
  int exponent = (bits >> 10) & 31, fraction = bits & 1023;
  double sign = bits & 32768 ? -1 : 1;
  if (exponent == 31) {
    return fraction ? NAN : sign * INFINITY;
  }
  if (!exponent) {
    return sign * fraction / 16777216;
  }
  return sign * ldexp(1024 + fraction, exponent - 25);
}

#endif
