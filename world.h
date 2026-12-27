#ifndef THREE_WORLD_H
#define THREE_WORLD_H
#include "space.h"
#include "matrices.h"

static void fill4(zx_value matrix4, const double *values) {
  zx_value elements = u_get(matrix4, "elements");
  for (int i = 0; i < 16; i++) {
    zxv_set(elements, zxv_number(i), zxv_number(values[i]));
  }
}

static void inverse4(zx_value target, zx_value source) {
  zxv_call1(u_get(target, "copy"), source);
  zxv_call0(u_get(target, "invert"));
}

static void read_matrix4(zx_value values, size_t offset, double *out) {
  for (int i = 0; i < 16; i++) {
    out[i] = u_at_number(values, offset + i);
  }
}

/* World transforms resolved on demand from the retained scene tree. Matrices
 * are column-major, as in Matrix4.elements. */

static void world_identity(double *m) {
  for (int i = 0; i < 16; i++) {
    m[i] = i % 5 == 0;
  }
}

static void world_multiply(double *out, const double *left, const double *right) {
  double product[16];
  for (int column = 0; column < 4; column++) {
    for (int row = 0; row < 4; row++) {
      double sum = 0;
      for (int k = 0; k < 4; k++) {
        sum += left[k * 4 + row] * right[column * 4 + k];
      }
      product[column * 4 + row] = sum;
    }
  }
  for (int i = 0; i < 16; i++) {
    out[i] = product[i];
  }
}

static XYZ world_column(const double *m, int column) {
  return xyz(m[column * 4], m[column * 4 + 1], m[column * 4 + 2]);
}

static void world_set_column(double *m, int column, XYZ value, double w) {
  m[column * 4] = value.x;
  m[column * 4 + 1] = value.y;
  m[column * 4 + 2] = value.z;
  m[column * 4 + 3] = w;
}

static XYZ world_point(const double *m, XYZ p) {
  return xyz(m[0] * p.x + m[4] * p.y + m[8] * p.z + m[12],
             m[1] * p.x + m[5] * p.y + m[9] * p.z + m[13],
             m[2] * p.x + m[6] * p.y + m[10] * p.z + m[14]);
}

static XYZ world_direction(const double *m, XYZ d) {
  return xyz(m[0] * d.x + m[4] * d.y + m[8] * d.z, m[1] * d.x + m[5] * d.y + m[9] * d.z,
             m[2] * d.x + m[6] * d.y + m[10] * d.z);
}

/* Rotation basis from XYZ Euler angles, the order Object3D.rotation uses. */
static void world_euler_axes(XYZ r, XYZ *x, XYZ *y, XYZ *z) {
  double a = cos(r.x), b = sin(r.x), c = cos(r.y), d = sin(r.y), e = cos(r.z),
         f = sin(r.z);
  *x = xyz(c * e, a * f + b * e * d, b * f - a * e * d);
  *y = xyz(-c * f, a * e - b * f * d, b * e + a * f * d);
  *z = xyz(d, -b * c, a * c);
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

static void world_local(zx_value node, double *m) {
  XYZ p = field3(node, "position"), s = field3(node, "scale"), x, y, z;
  world_euler_axes(field3(node, "rotation"), &x, &y, &z);
  world_set_column(m, 0, scale3(x, s.x), 0);
  world_set_column(m, 1, scale3(y, s.y), 0);
  world_set_column(m, 2, scale3(z, s.z), 0);
  world_set_column(m, 3, p, 1);
}

static void world_matrix(zx_value node, double *m) {
  double parent[16], local[16];
  if (zxv_equal(u_get(node, "matrixWorldAutoUpdate"), zxv_boolean(0))) {
    read_matrix4(u_get(u_get(node, "matrixWorld"), "elements"), 0, m);
    return;
  }
  zx_value owner = u_get(node, "parent");
  if (u_is_object(owner)) {
    world_matrix(owner, parent);
  } else {
    world_identity(parent);
  }
  if (zxv_equal(u_get(node, "matrixAutoUpdate"), zxv_boolean(0))) {
    read_matrix4(u_get(u_get(node, "matrix"), "elements"), 0, local);
  } else {
    world_local(node, local);
  }
  world_multiply(m, parent, local);
}

static double world_determinant3(const double *m) {
  return dot3(world_column(m, 0), cross3(world_column(m, 1), world_column(m, 2)));
}

/* Unit axes of a world matrix. A mirrored transform keeps a right-handed
 * basis by flipping X, the convention of Matrix4.decompose. */
static void world_axes(const double *m, XYZ *x, XYZ *y, XYZ *z) {
  *x = unit3(world_column(m, 0));
  *y = unit3(world_column(m, 1));
  *z = unit3(world_column(m, 2));
  if (world_determinant3(m) < 0) {
    *x = scale3(*x, -1);
  }
}

static XYZ world_scale(const double *m) {
  XYZ scale =
      xyz(len3(world_column(m, 0)), len3(world_column(m, 1)), len3(world_column(m, 2)));
  if (world_determinant3(m) < 0) {
    scale.x = -scale.x;
  }
  return scale;
}

static XYZ world_rotation(const double *m) {
  XYZ x, y, z;
  world_axes(m, &x, &y, &z);
  /* Invert the XYZ Euler basis, fixing roll at the singularity. */
  XYZ rotation = xyz(0, asin(limit3(z.x, -1, 1)), 0);
  if (fabs(z.x) < .9999999) {
    rotation.x = atan2(-z.y, z.z);
    rotation.z = atan2(-y.x, x.x);
  } else {
    rotation.x = atan2(y.z, y.y);
  }
  return rotation;
}

static void world_decompose(zx_value node, const double *m) {
  put3(u_get(node, "position"), world_column(m, 3));
  put3(u_get(node, "scale"), world_scale(m));
  put3(u_get(node, "rotation"), world_rotation(m));
}
#endif
