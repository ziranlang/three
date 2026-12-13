#ifndef THREE_WORLD_H
#define THREE_WORLD_H
#include "space.h"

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

/* Object3D.lookAt orients a node in world space. Remove the parent's rotation
 * to get the local axes, as the native scene layout does. */
static void world_local(zx_value node, const double *parent, double *m) {
  XYZ p = field3(node, "position"), s = field3(node, "scale"), x, y, z;
  zx_value target = u_get(u_get(node, "props"), "lookAt");
  if (zxv_is_array(target)) {
    XYZ to =
        xyz(u_at_number(target, 0), u_at_number(target, 1), u_at_number(target, 2));
    XYZ up = u_is_object(u_get(node, "up")) ? field3(node, "up") : xyz(0, 1, 0);
    XYZ eye = world_point(parent, p), wx, wy, wz;
    int looks_back =
        zxv_truth(u_get(node, "isCamera")) || zxv_truth(u_get(node, "isLight"));
    if (looks_back) {
      world_look_axes(eye, to, up, &wx, &wy, &wz);
    } else {
      world_look_axes(to, eye, up, &wx, &wy, &wz);
    }
    XYZ px = unit3(world_column(parent, 0)), py = unit3(world_column(parent, 1)),
        pz = unit3(world_column(parent, 2));
    x = xyz(dot3(px, wx), dot3(py, wx), dot3(pz, wx));
    y = xyz(dot3(px, wy), dot3(py, wy), dot3(pz, wy));
    z = xyz(dot3(px, wz), dot3(py, wz), dot3(pz, wz));
  } else {
    world_euler_axes(field3(node, "rotation"), &x, &y, &z);
  }
  world_set_column(m, 0, scale3(x, s.x), 0);
  world_set_column(m, 1, scale3(y, s.y), 0);
  world_set_column(m, 2, scale3(z, s.z), 0);
  world_set_column(m, 3, p, 1);
}

static void world_matrix(zx_value node, double *m) {
  double parent[16], local[16];
  zx_value owner = u_get(node, "parent");
  if (u_is_object(owner)) {
    world_matrix(owner, parent);
  } else {
    world_identity(parent);
  }
  world_local(node, parent, local);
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

#endif
