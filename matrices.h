#ifndef THREE_MATRICES_H
#define THREE_MATRICES_H
#include "../ui/components.h"
#include "space.h"

static void fill4(zx_value matrix4, const double *values) {
  zx_value elements = u_get(matrix4, "elements");
  for (int i = 0; i < 16; i++) {
    zxv_set(elements, zxv_number(i), zxv_number(values[i]));
  }
}

/* Cameras and lights look down their negative Z axis. Other objects point
 * their positive Z axis at the target. */
static void world_look_axes(XYZ eye, XYZ target, XYZ up, XYZ *x, XYZ *y, XYZ *z) {
  *z = unit3(minus3(eye, target));
  if (!len3(*z)) {
    z->z = 1;
  }
  *x = unit3(cross3(up, *z));
  if (!len3(*x)) {
    if (fabs(up.z) == 1) {
      z->x += .0001;
    } else {
      z->z += .0001;
    }
    *z = unit3(*z);
    *x = unit3(cross3(up, *z));
  }
  *y = cross3(*z, *x);
}

/* Three r180 uses a zero-to-one clip depth for WebGPU and for both
 * reversed-depth projections. Keep the public elements array in place. */
static void matrix_projection(zx_value target, int ortho, double l, double r, double t,
                              double b, double n, double f, zx_value system,
                              int reversed) {
  int gpu = zxv_equal(system, zxv_number(2001));
  if (!reversed && !gpu && !u_is_undefined(system) &&
      !zxv_equal(system, zxv_number(2000))) {
    zxv_throw(zxv_concat(
        zxv_string(
            ortho ? "THREE.Matrix4.makeOrthographic(): Invalid coordinate system: "
                  : "THREE.Matrix4.makePerspective(): Invalid coordinate system: "),
        zxv_to_string(system)));
    return;
  }
  double width = r - l, height = t - b, depth = f - n;
  double a = (r + l) / width, y = (t + b) / height, c, d;
  if (reversed) {
    c = (ortho ? 1 : n) / depth;
    d = (ortho ? f : f * n) / depth;
  } else {
    c = ortho ? -(gpu ? 1 : 2) / depth : -(gpu ? f : f + n) / depth;
    d = ortho ? -(gpu ? n : f + n) / depth : -(gpu ? 1 : 2) * f * n / depth;
  }
  double values[16] = {2 * (ortho ? 1 : n) / width,
                       0,
                       0,
                       0,
                       0,
                       2 * (ortho ? 1 : n) / height,
                       0,
                       0,
                       ortho ? 0 : a,
                       ortho ? 0 : y,
                       c,
                       ortho ? 0 : -1,
                       ortho ? -a : 0,
                       ortho ? -y : 0,
                       d,
                       ortho ? 1 : 0};
  fill4(target, values);
}

static zx_value matrix(int rank, zx_value args);

enum {
  MATRIX_IDENTITY,
  MATRIX_SET,
  MATRIX_FROM,
  MATRIX_TO,
  MATRIX_COPY,
  MATRIX_CLONE,
  MATRIX_MULTIPLY,
  MATRIX_PREMULTIPLY,
  MATRIX_PRODUCT,
  MATRIX_SCALE,
  MATRIX_TRANSPOSE,
  MATRIX_DET,
  MATRIX_INVERT,
  MATRIX_TRANSLATION,
  MATRIX_SCALING,
  MATRIX_ROTATE_X,
  MATRIX_ROTATE_Y,
  MATRIX_ROTATE_Z
};

/* Three.js r180 Matrix3.invert uses cofactors. Cross products of the three
 * columns give the rows of the adjugate in the same arithmetic order, down
 * to signed zero. Read all inputs before mutating the public elements array. */
static void matrix3_invert(zx_value elements) {
  ZxMathVec3 columns[3];
  for (int i = 0; i < 3; i++) {
    columns[i] = zx_vec3(u_at_number(elements, 3 * i), u_at_number(elements, 3 * i + 1),
                         u_at_number(elements, 3 * i + 2));
  }
  ZxMathVec3 rows[3] = {zx_vec3_cross(columns[1], columns[2]),
                        zx_vec3_cross(columns[2], columns[0]),
                        zx_vec3_cross(columns[0], columns[1])};
  double det = zx_vec3_dot(columns[0], rows[0]);
  for (int i = 0; i < 3; i++) {
    ZxMathVec3 row = det == 0 ? zx_vec3(0, 0, 0) : zx_vec3_scale(rows[i], 1 / det);
    zxv_set(elements, zxv_number(i), zxv_number(row.x));
    zxv_set(elements, zxv_number(i + 3), zxv_number(row.y));
    zxv_set(elements, zxv_number(i + 6), zxv_number(row.z));
  }
}

/* Gauss-Jordan elimination on a private augmented matrix. Public storage
 * remains column-major and the original elements array keeps its identity. */
static double eliminate(zx_value elements, int n, int invert) {
  double rows[4][8], det = 1;
  for (int i = 0; i < n; i++) {
    for (int j = 0; j < n; j++) {
      rows[i][j] = u_at_number(elements, j * n + i);
      rows[i][n + j] = i == j;
    }
  }
  for (int i = 0; i < n; i++) {
    int pivot = i;
    for (int r = i + 1; r < n; r++) {
      if (fabs(rows[r][i]) > fabs(rows[pivot][i])) {
        pivot = r;
      }
    }
    if (rows[pivot][i] == 0) {
      det = 0;
      break;
    }
    if (i != pivot) {
      for (int j = 0; j < 2 * n; j++) {
        double tmp = rows[i][j];
        rows[i][j] = rows[pivot][j];
        rows[pivot][j] = tmp;
      }
      det = -det;
    }
    double diagonal = rows[i][i];
    det *= diagonal;
    for (int j = 0; j < 2 * n; j++) {
      rows[i][j] /= diagonal;
    }
    for (int r = 0; r < n; r++) {
      if (r != i) {
        double factor = rows[r][i];
        for (int j = 0; j < 2 * n; j++) {
          rows[r][j] -= factor * rows[i][j];
        }
      }
    }
  }
  if (invert) {
    for (int i = 0; i < n; i++) {
      for (int j = 0; j < n; j++) {
        zxv_set(elements, zxv_number(j * n + i),
                zxv_number(det == 0 ? 0 : rows[i][n + j]));
      }
    }
  }
  return det;
}

static void matrix_product(zx_value out, zx_value left, zx_value right, int n) {
  // Cache the left matrix and read each right column before overwriting it.
  // This also permits out == left, out == right and squaring in place.
  double a[16];
  for (int k = 0; k < n * n; k++) {
    a[k] = zxv_as_number(u_at(left, k));
  }
  for (int j = 0; j < n * n; j += n) {
    double x = zxv_as_number(u_at(right, j));
    double y = zxv_as_number(u_at(right, j + 1));
    double z = n >= 3 ? zxv_as_number(u_at(right, j + 2)) : 0;
    double w = n == 4 ? zxv_as_number(u_at(right, j + 3)) : 0;
    for (int i = 0; i < n; i++) {
      double sum = a[i] * x + a[n + i] * y;
      if (n >= 3) {
        sum += a[2 * n + i] * z;
      }
      if (n == 4) {
        sum += a[12 + i] * w;
      }
      zxv_set(out, zxv_number(j + i), zxv_number(sum));
    }
  }
}

static zx_value matrix_op(zx_value captured, zx_value args) {
  zx_value self = u_at(captured, 0), e = u_get(self, "elements"), arg = u_at(args, 0);
  int op = u_int(captured, 1), n = u_int(captured, 2);
  if (op == MATRIX_INVERT && n == 3) {
    matrix3_invert(e);
    return self;
  }
  if (op == MATRIX_DET || op == MATRIX_INVERT) {
    double d = eliminate(e, n, op == MATRIX_INVERT);
    return op == MATRIX_DET ? zxv_number(d) : self;
  }
  if (op == MATRIX_CLONE) {
    zx_value copy = matrix(n, zxv_array());
    return zxv_call1(u_get(copy, "copy"), self);
  }
  if (op == MATRIX_MULTIPLY || op == MATRIX_PREMULTIPLY || op == MATRIX_PRODUCT) {
    zx_value left = op == MATRIX_MULTIPLY ? self : arg;
    zx_value right = op == MATRIX_PRODUCT    ? u_at(args, 1)
                     : op == MATRIX_MULTIPLY ? arg
                                             : self;
    matrix_product(e, u_get(left, "elements"), u_get(right, "elements"), n);
    return self;
  }
  if (op == MATRIX_TO && u_is_undefined(arg)) {
    arg = zxv_array();
  }
  for (int col = 0; col < n; col++) {
    for (int row = 0; row < n; row++) {
      int index = col * n + row;
      double value = row == col;
      if (op == MATRIX_TO) {
        zxv_set(arg, zxv_number(index + u_int(args, 1)), u_at(e, index));
        continue;
      }
      if (op == MATRIX_FROM) {
        value = u_at_number(arg, index + u_int(args, 1));
      }
      if (op == MATRIX_COPY) {
        value = u_at_number(u_get(arg, "elements"), index);
      }
      if (op == MATRIX_SET) {
        value = u_at_number(args, row * n + col);
      }
      if (op == MATRIX_SCALE) {
        value = u_at_number(e, index) * u_value_number(arg);
      }
      if (op == MATRIX_TRANSPOSE) {
        if (row <= col) {
          continue;
        }
        value = u_at_number(e, row * n + col);
        zxv_set(e, zxv_number(row * n + col), u_at(e, index));
      }
      if (op == MATRIX_TRANSLATION && col == n - 1 && row < n - 1) {
        const char *axis[] = {"x", "y", "z"};
        value = u_is_object(arg) ? u_num(arg, axis[row]) : u_at_number(args, row);
      }
      if (op == MATRIX_SCALING && row == col && row < n - 1) {
        value = u_at_number(args, row);
      }
      if (op >= MATRIX_ROTATE_X) {
        int axis = op - MATRIX_ROTATE_X, first = (axis + 1) % 3,
            second = (axis + 2) % 3;
        if (row == col && (row == first || row == second)) {
          value = cos(u_value_number(arg));
        }
        if (row == first && col == second) {
          value = -sin(u_value_number(arg));
        }
        if (col == first && row == second) {
          value = sin(u_value_number(arg));
        }
      }
      zxv_set(e, zxv_number(index), zxv_number(value));
    }
  }
  return op == MATRIX_TO ? arg : self;
}

/* Basis vectors occupy the first three rows of each storage column. */
static ZxMathVec3 basis_column(zx_value e, int index) {
  return zx_vec3(u_at_number(e, index), u_at_number(e, index + 1),
                 u_at_number(e, index + 2));
}

static double matrix_max_scale(zx_value e) {
  double max_sq = 0;
  for (int i = 0; i < 12; i += 4) {
    ZxMathVec3 column = basis_column(e, i);
    double square = zx_vec3_dot(column, column);
    if (isnan(square)) {
      return square;
    }
    max_sq = fmax(max_sq, square);
  }
  return sqrt(max_sq);
}

enum {
  MAT_EQUAL,
  MAT_BASIS,
  MAT_FROM4,
  MAT_NORMAL,
  MAT_TRANSPOSE_TO,
  MAT_UV,
  MAT_PRESCALE,
  MAT_PREROTATE,
  MAT_PRETRANSLATE,
  MAT_FROM3,
  MAT_COPY_POSITION,
  MAT_POSITION,
  MAT_MAKE_BASIS,
  MAT_AXIS_SCALE,
  MAT_MAX_SCALE,
  MAT_SHEAR,
  MAT_ROTATION,
  MAT_LOOK_AT,
  MAT_PERSPECTIVE,
  MAT_ORTHOGRAPHIC,
  MAT_AXIS_ANGLE,
  MAT_QUATERNION,
  MAT_COMPOSE,
  MAT_DECOMPOSE,
  MAT_EULER
};

#include "rotation_basis.h"
#include "euler_basis.h"

static zx_value matrix_extra(zx_value capture, zx_value args) {
  zx_value self = u_at(capture, 0), e = u_get(self, "elements"), first = u_at(args, 0);
  int op = u_int(capture, 1), n = u_int(capture, 2);
  const char *axis[] = {"x", "y", "z"};
  if (op == MAT_EULER) {
    euler_matrix(self, first);
    return self;
  }
  if (op == MAT_DECOMPOSE) {
    split_basis(self, args);
    return self;
  }
  if (op == MAT_AXIS_ANGLE) {
    XYZ axis3 = coord(first);
    double x = axis3.x, y = axis3.y, z = axis3.z, angle = u_at_number(args, 1),
           c = cos(angle), s = sin(angle), t = 1 - c;
    double values[] = {t * x * x + c,
                       t * x * y + s * z,
                       t * x * z - s * y,
                       0,
                       t * x * y - s * z,
                       t * y * y + c,
                       t * y * z + s * x,
                       0,
                       t * x * z + s * y,
                       t * y * z - s * x,
                       t * z * z + c,
                       0,
                       0,
                       0,
                       0,
                       1};
    fill4(self, values);
    return self;
  }
  if (op == MAT_QUATERNION || op == MAT_COMPOSE) {
    zx_value rotation = op == MAT_COMPOSE ? u_at(args, 1) : first;
    double q[] = {u_num(rotation, "x"), u_num(rotation, "y"), u_num(rotation, "z"),
                  u_num(rotation, "w")};
    compose_basis(self, op == MAT_COMPOSE ? coord(first) : xyz(0, 0, 0), q,
                  op == MAT_COMPOSE ? coord(u_at(args, 2)) : xyz(1, 1, 1));
    return self;
  }
  if (op == MAT_EQUAL) {
    zx_value other = u_get(first, "elements");
    for (int i = 0; i < n * n; i++) {
      if (u_at_number(e, i) != u_at_number(other, i)) {
        return zxv_boolean(0);
      }
    }
    return zxv_boolean(1);
  }
  if (op == MAT_BASIS) {
    for (int i = 0; i < 3; i++) {
      const char *method = n == 3 ? "setFromMatrix3Column" : "setFromMatrixColumn";
      zxv_call2(u_get(u_at(args, i), method), self, zxv_number(i));
    }
  } else if (op == MAT_FROM4 || op == MAT_NORMAL || op == MAT_FROM3) {
    zx_value other = u_get(first, "elements");
    if (n == 4) {
      zxv_method0(self, "identity");
    }
    for (int i = 0; i < 9; i++) {
      zxv_set(e, zxv_number(i + (n == 4 ? i / 3 : 0)),
              u_at(other, i + (n == 3 ? i / 3 : 0)));
    }
    if (op == MAT_NORMAL) {
      matrix3_invert(e);
      zxv_method0(self, "transpose");
    }
  } else if (op == MAT_TRANSPOSE_TO) {
    for (int i = 0; i < 9; i++) {
      zxv_set(first, zxv_number(i), u_at(e, (i % 3) * 3 + i / 3));
    }
  } else if (op == MAT_UV) {
    double tx = u_at_number(args, 0), ty = u_at_number(args, 1),
           sx = u_at_number(args, 2), sy = u_at_number(args, 3),
           angle = u_at_number(args, 4), cx = u_at_number(args, 5),
           cy = u_at_number(args, 6);
    double c = cos(angle), s = sin(angle);
    zxv_invoke(u_get(self, "set"), zxv_number(sx * c), zxv_number(sx * s),
               zxv_number(-sx * (c * cx + s * cy) + cx + tx), zxv_number(-sy * s),
               zxv_number(sy * c), zxv_number(-sy * (-s * cx + c * cy) + cy + ty),
               zxv_number(0), zxv_number(0), zxv_number(1));
  } else if (op == MAT_PRESCALE || op == MAT_PREROTATE || op == MAT_PRETRANSLATE) {
    zx_value operation = matrix(3, zxv_array());
    if (op == MAT_PREROTATE) {
      zxv_method1(operation, "makeRotation", zxv_number(-u_value_number(first)));
    } else {
      zxv_call(u_get(operation, op == MAT_PRESCALE ? "makeScale" : "makeTranslation"),
               args);
    }
    zxv_method1(self, "premultiply", operation);
  } else if (op == MAT_COPY_POSITION || op == MAT_POSITION) {
    for (int i = 0; i < 3; i++) {
      zx_value value = op == MAT_COPY_POSITION ? u_at(u_get(first, "elements"), 12 + i)
                       : zxv_truth(u_get(first, "isVector3")) ? u_get(first, axis[i])
                                                              : u_at(args, i);
      zxv_set(e, zxv_number(12 + i), value);
    }
  } else if (op == MAT_MAKE_BASIS) {
    zxv_method0(self, "identity");
    for (int i = 0; i < 3; i++) {
      for (int j = 0; j < 3; j++) {
        zxv_set(e, zxv_number(4 * i + j), u_get(u_at(args, i), axis[j]));
      }
    }
  } else if (op == MAT_AXIS_SCALE) {
    for (int i = 0; i < 12; i++) {
      zxv_set(e, zxv_number(i),
              zxv_number(u_num(first, axis[i / 4]) * u_at_number(e, i)));
    }
  } else if (op == MAT_MAX_SCALE) {
    return zxv_number(matrix_max_scale(e));
  } else if (op == MAT_SHEAR) {
    zxv_method0(self, "identity");
    int indices[] = {1, 2, 4, 6, 8, 9};
    for (int i = 0; i < 6; i++) {
      zxv_set(e, zxv_number(indices[i]), u_at(args, i));
    }
  } else if (op == MAT_PERSPECTIVE || op == MAT_ORTHOGRAPHIC) {
    matrix_projection(self, op == MAT_ORTHOGRAPHIC, u_at_number(args, 0),
                      u_at_number(args, 1), u_at_number(args, 2), u_at_number(args, 3),
                      u_at_number(args, 4), u_at_number(args, 5), u_at(args, 6),
                      zxv_truth(u_at(args, 7)));
  } else if (op == MAT_LOOK_AT) {
    XYZ axes[3];
    world_look_axes(coord(first), coord(u_at(args, 1)), coord(u_at(args, 2)), &axes[0],
                    &axes[1], &axes[2]);
    for (int i = 0; i < 3; i++) {
      zxv_set(e, zxv_number(4 * i), zxv_number(axes[i].x));
      zxv_set(e, zxv_number(4 * i + 1), zxv_number(axes[i].y));
      zxv_set(e, zxv_number(4 * i + 2), zxv_number(axes[i].z));
    }
  } else if (op == MAT_ROTATION) {
    zx_value other = u_get(first, "elements");
    for (int i = 0; i < 12; i += 4) {
      double inv = 1 / zx_vec3_length(basis_column(other, i));
      for (int j = 0; j < 3; j++) {
        zxv_set(e, zxv_number(i + j), zxv_number(u_at_number(other, i + j) * inv));
      }
      zxv_set(e, zxv_number(i + 3), zxv_number(0));
    }
    for (int i = 12; i < 16; i++) {
      zxv_set(e, zxv_number(i), zxv_number(i == 15));
    }
  }
  return self;
}

static zx_value matrix(int n, zx_value args) {
  zx_value obj = zxv_record("elements", zxv_array());
  u_set(obj, n == 2 ? "isMatrix2" : n == 3 ? "isMatrix3" : "isMatrix4", zxv_boolean(1));
  const char *names[] = {"identity",
                         "set",
                         "fromArray",
                         "toArray",
                         "copy",
                         "clone",
                         "multiply",
                         "premultiply",
                         "multiplyMatrices",
                         "multiplyScalar",
                         "transpose",
                         "determinant",
                         "invert",
                         "makeTranslation",
                         "makeScale",
                         "makeRotationX",
                         "makeRotationY",
                         "makeRotationZ"};
  for (int i = 0; i <= MATRIX_ROTATE_Z; i++) {
    u_set(obj, names[i], u_bind(matrix_op, obj, i, n));
  }
  if (n == 3) {
    u_set(obj, "makeRotation", u_get(obj, "makeRotationZ"));
  }
  if (n >= 3) {
    const char *extra[] = {"equals",
                           "extractBasis",
                           "setFromMatrix4",
                           "getNormalMatrix",
                           "transposeIntoArray",
                           "setUvTransform",
                           "scale",
                           "rotate",
                           "translate",
                           "setFromMatrix3",
                           "copyPosition",
                           "setPosition",
                           "makeBasis",
                           "scale",
                           "getMaxScaleOnAxis",
                           "makeShear",
                           "extractRotation",
                           "lookAt",
                           "makePerspective",
                           "makeOrthographic",
                           "makeRotationAxis",
                           "makeRotationFromQuaternion",
                           "compose",
                           "decompose",
                           "makeRotationFromEuler"};
    for (int i = 0; i <= MAT_EULER; i++) {
      if (i <= MAT_BASIS || (n == 3 ? i < MAT_FROM3 : i >= MAT_FROM3)) {
        u_set(obj, extra[i], u_bind(matrix_extra, obj, i, n));
      }
    }
  }
  return zxv_call(u_get(obj, u_length(args) ? "set" : "identity"), args);
}
#endif
