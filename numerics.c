#include "core.h"
#include "storage_format.h"
#include "vectors.h"
#include "matrices.h"
#include "quaternion_blend.h"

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
  FLOOR_POWER,
  NORMALIZE_COMPONENT,
  DENORMALIZE_COMPONENT,
  RANDOM_INTEGER,
  RANDOM_FLOAT,
  RANDOM_SPREAD,
  GENERATE_UUID
};

// Keep the sequence local to each MathUtils instance. Mulberry32 relies on
// wrapping 32-bit products and logical right shifts, as in Math.imul and >>>.
static zx_value seeded_random(zx_value state, zx_value args) {
  double seed =
      u_is_undefined(u_at(args, 0)) ? u_num(state, "seed") : u_at_number(args, 0);
  seed += 0x6d2b79f5;
  u_number(state, "seed", seed);
  uint32_t t = isfinite(seed) ? (uint32_t)(int64_t)fmod(seed, 4294967296.0) : 0;
  t = (t ^ (t >> 15)) * (t | 1u);
  t ^= t + (t ^ (t >> 7)) * (t | 61u);
  return zxv_number((t ^ (t >> 14)) / 4294967296.0);
}

static zx_value random_rotation(zx_value q, zx_value args) {
  (void)args;
  ZxRandom stream = sample_stream();
  double a = 2 * M_PI * zx_random_unit(&stream);
  double b = 2 * M_PI * zx_random_unit(&stream);
  double x = zx_random_unit(&stream), r = sqrt(1 - x), s = sqrt(x);
  return zxv_call(u_get(q, "set"),
                  zxv_list(zxv_number(r * sin(a)), zxv_number(r * cos(a)),
                           zxv_number(s * sin(b)), zxv_number(s * cos(b))));
}

static zx_value component_conversion(double x, zx_value array, int encode) {
  int format = storage_format(array);
  if (format == F32) {
    return zxv_number(x);
  }
  if (format == RAW || format == CLAMPED) {
    zxv_throw(zxv_string("Invalid component type."));
    return zxv_undefined();
  }
  double factor = modulus(format) / (is_signed(format) ? 2 : 1) - 1;
  if (!encode) {
    double value = x / factor;
    return zxv_number(is_signed(format) && value < -1 ? -1 : value);
  }
  double scaled = x * factor, base = floor(scaled);
  // Math.round breaks ties toward positive infinity and preserves negative zero.
  double rounded = scaled - base >= 0.5 ? base + 1 : base;
  return zxv_number(rounded == 0 && scaled < 0 ? -0.0 : rounded);
}

static zx_value math_function(zx_value code, zx_value args) {
  int op = (int)zxv_as_number(code);
  if (op == GENERATE_UUID) {
    return three_uuid();
  }
  double x = u_at_number(args, 0);
  if (op == NORMALIZE_COMPONENT || op == DENORMALIZE_COMPONENT) {
    return component_conversion(x, u_at(args, 1), op == NORMALIZE_COMPONENT);
  }
  double y = op < DEG_RAD || op >= RANDOM_INTEGER ? u_at_number(args, 1) : 0;
  if (op >= RANDOM_INTEGER) {
    ZxRandom stream = sample_stream();
    double unit = zx_random_unit(&stream);
    if (op == RANDOM_INTEGER) {
      return zxv_number(x + floor(unit * (y - x + 1)));
    }
    return zxv_number(op == RANDOM_SPREAD ? x * (0.5 - unit) : x + unit * (y - x));
  }
  double z = op < DEG_RAD ? u_at_number(args, 2) : 0;
  double w = op == MAP_LINEAR || op == DAMP ? u_at_number(args, 3) : 0;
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
  COORD_IDENTITY,
  COORD_EQUALS,
  COORD_SET_VECTOR,
  COORD_JSON,
  COORD_PAIR,
  COORD_MATRIX,
  COORD_UNIT_PAIR,
  COORD_FROM_QUAT,
  COORD_REORDER
};

static zx_value make_numeric(zx_value type, zx_value args);

/* Read both inputs before writing. Flat products may overlap either source. */
static zx_value flat_product(zx_value unused, zx_value args) {
  (void)unused;
  zx_value dst = u_at(args, 0), left = u_at(args, 2), right = u_at(args, 4);
  int start = u_int(args, 1), a = u_int(args, 3), b = u_int(args, 5);
  double first[4], second[4], out[4];
  for (int i = 0; i < 4; i++) {
    first[i] = u_at_number(left, a + i);
    second[i] = u_at_number(right, b + i);
  }
  zx_quat_product(out, first, second);
  for (int i = 0; i < 4; i++) {
    zxv_set(dst, zxv_number(start + i), zxv_number(out[i]));
  }
  return dst;
}

static zx_value flat_slerp(zx_value unused, zx_value args) {
  (void)unused;
  blend_quaternion(u_at(args, 0), u_int(args, 1), u_at(args, 2), u_int(args, 3),
                   u_at(args, 4), u_int(args, 5), u_at_number(args, 6));
  return zxv_undefined();
}

enum { Q_ANGLE, Q_STEP, Q_SLERP, Q_PAIR };

static zx_value interpolate_rotation(zx_value cap, zx_value args) {
  zx_value self = u_at(cap, 0), target = u_at(args, 0);
  int op = u_int(cap, 1);
  double t = u_at_number(args, 1);
  if (op == Q_PAIR) {
    zxv_method1(self, "copy", target);
    target = u_at(args, 1);
    t = u_at_number(args, 2);
  }
  double dot = fabs(u_value_number(zxv_method1(self, "dot", target)));
  if (op == Q_ANGLE || op == Q_STEP) {
    double angle = 2 * acos(u_min(1, dot));
    if (op == Q_ANGLE) {
      return zxv_number(angle);
    }
    if (angle == 0) {
      return self;
    }
    t = u_min(1, t / angle);
  }
  if (t == 1) {
    return zxv_method1(self, "copy", target);
  }
  if (t == 0 || dot >= 1) {
    return self;
  }
  zx_value values = zxv_method0(self, "toArray");
  blend_quaternion(values, 0, values, 0, zxv_method0(target, "toArray"), 0, t);
  return zxv_method1(self, "fromArray", values);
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
  if (op == COORD_EQUALS) {
    for (int i = 0; i < count; i++) {
      if (!zxv_equal(u_get(self, keys[i]), u_get(arg, keys[i]))) {
        return zxv_boolean(0);
      }
    }
    return zxv_boolean(1);
  }
  if (kind == EULER &&
      (op == COORD_MATRIX || op == COORD_FROM_QUAT || op == COORD_REORDER)) {
    zx_value order = op == COORD_REORDER ? arg : u_at(args, 1);
    if (u_is_undefined(order)) {
      order = u_get(self, "order");
    }
    if (op == COORD_MATRIX) {
      return extract_euler(self, u_get(arg, "elements"), order);
    }
    double q[4];
    if (op == COORD_REORDER) {
      rotation_from_euler(q, self);
    } else {
      const char *fields[] = {"x", "y", "z", "w"};
      for (int i = 0; i < 4; i++) {
        q[i] = u_num(arg, fields[i]);
      }
    }
    zx_value basis = zxv_record("elements", zxv_array());
    compose_basis(basis, xyz(0, 0, 0), q, xyz(1, 1, 1));
    return extract_euler(self, u_get(basis, "elements"), order);
  }
  if (op == COORD_SET_VECTOR) {
    vector_assign3(self, vector_xyz(arg));
    if (!u_is_undefined(u_at(args, 1))) {
      u_set(self, "order", u_at(args, 1));
    }
    return self;
  }
  if (op == COORD_JSON) {
    return zxv_method0(self, "toArray");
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
    if (op == COORD_MATRIX) {
      zx_value e = u_get(arg, "elements");
      basis_quaternion(q, basis_column(e, 0), basis_column(e, 4), basis_column(e, 8));
    } else if (op == COORD_UNIT_PAIR) {
      XYZ a = coord(arg), b = coord(u_at(args, 1)), axis = cross3(a, b);
      double w = 1 + dot3(a, b);
      if (w < 1e-8) {
        w = 0;
        axis = fabs(a.x) > fabs(a.z) ? xyz(-a.y, a.x, 0) : xyz(0, -a.z, a.y);
      }
      put3(self, axis);
      u_number(self, "w", w);
      return zxv_method0(self, "normalize");
    } else if (op == COORD_AXIS_ANGLE) {
      zx_quat_axis_angle(q, vector_xyz(arg), u_at_number(args, 1));
    } else if (op == COORD_EULER) {
      rotation_from_euler(q, arg);
    } else if (op == COORD_CONJUGATE) {
      for (int i = 0; i < 4; i++) {
        q[i] = (i == 3 ? 1 : -1) * u_num(self, keys[i]);
      }
    } else if (op != COORD_IDENTITY) {
      zx_value left = op == COORD_PAIR ? arg : self;
      zx_value right = op == COORD_PAIR ? u_at(args, 1) : arg;
      double a[4], b[4];
      for (int i = 0; i < 4; i++) {
        a[i] = u_num(left, keys[i]);
        b[i] = u_num(right, keys[i]);
      }
      if (op == COORD_PRE) {
        zx_quat_product(q, b, a);
      } else {
        zx_quat_product(q, a, b);
      }
    }
    for (int i = 0; i < 4; i++) {
      u_number(self, keys[i], q[i]);
    }
  }
  return self;
}

static zx_value make_numeric(zx_value type, zx_value args) {
  int kind = u_is_object(type) ? EULER : (int)zxv_as_number(type);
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
    zx_value order = u_is_object(type) ? u_get(u_get(type, "Euler"), "DEFAULT_ORDER")
                                       : zxv_string("XYZ");
    obj = zxv_record("x", zxv_number(0), "y", zxv_number(0), "z", zxv_number(0),
                     "order", order, "isEuler", zxv_boolean(1));
    u_set(obj, "setFromRotationMatrix", u_bind(coordinates, obj, COORD_MATRIX, kind));
    u_set(obj, "setFromQuaternion", u_bind(coordinates, obj, COORD_FROM_QUAT, kind));
    u_set(obj, "reorder", u_bind(coordinates, obj, COORD_REORDER, kind));
    u_set(obj, "setFromVector3", u_bind(coordinates, obj, COORD_SET_VECTOR, kind));
  } else {
    obj = zxv_record("x", zxv_number(0), "y", zxv_number(0), "z", zxv_number(0), "w",
                     zxv_number(1), "isQuaternion", zxv_boolean(1));
    u_set(obj, "random", zxv_bind(random_rotation, obj));
    u_set(obj, "dot", u_bind(vector_op, obj, V_DOT, 4));
    u_set(obj, "length", u_bind(vector_op, obj, V_NORM, 4));
    u_set(obj, "lengthSq", u_bind(vector_op, obj, V_NORM2, 4));
    u_set(obj, "normalize", u_bind(vector_op, obj, V_UNIT, 4));
    u_set(obj, "invert", u_bind(coordinates, obj, COORD_CONJUGATE, kind));
    u_set(obj, "fromBufferAttribute",
          u_bind(vector_op, obj, V_FROM_BUFFER_ATTRIBUTE, 4));
    u_set(obj, "setFromRotationMatrix", u_bind(coordinates, obj, COORD_MATRIX, kind));
    u_set(obj, "setFromUnitVectors", u_bind(coordinates, obj, COORD_UNIT_PAIR, kind));
    u_set(obj, "multiplyQuaternions", u_bind(coordinates, obj, COORD_PAIR, kind));
    u_set(obj, "toJSON", u_bind(coordinates, obj, COORD_JSON, kind));
    const char *sampling[] = {"angleTo", "rotateTowards", "slerp", "slerpQuaternions"};
    for (int i = Q_ANGLE; i <= Q_PAIR; i++) {
      u_set(obj, sampling[i], u_bind(interpolate_rotation, obj, i, 0));
    }
  }
  if (kind >= EULER) {
    u_set(obj, "equals", u_bind(coordinates, obj, COORD_EQUALS, kind));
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

// Proper Euler rotations repeat the first axis. The third component
// changes sign when the first two axes are in reverse cyclic order.
static zx_value proper_euler(zx_value capture, zx_value args) {
  (void)capture;
  zx_value order = u_at(args, 4);
  int i = (int)u_code(order, 0) - 'X', j = (int)u_code(order, 1) - 'X';
  if (i < 0 || i > 2 || j < 0 || j > 2 || i == j ||
      u_code(order, 0) != u_code(order, 2) || zxv_length(order) != 3) {
    return zxv_undefined();
  }
  double a = u_at_number(args, 1), b = u_at_number(args, 2) * .5,
         c = u_at_number(args, 3);
  double sum = (a + c) * .5, diff = (a - c) * .5;
  double q[3];
  q[i] = cos(b) * sin(sum);
  q[j] = sin(b) * cos(diff);
  q[3 - i - j] = sin(b) * sin((i + 1) % 3 == j ? diff : -diff);
  zx_value out = u_at(args, 0);
  zxv_call(u_get(out, "set"),
           zxv_list(zxv_number(q[0]), zxv_number(q[1]), zxv_number(q[2]),
                    zxv_number(cos(b) * cos(sum))));
  return zxv_undefined();
}

zx_value three_numerics(void) {
  zx_value math =
      zxv_record("DEG2RAD", zxv_number(M_PI / 180), "RAD2DEG", zxv_number(180 / M_PI));
  const char *operations[] = {"clamp",
                              "euclideanModulo",
                              "mapLinear",
                              "inverseLerp",
                              "lerp",
                              "damp",
                              "pingpong",
                              "smoothstep",
                              "smootherstep",
                              "degToRad",
                              "radToDeg",
                              "isPowerOfTwo",
                              "ceilPowerOfTwo",
                              "floorPowerOfTwo",
                              "normalize",
                              "denormalize",
                              "randInt",
                              "randFloat",
                              "randFloatSpread",
                              "generateUUID"};
  u_set(math, "seededRandom",
        zxv_bind(seeded_random, zxv_record("seed", zxv_number(1234567))));
  for (int i = 0; i <= GENERATE_UUID; i++) {
    u_set(math, operations[i], zxv_bind(math_function, zxv_number(i)));
  }
  u_set(math, "setQuaternionFromProperEuler", zxv_bind(proper_euler, zxv_undefined()));
  const char *types[] = {"Matrix2",   "Matrix3",     "Matrix4", "Vector4",
                         "Spherical", "Cylindrical", "Euler",   "Quaternion"};
  zx_value api = zxv_record("MathUtils", math);
  for (int i = MATRIX_TWO; i <= QUATERNION; i++) {
    zx_value constructor = zxv_bind(make_numeric, i == EULER ? api : zxv_number(i));
    if (i == EULER) {
      u_set(constructor, "DEFAULT_ORDER", zxv_string("XYZ"));
    } else if (i == QUATERNION) {
      u_set(constructor, "slerpFlat", zxv_bind(flat_slerp, zxv_undefined()));
      u_set(constructor, "multiplyQuaternionsFlat",
            zxv_bind(flat_product, zxv_undefined()));
    }
    u_set(api, types[i - MATRIX_TWO], constructor);
  }
  return api;
}
