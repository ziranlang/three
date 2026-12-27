#ifndef THREE_QUATERNION_BLEND_H
#define THREE_QUATERNION_BLEND_H
#include "core.h"

/* Blend orientations along the shortest arc. Source and destination may alias. */
static void blend_quaternion(zx_value out, int base, zx_value a, int ai, zx_value b,
                             int bi, double t) {
  double l[4], r[4], dot = 0;
  for (int j = 0; j < 4; j++) {
    l[j] = u_at_number(a, ai + j);
    r[j] = u_at_number(b, bi + j);
    dot += l[j] * r[j];
  }
  /* Preserve the original sign at the boundaries, including antipodes. */
  if (t == 0 || t == 1 ||
      (l[0] == r[0] && l[1] == r[1] && l[2] == r[2] && l[3] == r[3])) {
    for (int j = 0; j < 4; j++) {
      zxv_set(out, zxv_number(base + j), zxv_number(t == 1 ? r[j] : l[j]));
    }
    return;
  }
  double w0 = 1 - t, w1 = t;
  if (fabs(dot) < 1 - 1e-15) {
    double theta = acos(fabs(dot));
    w0 = sin(w0 * theta) / sin(theta);
    w1 = sin(w1 * theta) / sin(theta);
  }
  if (dot < 0) {
    w1 = -w1;
  }
  double norm = 0;
  for (int j = 0; j < 4; j++) {
    l[j] = l[j] * w0 + r[j] * w1;
    norm += l[j] * l[j];
  }
  norm = sqrt(norm);
  for (int j = 0; j < 4; j++) {
    zxv_set(out, zxv_number(base + j), zxv_number(norm ? l[j] / norm : l[j]));
  }
}

#endif
