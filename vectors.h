#ifndef THREE_VECTORS_H
#define THREE_VECTORS_H
#include "../ui/components.h"
#include "../math/ziran_rotation3.h"
#include "../math/ziran_vector.h"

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
  V_MATRIX,
  V_SET_X,
  V_SET_Y,
  V_SET_COMPONENT,
  V_GET_COMPONENT,
  V_ADD_SCALAR,
  V_SUB_SCALAR,
  V_ADD_VECTORS,
  V_SUB_VECTORS,
  V_ADD_SCALED_VECTOR,
  V_MULTIPLY,
  V_DIVIDE,
  V_MIN,
  V_MAX,
  V_CLAMP,
  V_CLAMP_SCALAR,
  V_CLAMP_LENGTH,
  V_FLOOR,
  V_CEIL,
  V_ROUND,
  V_ROUND_TO_ZERO,
  V_NEGATE,
  V_MANHATTAN_LENGTH,
  V_SET_LENGTH,
  V_LERP_VECTORS,
  V_FROM_BUFFER_ATTRIBUTE,
  V_RANDOM,
  V_SET_Z,
  V_SET_W,
  V_MANHATTAN_DISTANCE_TO,
  V_ANGLE_TO,
  V_ANGLE,
  V_ROTATE_AROUND,
  V_MULTIPLY_VECTORS,
  V_CROSS_VECTORS,
  V_SET_FROM_EULER,
  V_SET_FROM_COLOR,
  V_SET_FROM_MATRIX_POSITION,
  V_SET_FROM_MATRIX_SCALE,
  V_SET_FROM_MATRIX_COLUMN,
  V_SET_FROM_MATRIX3_COLUMN,
  V_APPLY_MATRIX3,
  V_APPLY_NORMAL_MATRIX,
  V_TRANSFORM_DIRECTION,
  V_PROJECT_ON_VECTOR,
  V_PROJECT_ON_PLANE,
  V_SET_FROM_SPHERICAL,
  V_SET_FROM_SPHERICAL_COORDS,
  V_SET_FROM_CYLINDRICAL,
  V_SET_FROM_CYLINDRICAL_COORDS,
  V_APPLY_EULER,
  V_APPLY_AXIS_ANGLE,
  V_APPLY_QUATERNION,
  V_REFLECT,
  V_PROJECT,
  V_UNPROJECT,
  V_RANDOM_DIRECTION,
  V_SET_AXIS_ANGLE_FROM_QUATERNION,
  V_SET_AXIS_ANGLE_FROM_ROTATION_MATRIX
};

static ZxMathVec3 vector_xyz(zx_value value) {
  return zx_vec3(u_num(value, "x"), u_num(value, "y"), u_num(value, "z"));
}

static zx_value vector_assign3(zx_value self, ZxMathVec3 value) {
  u_number(self, "x", value.x);
  u_number(self, "y", value.y);
  u_number(self, "z", value.z);
  return self;
}

static int euler_axes(zx_value order, int *axes) {
  int seen = 0;
  for (int i = 0; i < 3; i++) {
    int axis = (int)u_code(order, i) - 'X';
    if (axis < 0 || axis > 2 || (seen & (1 << axis))) {
      zxv_throw(zxv_string("Invalid Euler order"));
      return 0;
    }
    seen |= 1 << axis;
    axes[i] = axis;
  }
  return (axes[0] + 1) % 3 == axes[1] ? 1 : -1;
}

static void rotation_from_euler(double *q, zx_value euler) {
  int axes[3];
  int sign = euler_axes(u_get(euler, "order"), axes);
  double x = u_num(euler, "x") * .5, y = u_num(euler, "y") * .5,
         z = u_num(euler, "z") * .5;
  double a = cos(x), b = sin(x), c = cos(y), d = sin(y), e = cos(z), f = sin(z);
  // Group X and Y before Z for every order, including during reorder().
  q[0] = b * c * e + (axes[1] == 0 ? -sign : sign) * a * d * f;
  q[1] = a * d * e + (axes[1] == 1 ? -sign : sign) * b * c * f;
  q[2] = a * c * f + (axes[1] == 2 ? -sign : sign) * b * d * e;
  q[3] = a * c * e - sign * b * d * f;
}

static zx_value vector_dimension(zx_value capture, zx_value args) {
  zx_value self = u_at(capture, 0), key = u_at(capture, 1);
  if (u_length(args)) {
    zxv_set(self, key, u_at(args, 0));
  }
  return zxv_get(self, key);
}

static ZxRandom sample_stream(void) {
  /* Initialize a private stream for this draw from the host entropy source. */
  zx_value hex = zxv_random_id();
  uint64_t seed = 0;
  for (int i = 0; i < 16; i++) {
    unsigned c = u_code(hex, i);
    seed = (seed << 4) | (c <= '9' ? c - '0' : c - 'a' + 10);
  }
  ZxRandom stream;
  zx_random_seed(&stream, seed);
  return stream;
}

static zx_value vector_sample(zx_value self, int n, int direction) {
  ZxRandom stream = sample_stream();
  if (direction) {
    double theta = zx_random_unit(&stream) * M_PI * 2;
    double y = zx_random_unit(&stream) * 2 - 1;
    double radial = sqrt(1 - y * y);
    return vector_assign3(self, zx_vec3(radial * cos(theta), y, radial * sin(theta)));
  }
  const char *keys[] = {"x", "y", "z", "w"};
  for (int i = 0; i < n; i++) {
    u_number(self, keys[i], zx_random_unit(&stream));
  }
  return self;
}

/* Math.min and Math.max propagate NaN and distinguish signed zeros. */
static double vector_limit(double a, double b, int maximum) {
  if (a != a || b != b) {
    return a + b;
  }
  if (a == 0 && b == 0) {
    return maximum ? a + b : -(-a - b);
  }
  return maximum ? u_max(a, b) : u_min(a, b);
}

static double vector_clamp(double v, double low, double high) {
  return vector_limit(low, vector_limit(high, v, 0), 1);
}

static zx_value vector_op(zx_value bindings, zx_value args) {
  zx_value self = u_at(bindings, 0), arg = u_at(args, 0);
  int action = u_int(bindings, 1), n = u_int(bindings, 2);
  const char *keys[] = {"x", "y", "z", "w"};
  zx_value second = u_at(args, 1);
  if (action == V_SET_X || action == V_SET_Y || action == V_SET_Z ||
      action == V_SET_W) {
    int index = action == V_SET_X   ? 0
                : action == V_SET_Y ? 1
                : action == V_SET_Z ? 2
                                    : 3;
    u_set(self, keys[index], arg);
    return self;
  }
  if (action == V_GET_COMPONENT || action == V_SET_COMPONENT) {
    double index = u_value_number(arg);
    if (!zxv_is_number(arg) || !(index >= 0 && index < n) || index != floor(index)) {
      zxv_throw(zxv_concat(zxv_string("index is out of range: "), zxv_to_string(arg)));
      return self;
    }
    if (action == V_GET_COMPONENT) {
      return u_get(self, keys[(int)index]);
    }
    u_set(self, keys[(int)index], second);
    return self;
  }
  if (action == V_FROM_BUFFER_ATTRIBUTE) {
    const char *getters[] = {"getX", "getY", "getZ", "getW"};
    for (int i = 0; i < n; i++) {
      u_set(self, keys[i], zxv_call1(u_get(arg, getters[i]), second));
    }
    return self;
  }
  if (action == V_RANDOM || action == V_RANDOM_DIRECTION) {
    return vector_sample(self, n, action == V_RANDOM_DIRECTION);
  }
  switch (action) {
  case V_CROSS_VECTORS:
    return vector_assign3(self,
                          zx_vec3_cross(vector_xyz(arg), vector_xyz(u_at(args, 1))));
  case V_SET_FROM_COLOR:
    return vector_assign3(self,
                          zx_vec3(u_num(arg, "r"), u_num(arg, "g"), u_num(arg, "b")));
  case V_SET_FROM_EULER:
    return vector_assign3(self, vector_xyz(arg));
  case V_SET_FROM_SPHERICAL:
    return vector_assign3(self,
                          zx_vec3_spherical(u_num(arg, "radius"), u_num(arg, "phi"),
                                            u_num(arg, "theta")));
  case V_SET_FROM_SPHERICAL_COORDS:
    return vector_assign3(self,
                          zx_vec3_spherical(u_at_number(args, 0), u_at_number(args, 1),
                                            u_at_number(args, 2)));
  case V_SET_FROM_CYLINDRICAL:
    return vector_assign3(self,
                          zx_vec3_cylindrical(u_num(arg, "radius"), u_num(arg, "theta"),
                                              u_num(arg, "y")));
  case V_SET_FROM_CYLINDRICAL_COORDS:
    return vector_assign3(self, zx_vec3_cylindrical(u_at_number(args, 0),
                                                    u_at_number(args, 1),
                                                    u_at_number(args, 2)));
  case V_PROJECT_ON_VECTOR:
    return vector_assign3(self, zx_vec3_project(vector_xyz(self), vector_xyz(arg)));
  case V_PROJECT_ON_PLANE:
    return vector_assign3(
        self, zx_vec3_sub(vector_xyz(self),
                          zx_vec3_project(vector_xyz(self), vector_xyz(arg))));
  case V_APPLY_EULER:
  case V_APPLY_AXIS_ANGLE:
  case V_APPLY_QUATERNION: {
    double q[4] = {0, 0, 0, 1};
    if (action == V_APPLY_EULER) {
      rotation_from_euler(q, arg);
    } else if (action == V_APPLY_AXIS_ANGLE) {
      zx_quat_axis_angle(q, vector_xyz(arg), u_at_number(args, 1));
    } else {
      q[0] = u_num(arg, "x");
      q[1] = u_num(arg, "y");
      q[2] = u_num(arg, "z");
      q[3] = u_num(arg, "w");
    }
    return vector_assign3(self, zx_vec3_rotate(vector_xyz(self), q));
  }
  case V_SET_AXIS_ANGLE_FROM_QUATERNION: {
    double w = u_num(arg, "w"), sine = sqrt(1 - w * w);
    u_number(self, "w", 2 * acos(w));
    if (sine < 0.0001) {
      return vector_assign3(self, zx_vec3(1, 0, 0));
    }
    return vector_assign3(self, zx_vec3(u_num(arg, "x") / sine, u_num(arg, "y") / sine,
                                        u_num(arg, "z") / sine));
  }
  case V_SET_AXIS_ANGLE_FROM_ROTATION_MATRIX: {
    double m[9], out[4];
    zx_value elements = u_get(arg, "elements");
    for (int i = 0; i < 9; i++) {
      m[i] = u_at_number(elements, i + i / 3);
    }
    zx_rotation_axis_angle(out, m, 0.01, 0.1);
    u_number(self, "w", out[3]);
    return vector_assign3(self, zx_vec3(out[0], out[1], out[2]));
  }
  case V_REFLECT: {
    ZxMathVec3 v = vector_xyz(self), normal = vector_xyz(arg);
    return vector_assign3(
        self, zx_vec3_sub(v, zx_vec3_scale(normal, 2 * zx_vec3_dot(v, normal))));
  }
  case V_PROJECT:
  case V_UNPROJECT: {
    int project = action == V_PROJECT;
    zx_value apply = u_get(self, "applyMatrix4");
    zxv_call1(apply,
              u_get(arg, project ? "matrixWorldInverse" : "projectionMatrixInverse"));
    return zxv_call1(apply, u_get(arg, project ? "projectionMatrix" : "matrixWorld"));
  }
  }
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
  if (action == V_MANHATTAN_LENGTH || action == V_MANHATTAN_DISTANCE_TO) {
    double sum = 0;
    for (int i = 0; i < n; i++) {
      sum += fabs(action == V_MANHATTAN_LENGTH ? a[i] : a[i] - b[i]);
    }
    return zxv_number(sum);
  }
  if (action == V_ANGLE_TO) {
    double rhs = 0;
    for (int i = 0; i < n; i++) {
      rhs += b[i] * b[i];
    }
    double divisor = sqrt(square * rhs);
    return zxv_number(divisor == 0 ? M_PI / 2
                                   : acos(u_max(-1, u_min(1, dot / divisor))));
  }
  if (action == V_ANGLE) {
    return zxv_number(atan2(-a[1], -a[0]) + M_PI);
  }
  if (action == V_ROTATE_AROUND) {
    ZpVec center = {b[0], b[1]}, v = {a[0], a[1]};
    ZpVec rotated = zp_add(center, zp_rotate(zp_sub(v, center), u_at_number(args, 1)));
    u_number(self, "x", rotated.x);
    u_number(self, "y", rotated.y);
    return self;
  }
  if (action == V_SET_FROM_MATRIX_POSITION || action == V_SET_FROM_MATRIX_COLUMN ||
      action == V_SET_FROM_MATRIX3_COLUMN || action == V_SET_FROM_MATRIX_SCALE) {
    zx_value e = u_get(arg, "elements");
    int stride = action == V_SET_FROM_MATRIX3_COLUMN ? 3 : 4;
    int offset = action == V_SET_FROM_MATRIX_POSITION ? 12 : stride * u_int(args, 1);
    for (int i = 0; i < n; i++) {
      if (action == V_SET_FROM_MATRIX_SCALE) {
        ZxMathVec3 col = zx_vec3(u_at_number(e, i * 4), u_at_number(e, i * 4 + 1),
                                 u_at_number(e, i * 4 + 2));
        u_number(self, keys[i], zx_vec3_length(col));
      } else {
        u_set(self, keys[i], u_at(e, offset + i));
      }
    }
    return self;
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
    return vector_assign3(
        self, zx_vec3_cross(zx_vec3(a[0], a[1], a[2]), zx_vec3(b[0], b[1], b[2])));
  }
  if (action == V_MATRIX || action == V_APPLY_MATRIX3 ||
      action == V_APPLY_NORMAL_MATRIX || action == V_TRANSFORM_DIRECTION) {
    zx_value e = u_get(arg, "elements");
    int rank =
        n == 2 || action == V_APPLY_MATRIX3 || action == V_APPLY_NORMAL_MATRIX ? 3 : 4;
    int normalize = action == V_APPLY_NORMAL_MATRIX || action == V_TRANSFORM_DIRECTION;
    if (n < rank) {
      a[n] = action == V_TRANSFORM_DIRECTION ? 0 : 1;
    }
    for (int row = 0; row < rank; row++) {
      b[row] = 0;
      for (int col = 0; col < rank; col++) {
        b[row] += a[col] * u_at_number(e, col * rank + row);
      }
    }
    if (normalize) {
      return vector_assign3(self, zx_vec3_unit(zx_vec3(b[0], b[1], b[2])));
    }
    double factor = rank == 4 && n == 3 ? 1 / b[3] : 1;
    for (int i = 0; i < n; i++) {
      u_number(self, keys[i], b[i] * factor);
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
  double length = 0, target = 0;
  if (action == V_SET_LENGTH || action == V_CLAMP_LENGTH) {
    length = sqrt(square);
    target = action == V_SET_LENGTH ? scale : vector_clamp(length, scale, alpha);
  }
  for (int i = 0; i < n; i++) {
    double value = a[i];
    switch (action) {
    case V_ADD_SCALAR:
      value += scale;
      break;
    case V_SUB_SCALAR:
      value -= scale;
      break;
    case V_ADD_VECTORS:
      value = b[i] + u_num(second, keys[i]);
      break;
    case V_SUB_VECTORS:
      value = b[i] - u_num(second, keys[i]);
      break;
    case V_MULTIPLY_VECTORS:
      value = b[i] * u_num(second, keys[i]);
      break;
    case V_LERP_VECTORS:
      value = b[i] + (u_num(second, keys[i]) - b[i]) * u_at_number(args, 2);
      break;
    case V_ADD_SCALED_VECTOR:
      value += b[i] * alpha;
      break;
    case V_MULTIPLY:
      value *= b[i];
      break;
    case V_DIVIDE:
      value /= b[i];
      break;
    case V_MAX:
      value = vector_limit(value, b[i], 1);
      break;
    case V_MIN:
      value = vector_limit(value, b[i], 0);
      break;
    case V_CLAMP:
      value = vector_clamp(value, b[i], u_num(second, keys[i]));
      break;
    case V_CLAMP_SCALAR:
      value = vector_clamp(value, scale, alpha);
      break;
    case V_SET_LENGTH:
    case V_CLAMP_LENGTH:
      value *= 1 / (length ? length : 1);
      value *= target;
      break;
    case V_FLOOR:
      value = floor(value);
      break;
    case V_CEIL:
      value = ceil(value);
      break;
    case V_ROUND: {
      // Nearest integer with ties toward positive infinity, retaining -0.
      double lower = floor(value);
      value = copysign(value - lower >= 0.5 ? lower + 1 : lower, value);
      break;
    }
    case V_ROUND_TO_ZERO:
      value = trunc(value);
      break;
    case V_NEGATE:
      value = -value;
      break;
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
  const char *arithmetic[] = {"setX",
                              "setY",
                              "setComponent",
                              "getComponent",
                              "addScalar",
                              "subScalar",
                              "addVectors",
                              "subVectors",
                              "addScaledVector",
                              "multiply",
                              "divide",
                              "min",
                              "max",
                              "clamp",
                              "clampScalar",
                              "clampLength",
                              "floor",
                              "ceil",
                              "round",
                              "roundToZero",
                              "negate",
                              "manhattanLength",
                              "setLength",
                              "lerpVectors",
                              "fromBufferAttribute",
                              "random"};
  for (size_t i = 0; i < u_count(arithmetic); i++) {
    u_set(obj, arithmetic[i], u_bind(vector_op, obj, V_SET_X + i, n));
  }
  if (n != 3) {
    zx_value width =
        zxv_bind(vector_dimension, zxv_list(obj, zxv_string(n == 2 ? "x" : "z")));
    zx_value height =
        zxv_bind(vector_dimension, zxv_list(obj, zxv_string(n == 2 ? "y" : "w")));
    zxv_define_property(obj, zxv_string("width"),
                        zxv_record("get", width, "set", width));
    zxv_define_property(obj, zxv_string("height"),
                        zxv_record("get", height, "set", height));
  }
  if (n >= 3) {
    u_set(obj, "setZ", u_bind(vector_op, obj, V_SET_Z, n));
  }
  if (n != 4) {
    u_set(obj, "manhattanDistanceTo",
          u_bind(vector_op, obj, V_MANHATTAN_DISTANCE_TO, n));
    u_set(obj, "angleTo", u_bind(vector_op, obj, V_ANGLE_TO, n));
  }
  if (n == 2) {
    u_set(obj, "angle", u_bind(vector_op, obj, V_ANGLE, n));
    u_set(obj, "rotateAround", u_bind(vector_op, obj, V_ROTATE_AROUND, n));
  } else if (n == 3) {
    const char *spatial[] = {"multiplyVectors",
                             "crossVectors",
                             "setFromEuler",
                             "setFromColor",
                             "setFromMatrixPosition",
                             "setFromMatrixScale",
                             "setFromMatrixColumn",
                             "setFromMatrix3Column",
                             "applyMatrix3",
                             "applyNormalMatrix",
                             "transformDirection",
                             "projectOnVector",
                             "projectOnPlane",
                             "setFromSpherical",
                             "setFromSphericalCoords",
                             "setFromCylindrical",
                             "setFromCylindricalCoords",
                             "applyEuler",
                             "applyAxisAngle",
                             "applyQuaternion",
                             "reflect",
                             "project",
                             "unproject",
                             "randomDirection"};
    for (size_t i = 0; i < u_count(spatial); i++) {
      u_set(obj, spatial[i], u_bind(vector_op, obj, V_MULTIPLY_VECTORS + i, n));
    }
  } else {
    u_set(obj, "setAxisAngleFromQuaternion",
          u_bind(vector_op, obj, V_SET_AXIS_ANGLE_FROM_QUATERNION, n));
    u_set(obj, "setAxisAngleFromRotationMatrix",
          u_bind(vector_op, obj, V_SET_AXIS_ANGLE_FROM_ROTATION_MATRIX, n));
    u_set(obj, "setW", u_bind(vector_op, obj, V_SET_W, n));
    u_set(obj, "setFromMatrixPosition",
          u_bind(vector_op, obj, V_SET_FROM_MATRIX_POSITION, n));
  }
  return obj;
}

static zx_value vec3(double x, double y, double z) {
  return vector(3, x, y, z, 0);
}

static zx_value vec2(double x, double y) {
  return vector(2, x, y, 0, 0);
}
#endif
