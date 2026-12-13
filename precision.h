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

#endif
