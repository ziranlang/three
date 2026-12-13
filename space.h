#ifndef THREE_SPACE_H
#define THREE_SPACE_H
#include "vectors.h"

/* Value vectors keep intermediate coordinates off the managed heap. */
typedef struct {
  double x, y, z;
} XYZ;

static XYZ xyz(double x, double y, double z) {
  XYZ a = {x, y, z};
  return a;
}

static XYZ coord(zx_value v) {
  return xyz(u_num(v, "x"), u_num(v, "y"), u_num(v, "z"));
}

static XYZ field3(zx_value v, const char *k) {
  return coord(u_get(v, k));
}

static XYZ plus3(XYZ a, XYZ b) {
  return xyz(a.x + b.x, a.y + b.y, a.z + b.z);
}

static XYZ minus3(XYZ a, XYZ b) {
  return xyz(a.x - b.x, a.y - b.y, a.z - b.z);
}

static XYZ scale3(XYZ a, double t) {
  return xyz(a.x * t, a.y * t, a.z * t);
}

static double dot3(XYZ a, XYZ b) {
  return a.x * b.x + a.y * b.y + a.z * b.z;
}

static double len3(XYZ a) {
  return sqrt(dot3(a, a));
}

static XYZ unit3(XYZ a) {
  double d = len3(a);
  return d ? scale3(a, 1 / d) : a;
}

static XYZ cross3(XYZ a, XYZ b) {
  return xyz(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
}

static zx_value put3(zx_value target, XYZ a) {
  u_number(target, "x", a.x);
  u_number(target, "y", a.y);
  if (!zxv_truth(u_get(target, "isVector2"))) {
    u_number(target, "z", a.z);
  }
  return target;
}

static double limit3(double x, double low, double high) {
  return fmax(low, fmin(high, x));
}
#endif
