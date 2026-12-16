#ifndef THREE_SPACE_H
#define THREE_SPACE_H
#include "vectors.h"
#include "../math/ziran_vector3.h"

/* Value vectors keep intermediate coordinates off the managed heap. */
typedef ZxMathVec3 XYZ;

static XYZ xyz(double x, double y, double z) {
  return zx_vec3(x, y, z);
}

static XYZ coord(zx_value v) {
  return xyz(u_num(v, "x"), u_num(v, "y"), u_num(v, "z"));
}

static XYZ field3(zx_value v, const char *k) {
  return coord(u_get(v, k));
}

static XYZ plus3(XYZ a, XYZ b) {
  return zx_vec3_add(a, b);
}

static XYZ minus3(XYZ a, XYZ b) {
  return zx_vec3_sub(a, b);
}

static XYZ scale3(XYZ a, double t) {
  return zx_vec3_scale(a, t);
}

static double dot3(XYZ a, XYZ b) {
  return zx_vec3_dot(a, b);
}

static double len3(XYZ a) {
  return zx_vec3_length(a);
}

static XYZ unit3(XYZ a) {
  return zx_vec3_unit(a);
}

static XYZ cross3(XYZ a, XYZ b) {
  return zx_vec3_cross(a, b);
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
