#ifndef THREE_MATRICES_H
#define THREE_MATRICES_H
#include "../ui/components.h"
#include "../math/ziran_vector3.h"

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
  double product[16];
  for (int i = 0; i < n; i++) {
    for (int j = 0; j < n; j++) {
      double sum = 0;
      for (int k = 0; k < n; k++) {
        sum += u_at_number(left, k * n + i) * u_at_number(right, j * n + k);
      }
      product[j * n + i] = sum;
    }
  }
  for (int k = 0; k < n * n; k++) {
    zxv_set(out, zxv_number(k), zxv_number(product[k]));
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
  return zxv_call(u_get(obj, u_length(args) ? "set" : "identity"), args);
}
#endif
