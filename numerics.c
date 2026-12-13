#include "core.h"
#include "vectors.h"
#include "matrices.h"

enum {
  CLAMP,
  MODULO,
  MAP_LINEAR,
  INVERSE_LERP,
  LERP,
  DAMP,
  PINGPONG,
  SMOOTH,
  SMOOTHER,
  DEG_RAD,
  RAD_DEG,
  IS_POWER,
  CEIL_POWER,
  FLOOR_POWER
};

static zx_value math_function(zx_value code, zx_value args) {
  double x = u_at_number(args, 0), y = u_at_number(args, 1), z = u_at_number(args, 2),
         w = u_at_number(args, 3);
  int op = (int)zxv_as_number(code);
  double v = 0;
  switch (op) {
  case CLAMP:
    v = u_max(y, u_min(z, x));
    break;
  case MODULO:
    v = fmod(fmod(x, y) + y, y);
    break;
  case MAP_LINEAR:
    v = w + (x - y) * (u_at_number(args, 4) - w) / (z - y);
    break;
  case INVERSE_LERP:
    v = x == y ? 0 : (z - x) / (y - x);
    break;
  case LERP:
    v = (1 - z) * x + z * y;
    break;
  case DAMP:
    v = y + (x - y) * exp(-z * w);
    break;
  case PINGPONG:
    if (u_is_undefined(u_at(args, 1))) {
      y = 1;
    }
    v = y - fabs(fmod(fmod(x, 2 * y) + 2 * y, 2 * y) - y);
    break;
  case SMOOTH:
  case SMOOTHER:
    if (x <= y || x >= z) {
      v = x <= y ? 0 : 1;
    } else {
      x = (x - y) / (z - y);
      v = op == SMOOTH ? x * x * (3 - 2 * x) : x * x * x * (x * (x * 6 - 15) + 10);
    }
    break;
  case DEG_RAD:
    v = x * (M_PI / 180);
    break;
  case RAD_DEG:
    v = x * (180 / M_PI);
    break;
  case IS_POWER:
    return zxv_boolean(x != 0 && (((int64_t)x & ((int64_t)x - 1)) == 0));
  case CEIL_POWER:
    v = pow(2, ceil(log(x) / M_LN2));
    break;
  case FLOOR_POWER:
    v = pow(2, floor(log(x) / M_LN2));
    break;
  }
  return zxv_number(v);
}

enum {
  MATRIX_TWO = 2,
  MATRIX_THREE,
  MATRIX_FOUR,
  VECTOR_FOUR,
  SPHERICAL,
  CYLINDRICAL,
  EULER,
  QUATERNION
};

enum {
  COORD_SET,
  COORD_COPY,
  COORD_CLONE,
  COORD_ARRAY,
  COORD_FROM,
  COORD_VEC,
  COORD_CARTESIAN,
  COORD_SAFE,
  COORD_AXIS_ANGLE,
  COORD_PRODUCT,
  COORD_PRE,
  COORD_EULER,
  COORD_CONJUGATE,
  COORD_IDENTITY
};

static zx_value make_numeric(zx_value type, zx_value args);

static void quaternion_product(double *out, const double *a, const double *b) {
  double tmp[4];
  for (int i = 0; i < 3; i++) {
    int j = (i + 1) % 3, k = (i + 2) % 3;
    tmp[i] = a[3] * b[i] + a[i] * b[3] + a[j] * b[k] - a[k] * b[j];
  }
  tmp[3] = a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2];
  for (int i = 0; i < 4; i++) {
    out[i] = tmp[i];
  }
}

static zx_value coordinates(zx_value capture, zx_value args) {
  zx_value self = u_at(capture, 0), arg = u_at(args, 0);
  int op = u_int(capture, 1), kind = u_int(capture, 2);
  const char *spherical[] = {"radius", "phi", "theta"};
  const char *cylindrical[] = {"radius", "theta", "y"};
  const char *rotation[] = {"x", "y", "z", kind == EULER ? "order" : "w"};
  const char **keys = kind == SPHERICAL     ? spherical
                      : kind == CYLINDRICAL ? cylindrical
                                            : rotation;
  int count = kind >= EULER ? 4 : 3;
  if (op == COORD_CLONE) {
    zx_value copy = make_numeric(zxv_number(kind), zxv_array());
    return zxv_call1(u_get(copy, "copy"), self);
  }
  if (op == COORD_ARRAY) {
    if (u_is_undefined(arg)) {
      arg = zxv_array();
    }
    for (int i = 0; i < count; i++) {
      zxv_set(arg, zxv_number(u_int(args, 1) + i), u_get(self, keys[i]));
    }
    return arg;
  }
  if (op == COORD_SET || op == COORD_COPY || op == COORD_FROM) {
    for (int i = 0; i < count; i++) {
      zx_value value = op == COORD_SET    ? u_at(args, i)
                       : op == COORD_COPY ? u_get(arg, keys[i])
                                          : u_at(arg, i + u_int(args, 1));
      if (!u_is_undefined(value)) {
        u_set(self, keys[i], value);
      }
    }
  } else if (op == COORD_VEC || op == COORD_CARTESIAN) {
    double x = op == COORD_VEC ? u_num(arg, "x") : u_at_number(args, 0);
    double y = op == COORD_VEC ? u_num(arg, "y") : u_at_number(args, 1);
    double z = op == COORD_VEC ? u_num(arg, "z") : u_at_number(args, 2);
    double r = sqrt(x * x + z * z + (kind == SPHERICAL ? y * y : 0));
    u_number(self, "radius", r);
    u_number(self, "theta", r == 0 ? 0 : atan2(x, z));
    if (kind == SPHERICAL) {
      u_number(self, "phi", r == 0 ? 0 : acos(u_min(1, u_max(-1, y / r))));
    } else {
      u_number(self, "y", y);
    }
  } else if (op == COORD_SAFE) {
    u_number(self, "phi", u_min(M_PI - 1e-6, u_max(1e-6, u_num(self, "phi"))));
  } else {
    double q[4] = {0, 0, 0, 1};
    if (op == COORD_AXIS_ANGLE) {
      double half = .5 * u_at_number(args, 1);
      for (int i = 0; i < 3; i++) {
        q[i] = u_num(arg, keys[i]) * sin(half);
      }
      q[3] = cos(half);
    } else if (op == COORD_EULER) {
      zx_value order = u_get(arg, "order");
      for (int i = 0; i < 3; i++) {
        int axis = (int)u_code(order, i) - 'X';
        if (axis < 0 || axis >= 3) {
          zxv_throw(zxv_string("Invalid Euler order"));
        }
        double half = .5 * u_num(arg, keys[axis]);
        double rotation_axis[4] = {0, 0, 0, 0};
        rotation_axis[axis] = sin(half);
        rotation_axis[3] = cos(half);
        quaternion_product(q, q, rotation_axis);
      }
    } else if (op == COORD_CONJUGATE) {
      for (int i = 0; i < 4; i++) {
        q[i] = (i == 3 ? 1 : -1) * u_num(self, keys[i]);
      }
    } else if (op != COORD_IDENTITY) {
      double a[4], b[4];
      for (int i = 0; i < 4; i++) {
        a[i] = u_num(self, keys[i]);
        b[i] = u_num(arg, keys[i]);
      }
      if (op == COORD_PRE) {
        quaternion_product(q, b, a);
      } else {
        quaternion_product(q, a, b);
      }
    }
    for (int i = 0; i < 4; i++) {
      u_number(self, keys[i], q[i]);
    }
  }
  return self;
}

static zx_value make_numeric(zx_value type, zx_value args) {
  int kind = (int)zxv_as_number(type);
  if (kind <= MATRIX_FOUR) {
    return matrix(kind, args);
  }
  if (kind == VECTOR_FOUR) {
    return vector(4, u_at_number(args, 0), u_at_number(args, 1), u_at_number(args, 2),
                  u_value_number(three_option(u_at(args, 3), 1)));
  }
  zx_value obj = zxv_object();
  if (kind == CYLINDRICAL || kind == SPHERICAL) {
    u_number(obj, "radius", 1);
    u_number(obj, "theta", 0);
    u_number(obj, kind == SPHERICAL ? "phi" : "y", 0);
  } else if (kind == EULER) {
    obj = zxv_record("x", zxv_number(0), "y", zxv_number(0), "z", zxv_number(0),
                     "order", zxv_string("XYZ"), "isEuler", zxv_boolean(1));
  } else {
    obj = zxv_record("x", zxv_number(0), "y", zxv_number(0), "z", zxv_number(0), "w",
                     zxv_number(1), "isQuaternion", zxv_boolean(1));
    u_set(obj, "dot", u_bind(vector_op, obj, V_DOT, 4));
    u_set(obj, "length", u_bind(vector_op, obj, V_NORM, 4));
    u_set(obj, "lengthSq", u_bind(vector_op, obj, V_NORM2, 4));
    u_set(obj, "normalize", u_bind(vector_op, obj, V_UNIT, 4));
    u_set(obj, "invert", u_bind(coordinates, obj, COORD_CONJUGATE, kind));
  }
  const char *methods[] = {"set",
                           "copy",
                           "clone",
                           "toArray",
                           "fromArray",
                           "setFromVector3",
                           "setFromCartesianCoords",
                           "makeSafe",
                           "setFromAxisAngle",
                           "multiply",
                           "premultiply",
                           "setFromEuler",
                           "conjugate",
                           "identity"};
  for (int i = 0; i <= COORD_IDENTITY; i++) {
    if (i <= COORD_CLONE || (i >= COORD_ARRAY && i <= COORD_FROM && kind >= EULER) ||
        (i >= COORD_VEC && i <= COORD_CARTESIAN && kind <= CYLINDRICAL) ||
        (i == COORD_SAFE && kind == SPHERICAL) ||
        (i >= COORD_AXIS_ANGLE && kind == QUATERNION)) {
      u_set(obj, methods[i], u_bind(coordinates, obj, i, kind));
    }
  }
  return zxv_call(u_get(obj, "set"), args);
}

zx_value three_numerics(void) {
  zx_value math =
      zxv_record("DEG2RAD", zxv_number(M_PI / 180), "RAD2DEG", zxv_number(180 / M_PI));
  const char *operations[] = {
      "clamp",    "euclideanModulo", "mapLinear",      "inverseLerp",    "lerp",
      "damp",     "pingpong",        "smoothstep",     "smootherstep",   "degToRad",
      "radToDeg", "isPowerOfTwo",    "ceilPowerOfTwo", "floorPowerOfTwo"};
  for (int i = 0; i <= FLOOR_POWER; i++) {
    u_set(math, operations[i], zxv_bind(math_function, zxv_number(i)));
  }
  const char *types[] = {"Matrix2",   "Matrix3",     "Matrix4", "Vector4",
                         "Spherical", "Cylindrical", "Euler",   "Quaternion"};
  zx_value api = zxv_record("MathUtils", math);
  for (int i = MATRIX_TWO; i <= QUATERNION; i++) {
    u_set(api, types[i - MATRIX_TWO], zxv_bind(make_numeric, zxv_number(i)));
  }
  return api;
}
