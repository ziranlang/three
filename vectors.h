#ifndef THREE_VECTORS_H
#define THREE_VECTORS_H
#include "../ui/components.h"

/* The same mutable coordinates back scene transforms, curve samples and math. */
static zx_value vector(int n, double x, double y, double z, double w);

enum {
  V_SET,
  V_SCALAR,
  V_COPY,
  V_CLONE,
  V_ADD,
  V_SUB,
  V_MUL,
  V_DIV,
  V_DOT,
  V_NORM,
  V_NORM2,
  V_UNIT,
  V_DIST,
  V_DIST2,
  V_LERP,
  V_ARRAY,
  V_FROM,
  V_EQUALS,
  V_CROSS,
  V_MATRIX
};

static zx_value vector_op(zx_value bindings, zx_value args) {
  zx_value self = u_at(bindings, 0), arg = u_at(args, 0);
  int action = u_int(bindings, 1), n = u_int(bindings, 2);
  const char *keys[] = {"x", "y", "z", "w"};
  double a[4] = {0, 0, 0, 0}, b[4] = {0, 0, 0, 0};
  double square = 0, dot = 0, distance2 = 0;
  for (int i = 0; i < n; i++) {
    a[i] = u_num(self, keys[i]);
    if (u_is_object(arg)) {
      b[i] = u_num(arg, keys[i]);
    }
    square += a[i] * a[i];
    dot += a[i] * b[i];
    distance2 += (a[i] - b[i]) * (a[i] - b[i]);
  }
  if (action == V_CLONE) {
    return vector(n, a[0], a[1], a[2], a[3]);
  }
  if (action == V_DOT) {
    return zxv_number(dot);
  }
  if (action == V_NORM) {
    return zxv_number(sqrt(square));
  }
  if (action == V_NORM2) {
    return zxv_number(square);
  }
  if (action == V_DIST) {
    return zxv_number(sqrt(distance2));
  }
  if (action == V_DIST2) {
    return zxv_number(distance2);
  }
  if (action == V_EQUALS) {
    return zxv_boolean(distance2 == 0);
  }
  if (action == V_CROSS) {
    if (n == 2) {
      return zxv_number(a[0] * b[1] - a[1] * b[0]);
    }
    for (int i = 0; i < 3; i++) {
      int j = (i + 1) % 3, k = (i + 2) % 3;
      u_number(self, keys[i], a[j] * b[k] - a[k] * b[j]);
    }
    return self;
  }
  if (action == V_MATRIX) {
    zx_value e = u_get(arg, "elements");
    int rank = n == 2 ? 3 : 4;
    if (n < rank) {
      a[n] = 1;
    }
    for (int row = 0; row < rank; row++) {
      b[row] = 0;
      for (int col = 0; col < rank; col++) {
        b[row] += a[col] * u_at_number(e, col * rank + row);
      }
    }
    for (int i = 0; i < n; i++) {
      u_number(self, keys[i], n == 3 ? b[i] / b[3] : b[i]);
    }
    return self;
  }
  if (action == V_ARRAY) {
    if (u_is_undefined(arg)) {
      arg = zxv_array();
    }
    for (int i = 0; i < n; i++) {
      zxv_set(arg, zxv_number(i + u_int(args, 1)), zxv_number(a[i]));
    }
    return arg;
  }
  double scale = u_value_number(arg), alpha = u_at_number(args, 1);
  for (int i = 0; i < n; i++) {
    double value = a[i];
    switch (action) {
    case V_SET:
      if (!u_is_undefined(u_at(args, i))) {
        value = u_at_number(args, i);
      }
      break;
    case V_SCALAR:
      value = scale;
      break;
    case V_COPY:
      value = b[i];
      break;
    case V_ADD:
      value += b[i];
      break;
    case V_SUB:
      value -= b[i];
      break;
    case V_MUL:
      value *= scale;
      break;
    case V_DIV:
      value /= scale;
      break;
    case V_UNIT:
      if (square > 0) {
        value /= sqrt(square);
      }
      break;
    case V_LERP:
      value += (b[i] - value) * alpha;
      break;
    case V_FROM:
      value = u_at_number(arg, i + u_int(args, 1));
      break;
    }
    u_number(self, keys[i], value);
  }
  return self;
}

static zx_value vector(int n, double x, double y, double z, double w) {
  zx_value obj = zxv_record("x", zxv_number(x), "y", zxv_number(y));
  if (n >= 3) {
    u_number(obj, "z", z);
  }
  if (n == 4) {
    u_number(obj, "w", w);
  }
  u_set(obj, n == 2 ? "isVector2" : n == 3 ? "isVector3" : "isVector4", zxv_boolean(1));
  const char *names[] = {"set",
                         "setScalar",
                         "copy",
                         "clone",
                         "add",
                         "sub",
                         "multiplyScalar",
                         "divideScalar",
                         "dot",
                         "length",
                         "lengthSq",
                         "normalize",
                         "distanceTo",
                         "distanceToSquared",
                         "lerp",
                         "toArray",
                         "fromArray",
                         "equals",
                         "cross"};
  for (int i = 0; i <= V_CROSS; i++) {
    if (i != V_CROSS || n != 4) {
      u_set(obj, names[i], u_bind(vector_op, obj, i, n));
    }
  }
  u_set(obj, n == 2 ? "applyMatrix3" : "applyMatrix4",
        u_bind(vector_op, obj, V_MATRIX, n));
  return obj;
}

static zx_value vec3(double x, double y, double z) {
  return vector(3, x, y, z, 0);
}

static zx_value vec2(double x, double y) {
  return vector(2, x, y, 0, 0);
}
#endif
