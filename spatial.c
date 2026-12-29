#include "core.h"
#include "space.h"
#include "matrices.h"
#include "raycaster.h"

enum {
  BOX2,
  BOX3,
  SEGMENT,
  PLANE3,
  BALL,
  RAY3,
  TRIANGLE3,
  FRUSTUM,
  FRUSTUMS,
  CASTER,
  HARMONICS
};

static zx_value spatial_item(int kind, zx_value args);

static const char *spatial_name(int k) {
  const char *names[] = {"Box2",
                         "Box3",
                         "Line3",
                         "Plane",
                         "Sphere",
                         "Ray",
                         "Triangle",
                         "Frustum",
                         "FrustumArray",
                         "Raycaster",
                         "SphericalHarmonics3"};
  return names[k];
}

static zx_value given(zx_value args, int index, zx_value initial) {
  zx_value a = u_at(args, index);
  return u_is_undefined(a) ? initial : a;
}

static void bind_ops(zx_value obj, const char **names, int n, int kind,
                     zx_value (*op)(zx_value, zx_value)) {
  for (int i = 0; i < n; i++) {
    u_set(obj, names[i], u_bind(op, obj, i, kind));
  }
}

static void expand_bounds(zx_value box, zx_value p, int n) {
  const char *keys[] = {"x", "y", "z"};
  zx_value low = u_get(box, "min"), high = u_get(box, "max");
  for (int i = 0; i < n; i++) {
    double x = u_num(p, keys[i]);
    u_number(low, keys[i], fmin(x, u_num(low, keys[i])));
    u_number(high, keys[i], fmax(x, u_num(high, keys[i])));
  }
}

#include "bounds.h"

static zx_value box_op(zx_value c, zx_value args) {
  int op = u_int(c, 1), n = u_int(c, 2) == BOX2 ? 2 : 3;
  zx_value self = u_at(c, 0), arg = u_at(args, 0), lo = u_get(self, "min"),
           hi = u_get(self, "max");
  if (op == 0 || op == 1) {
    zxv_call1(u_get(lo, "setScalar"), zxv_number(INFINITY));
    zxv_call1(u_get(hi, "setScalar"), zxv_number(-INFINITY));
    if (op) {
      for (size_t i = 0; i < u_length(arg); i++) {
        expand_bounds(self, u_at(arg, i), n);
      }
    }
    return self;
  }
  if (op == 2) {
    expand_bounds(self, arg, n);
    return self;
  }
  XYZ a = coord(lo), b = coord(hi);
  int empty = b.x < a.x || b.y < a.y || b.z < a.z;
  if (op == 3) {
    return zxv_boolean(empty);
  }
  if (op == 4 || op == 5) {
    return put3(arg, empty     ? xyz(0, 0, 0)
                     : op == 4 ? scale3(plus3(a, b), .5)
                               : minus3(b, a));
  }
  if (op == 6) {
    XYZ l = field3(arg, "min"), h = field3(arg, "max");
    return zxv_boolean(l.x <= b.x && h.x >= a.x && l.y <= b.y && h.y >= a.y &&
                       l.z <= b.z && h.z >= a.z);
  }
  if (op == 7) {
    put3(lo, plus3(a, coord(arg)));
    put3(hi, plus3(b, coord(arg)));
    return self;
  }
  if (op == 8) {
    return spatial_item(u_int(c, 2), zxv_list(zxv_call0(u_get(lo, "clone")),
                                              zxv_call0(u_get(hi, "clone"))));
  }
  XYZ p = coord(arg), nearest = xyz(limit3(p.x, a.x, b.x), limit3(p.y, a.y, b.y),
                                    limit3(p.z, a.z, b.z));
  if (op == 9) {
    return zxv_boolean(!empty && p.x == nearest.x && p.y == nearest.y &&
                       p.z == nearest.z);
  }
  if (op == 10) {
    return put3(u_at(args, 1), nearest);
  }
  return zxv_number(len3(minus3(p, nearest)));
}

enum { SEG_SET, SEG_COPY, SEG_CLONE, SEG_EQUAL, SEG_TRANSFORM, SEG_DISTANCE };

static zx_value line_edit(zx_value capture, zx_value args) {
  zx_value self = u_at(capture, 0), arg = u_at(args, 0);
  int op = u_int(capture, 1);
  if (op == SEG_DISTANCE) {
    XYZ p = field3(self, "start"), q = field3(arg, "start"),
        u = minus3(field3(self, "end"), p), v = minus3(field3(arg, "end"), q),
        r = minus3(p, q);
    double a = dot3(u, u), b = dot3(u, v), c = dot3(u, r), e = dot3(v, v),
           f = dot3(v, r);
    double eps = 1e-8 * 1e-8, det = a * e - b * b, s = 0, t = 0;
    if (e <= eps) {
      if (a > eps) {
        s = limit3(-c / a, 0, 1);
      }
    } else {
      if (a > eps && det != 0) {
        s = limit3((b * f - c * e) / det, 0, 1);
      }
      t = (b * s + f) / e;
      if (t < 0 || t > 1) {
        t = limit3(t, 0, 1);
        if (a > eps) {
          s = limit3((b * t - c) / a, 0, 1);
        }
      }
    }
    XYZ second = plus3(q, scale3(v, t)), delta = minus3(plus3(p, scale3(u, s)), second);
    // r180 subtracts the second point in place in the first output.
    if (u_is_object(u_at(args, 1))) {
      put3(u_at(args, 1), delta);
    }
    if (u_is_object(u_at(args, 2))) {
      put3(u_at(args, 2), second);
    }
    return zxv_number(dot3(delta, delta));
  }
  if (op == SEG_CLONE) {
    return zxv_method1(spatial_item(SEGMENT, zxv_array()), "copy", self);
  }
  const char *fields[] = {"start", "end"};
  for (int i = 0; i < 2; i++) {
    zx_value v = u_get(self, fields[i]);
    if (op == SEG_TRANSFORM) {
      zxv_method1(v, "applyMatrix4", arg);
    } else if (op == SEG_EQUAL) {
      if (!zxv_truth(zxv_method1(v, "equals", u_get(arg, fields[i])))) {
        return zxv_boolean(0);
      }
    } else {
      zxv_method1(v, "copy", op == SEG_SET ? u_at(args, i) : u_get(arg, fields[i]));
    }
  }
  return op == SEG_EQUAL ? zxv_boolean(1) : self;
}

static zx_value line_op(zx_value c, zx_value args) {
  int op = u_int(c, 1);
  zx_value self = u_at(c, 0), arg = u_at(args, 0);
  XYZ a = field3(self, "start"), d = minus3(field3(self, "end"), a);
  if (op == 0) {
    return zxv_number(len3(d));
  }
  if (op == 1) {
    return zxv_number(dot3(d, d));
  }
  if (op == 2) {
    return put3(arg, d);
  }
  if (op == 3) {
    return put3(arg, plus3(a, scale3(d, .5)));
  }
  double t =
      op == 4 ? u_at_number(args, 0) : dot3(minus3(coord(arg), a), d) / dot3(d, d);
  if (op != 4 && zxv_truth(u_at(args, 1))) {
    t = limit3(t, 0, 1);
  }
  if (op == 5) {
    return zxv_number(t);
  }
  return put3(u_at(args, op == 4 ? 1 : 2), plus3(a, scale3(d, t)));
}

static double plane_distance(zx_value plane, XYZ point) {
  return dot3(field3(plane, "normal"), point) + u_num(plane, "constant");
}

/* Preserve the orientation used by Three for both planes and triangles. */
static XYZ face_cross(XYZ a, XYZ b, XYZ c) {
  return cross3(minus3(c, b), minus3(a, b));
}

enum {
  PL_SET,
  PL_COMPONENTS,
  PL_POINTS,
  PL_EQUAL,
  PL_DISTANCE,
  PL_LINE,
  PL_BOX,
  PL_SPHERE,
  PL_MATRIX
};

static zx_value plane_query(zx_value capture, zx_value args) {
  zx_value self = u_at(capture, 0), arg = u_at(args, 0), second = u_at(args, 1),
           normal = u_get(self, "normal");
  switch (u_int(capture, 1)) {
  case PL_SET:
    put3(normal, coord(arg));
    u_set(self, "constant", second);
    break;
  case PL_COMPONENTS:
    zxv_method3(normal, "set", arg, second, u_at(args, 2));
    u_set(self, "constant", u_at(args, 3));
    break;
  case PL_POINTS: {
    XYZ a = coord(arg), n = unit3(face_cross(a, coord(second), coord(u_at(args, 2))));
    put3(normal, n);
    u_number(self, "constant", -dot3(a, n));
    break;
  }
  case PL_EQUAL:
    return zxv_boolean(u_num(self, "constant") == u_num(arg, "constant") &&
                       zxv_truth(zxv_method1(normal, "equals", u_get(arg, "normal"))));
  case PL_DISTANCE:
    return zxv_number(plane_distance(self, field3(arg, "center")) -
                      u_num(arg, "radius"));
  case PL_LINE: {
    double a = plane_distance(self, field3(arg, "start")),
           b = plane_distance(self, field3(arg, "end"));
    return zxv_boolean((a < 0 && b > 0) || (a > 0 && b < 0));
  }
  case PL_BOX:
  case PL_SPHERE:
    return zxv_method1(arg, "intersectsPlane", self);
  case PL_MATRIX: {
    if (!zxv_truth(second)) {
      second = zxv_method1(matrix(3, zxv_array()), "getNormalMatrix", arg);
    }
    zx_value point = zxv_method1(self, "coplanarPoint", vec3(0, 0, 0));
    zxv_method1(point, "applyMatrix4", arg);
    zxv_method1(normal, "applyNormalMatrix", second);
    u_number(self, "constant", -dot3(coord(point), coord(normal)));
    break;
  }
  }
  return self;
}

static zx_value plane_op(zx_value c, zx_value args) {
  int op = u_int(c, 1);
  zx_value self = u_at(c, 0), arg = u_at(args, 0), normal = u_get(self, "normal");
  XYZ n = coord(normal);
  double k = u_num(self, "constant");
  if (op == 0 || op == 1) {
    double s = op ? -1 : 1 / len3(n);
    put3(normal, scale3(n, s));
    u_number(self, "constant", k * s);
    return self;
  }
  if (op == 2) {
    put3(normal, coord(arg));
    u_number(self, "constant", -dot3(coord(arg), coord(u_at(args, 1))));
    return self;
  }
  if (op == 3) {
    u_number(self, "constant", k - dot3(n, coord(arg)));
    return self;
  }
  if (op == 4) {
    return put3(arg, scale3(n, -k));
  }
  if (op == 5) {
    return zxv_number(plane_distance(self, coord(arg)));
  }
  if (op == 6) {
    return put3(u_at(args, 1),
                minus3(coord(arg), scale3(n, plane_distance(self, coord(arg)))));
  }
  if (op == 8) {
    return spatial_item(PLANE3, zxv_list(zxv_method0(normal, "clone"), zxv_number(k)));
  }
  if (op == 9) {
    put3(normal, field3(arg, "normal"));
    u_set(self, "constant", u_get(arg, "constant"));
    return self;
  }
  XYZ a = field3(arg, "start"), d = minus3(field3(arg, "end"), a);
  double denominator = dot3(n, d), distance = plane_distance(self, a);
  if (!denominator) {
    return !distance ? put3(u_at(args, 1), a) : zxv_null();
  }
  double t = -distance / denominator;
  return t < 0 || t > 1 ? zxv_null() : put3(u_at(args, 1), plus3(a, scale3(d, t)));
}

static zx_value sphere_op(zx_value c, zx_value args) {
  int op = u_int(c, 1);
  zx_value self = u_at(c, 0), arg = u_at(args, 0), center = u_get(self, "center");
  XYZ p = coord(center);
  double r = u_num(self, "radius");
  if (op == 0) {
    return zxv_boolean(r < 0);
  }
  if (op == 1) {
    return zxv_boolean(len3(minus3(field3(arg, "center"), p)) <=
                       r + u_num(arg, "radius"));
  }
  if (op == 2) {
    put3(center, plus3(p, coord(arg)));
    return self;
  }
  if (op == 3) {
    zx_value origin = u_at(args, 1);
    if (u_is_undefined(origin)) {
      zx_value box = spatial_item(BOX3, zxv_array());
      zxv_call1(u_get(box, "setFromPoints"), arg);
      zxv_call1(u_get(box, "getCenter"), center);
    } else {
      put3(center, coord(origin));
    }
    double radius = 0;
    for (size_t i = 0; i < u_length(arg); i++) {
      radius = fmax(radius, len3(minus3(coord(u_at(arg, i)), coord(center))));
    }
    u_number(self, "radius", radius);
    return self;
  }
  XYZ v = minus3(coord(arg), p);
  double d = len3(v);
  if (op == 4) {
    return zxv_boolean(d <= r);
  }
  if (op == 5) {
    return zxv_number(d - r);
  }
  if (op == 6) {
    return put3(u_at(args, 1), d > r ? plus3(p, scale3(unit3(v), r)) : coord(arg));
  }
  if (r < 0) {
    put3(center, coord(arg));
    u_number(self, "radius", 0);
  } else if (d > r) {
    double delta = (d - r) / 2;
    put3(center, plus3(p, scale3(v, delta / d)));
    u_number(self, "radius", r + delta);
  }
  return self;
}

enum {
  RAY_CLONE,
  RAY_COPY,
  RAY_EQUAL,
  RAY_RECAST,
  RAY_MATRIX,
  RAY_SQUARE,
  RAY_BOX,
  RAY_PLANE,
  RAY_SPHERE,
  RAY_TRIANGLE,
  RAY_SEGMENT
};

// Solve for the closest pair in centered segment coordinates. An endpoint
// or the ray origin becomes active when the unconstrained minimum is outside.
static zx_value ray_segment(XYZ start, XYZ dir, zx_value args) {
  XYZ a = coord(u_at(args, 0)), b = coord(u_at(args, 1)),
      center = scale3(plus3(a, b), .5), edge = minus3(b, a), axis = unit3(edge),
      delta = minus3(start, center);
  double extent = .5 * len3(edge), cross = -dot3(dir, axis), r = dot3(delta, dir),
         s = -dot3(delta, axis), c = dot3(delta, delta);
  double det = fabs(1 - cross * cross), x = cross * s - r, y = cross * r - s,
         limit = extent * det, distance;
  if (det > 0 && x >= 0 && fabs(y) <= limit) {
    x *= 1 / det;
    y *= 1 / det;
    distance = x * (x + cross * y + 2 * r) + y * (cross * x + y + 2 * s) + c;
  } else {
    if (det == 0) {
      y = cross > 0 ? -extent : extent;
      x = fmax(0, -(cross * y + r));
    } else if (y <= -limit || y > limit) {
      int behind = x < 0;
      y = y <= -limit ? -extent : extent;
      x = fmax(0, -(cross * y + r));
      if (behind && x == 0) {
        y = limit3(-s, -extent, extent);
      }
    } else {
      x = 0;
      y = limit3(-s, -extent, extent);
    }
    distance = -x * x + y * (y + 2 * s) + c;
  }
  if (zxv_truth(u_at(args, 2))) {
    put3(u_at(args, 2), plus3(start, scale3(dir, x)));
  }
  if (zxv_truth(u_at(args, 3))) {
    put3(u_at(args, 3), plus3(center, scale3(axis, y)));
  }
  return zxv_number(distance);
}

static zx_value ray_query(zx_value capture, zx_value args) {
  zx_value self = u_at(capture, 0), arg = u_at(args, 0), origin = u_get(self, "origin"),
           direction = u_get(self, "direction");
  switch (u_int(capture, 1)) {
  case RAY_SEGMENT:
    return ray_segment(coord(origin), coord(direction), args);
  case RAY_TRIANGLE: {
    XYZ a = coord(arg), ab = minus3(coord(u_at(args, 1)), a),
        ac = minus3(coord(u_at(args, 2)), a), normal = cross3(ab, ac);
    XYZ dir = coord(direction), start = coord(origin), delta = minus3(start, a);
    double det = dot3(dir, normal);
    if (det == 0 || (det > 0 && zxv_truth(u_at(args, 3)))) {
      return zxv_null();
    }
    double sign = det > 0 ? 1 : -1;
    double u = sign * dot3(dir, cross3(delta, ac)),
           v = sign * dot3(dir, cross3(ab, delta)), depth = -sign * dot3(delta, normal);
    if (u < 0 || v < 0 || u + v > fabs(det) || depth < 0) {
      return zxv_null();
    }
    return put3(u_at(args, 4), plus3(start, scale3(dir, depth / fabs(det))));
  }
  case RAY_CLONE:
    return zxv_method1(spatial_item(RAY3, zxv_array()), "copy", self);
  case RAY_COPY:
    return zxv_method2(self, "set", u_get(arg, "origin"), u_get(arg, "direction"));
  case RAY_EQUAL:
    return zxv_boolean(
        zxv_truth(zxv_method1(origin, "equals", u_get(arg, "origin"))) &&
        zxv_truth(zxv_method1(direction, "equals", u_get(arg, "direction"))));
  case RAY_RECAST:
    zxv_method2(self, "at", arg, origin);
    break;
  case RAY_MATRIX:
    zxv_method1(origin, "applyMatrix4", arg);
    zxv_method1(direction, "transformDirection", arg);
    break;
  case RAY_SQUARE: {
    XYZ p = coord(arg),
        closest = coord(zxv_method2(self, "closestPointToPoint", arg, vec3(0, 0, 0))),
        delta = minus3(p, closest);
    return zxv_number(dot3(delta, delta));
  }
  case RAY_BOX:
    return zxv_boolean(
        !u_is_null(zxv_method2(self, "intersectBox", arg, vec3(0, 0, 0))));
  case RAY_PLANE: {
    double k = plane_distance(arg, coord(origin));
    return zxv_boolean(k == 0 || k * dot3(field3(arg, "normal"), coord(direction)) < 0);
  }
  case RAY_SPHERE: {
    double radius = u_num(arg, "radius");
    return zxv_boolean(
        radius >= 0 &&
        u_value_number(zxv_method1(self, "distanceSqToPoint", u_get(arg, "center"))) <=
            radius * radius);
  }
  }
  return self;
}

static zx_value ray_op(zx_value c, zx_value args) {
  zx_value obj = u_at(c, 0), arg = u_at(args, 0), target = u_at(args, 1),
           origin = u_get(obj, "origin"), direction = u_get(obj, "direction");
  int op = u_int(c, 1);
  XYZ a = coord(origin), v = coord(direction);
  if (op == 0) {
    put3(origin, coord(arg));
    put3(direction, coord(target));
    return obj;
  }
  if (op == 1) {
    put3(direction, unit3(minus3(coord(arg), a)));
    return obj;
  }
  double t = 0;
  if (op == 2) {
    t = u_at_number(args, 0);
  }
  if (op == 3 || op == 4) {
    XYZ p = coord(arg);
    t = fmax(0, dot3(minus3(p, a), v));
    if (op == 4) {
      return zxv_number(len3(minus3(p, plus3(a, scale3(v, t)))));
    }
  }
  if (op == 5 || op == 6) {
    double denom = dot3(field3(arg, "normal"), v), k = plane_distance(arg, a);
    if (!denom && k) {
      return zxv_null();
    }
    t = denom ? -k / denom : 0;
    if (t < 0) {
      return zxv_null();
    }
    if (op == 5) {
      return zxv_number(t);
    }
  }
  if (op == 7) {
    XYZ h = minus3(field3(arg, "center"), a);
    double along = dot3(h, v), r = u_num(arg, "radius"),
           s = r * r - dot3(h, h) + along * along;
    if (s < 0) {
      return zxv_null();
    }
    double d = sqrt(s);
    t = along - d;
    if (t < 0) {
      t = along + d;
    }
    if (t < 0) {
      return zxv_null();
    }
  }
  if (op == 8) {
    double low = -INFINITY, high = INFINITY;
    const char *axes[] = {"x", "y", "z"};
    for (int i = 0; i < 3; i++) {
      double x = u_num(origin, axes[i]), u = u_num(direction, axes[i]),
             l = u_num(u_get(arg, "min"), axes[i]) - x,
             h = u_num(u_get(arg, "max"), axes[i]) - x;
      if (!u) {
        if (l > 0 || h < 0) {
          return zxv_null();
        }
        continue;
      }
      low = fmax(low, fmin(l / u, h / u));
      high = fmin(high, fmax(l / u, h / u));
    }
    if (high < low || high < 0) {
      return zxv_null();
    }
    t = low >= 0 ? low : high;
  }
  return put3(target, plus3(a, scale3(v, t)));
}

#include "triangle.h"

#include "frustum.h"
#include "geometry_bounds.h"

enum {
  SH_READ,
  SH_WRITE,
  SH_SCALE,
  SH_ZERO,
  SH_LIGHT,
  SH_IRRADIANCE,
  SH_SET,
  SH_COPY,
  SH_CLONE,
  SH_EQUAL,
  SH_ADD,
  SH_SCALED,
  SH_LERP,
  SH_BASIS
};

static zx_value harmonics_op(zx_value c, zx_value args) {
  zx_value self = u_at(c, 0), arg = u_at(args, 0), coeff = u_get(self, "coefficients");
  int op = u_int(c, 1);
  if (op == SH_READ || op == SH_WRITE) {
    zx_value out = u_is_undefined(arg) ? zxv_array() : arg;
    int offset = u_int(args, 1);
    for (int i = 0; i < 9; i++) {
      zxv_call2(u_get(u_at(coeff, i), op ? "toArray" : "fromArray"), out,
                zxv_number(offset + 3 * i));
    }
    return op ? out : self;
  }
  if (op == SH_CLONE) {
    return zxv_method1(spatial_item(HARMONICS, zxv_array()), "copy", self);
  }
  if (op == SH_SCALE || op == SH_ZERO || (op >= SH_SET && op <= SH_LERP)) {
    zx_value source = op == SH_SET    ? arg
                      : op >= SH_COPY ? u_get(arg, "coefficients")
                                      : zxv_undefined();
    for (int i = 0; i < 9; i++) {
      zx_value v = u_at(coeff, i);
      if (op == SH_SCALE || op == SH_ZERO) {
        zxv_call1(u_get(v, op == SH_SCALE ? "multiplyScalar" : "setScalar"),
                  op == SH_SCALE ? arg : zxv_number(0));
      } else if (op == SH_EQUAL) {
        if (!zxv_truth(zxv_method1(v, "equals", u_at(source, i)))) {
          return zxv_boolean(0);
        }
      } else if (op == SH_SCALED || op == SH_LERP) {
        zxv_call2(u_get(v, op == SH_LERP ? "lerp" : "addScaledVector"), u_at(source, i),
                  u_at(args, 1));
      } else {
        zxv_call1(u_get(v, op == SH_ADD ? "add" : "copy"), u_at(source, i));
      }
    }
    return op == SH_EQUAL ? zxv_boolean(1) : self;
  }
  XYZ n = coord(arg), sum = xyz(0, 0, 0);
  double x = n.x, y = n.y, z = n.z;
  double l = op != SH_IRRADIANCE ? .488603 : 1.023328,
         q = op != SH_IRRADIANCE ? 1.092548 : .858086;
  double basis[] = {op != SH_IRRADIANCE ? .282095 : .886227,
                    l * y,
                    l * z,
                    l * x,
                    q * x * y,
                    q * y * z,
                    op != SH_IRRADIANCE ? .315392 * (3 * z * z - 1)
                                        : .743125 * z * z - .247708,
                    q * x * z,
                    .5 * q * (x * x - y * y)};
  if (op == SH_BASIS) {
    for (int i = 0; i < 9; i++) {
      zxv_set(u_at(args, 1), zxv_number(i), zxv_number(basis[i]));
    }
    return zxv_undefined();
  }
  for (int i = 0; i < 9; i++) {
    sum = plus3(sum, scale3(coord(u_at(coeff, i)), basis[i]));
  }
  return put3(u_at(args, 1), sum);
}

static zx_value cast_camera(zx_value self, zx_value args) {
  zx_value pos = u_at(args, 0), cam = u_at(args, 1), ray = u_get(self, "ray"),
           origin = u_get(ray, "origin"), dir = u_get(ray, "direction");
  zx_value world = u_get(cam, "matrixWorld"), e = u_get(world, "elements"),
           inv = u_get(cam, "projectionMatrixInverse");
  int ortho = zxv_truth(u_get(cam, "isOrthographicCamera"));
  if (!ortho && !zxv_truth(u_get(cam, "isPerspectiveCamera"))) {
    zxv_throw(zxv_string("Expected a perspective or orthographic camera"));
  }
  double n = u_num(cam, "near"), f = u_num(cam, "far");
  zx_value point = ortho ? origin : dir;
  put3(point, xyz(u_num(pos, "x"), u_num(pos, "y"), ortho ? (n + f) / (n - f) : .5));
  zxv_call1(u_get(point, "applyMatrix4"), inv);
  zxv_call1(u_get(point, "applyMatrix4"), world);
  if (ortho) {
    put3(dir, unit3(xyz(-u_at_number(e, 8), -u_at_number(e, 9), -u_at_number(e, 10))));
  } else {
    put3(origin, xyz(u_at_number(e, 12), u_at_number(e, 13), u_at_number(e, 14)));
    put3(dir, unit3(minus3(coord(dir), coord(origin))));
  }
  u_set(self, "camera", cam);
  return zxv_undefined();
}

static zx_value cast_op(zx_value self, zx_value args) {
  zxv_call2(u_get(u_get(self, "ray"), "set"), u_at(args, 0), u_at(args, 1));
  return zxv_undefined();
}

static zx_value spatial_item(int kind, zx_value args) {
  zx_value obj = zxv_object();
  zxv_set(obj, zxv_concat(zxv_string("is"), zxv_string(spatial_name(kind))),
          zxv_boolean(1));
  if (kind == BOX2 || kind == BOX3) {
    int n = kind == BOX2 ? 2 : 3;
    u_set(obj, "min", given(args, 0, vector(n, INFINITY, INFINITY, INFINITY, 0)));
    u_set(obj, "max", given(args, 1, vector(n, -INFINITY, -INFINITY, -INFINITY, 0)));
    const char *names[] = {"makeEmpty",     "setFromPoints", "expandByPoint",
                           "isEmpty",       "getCenter",     "getSize",
                           "intersectsBox", "translate",     "clone",
                           "containsPoint", "clampPoint",    "distanceToPoint"};
    bind_ops(obj, names, u_count(names), kind, box_op);
    const char *shared[] = {"set",
                            "copy",
                            "equals",
                            "containsBox",
                            "setFromCenterAndSize",
                            "expandByVector",
                            "expandByScalar",
                            "getParameter",
                            "union",
                            "intersect"};
    bind_ops(obj, shared, u_count(shared), kind, bounds_op);
    if (kind == BOX3) {
      u_set(obj, "setFromObject", u_bind(object_bounds, obj, 1, 0));
      u_set(obj, "expandByObject", u_bind(object_bounds, obj, 0, 0));
      const char *volume[] = {"setFromArray",
                              "setFromBufferAttribute",
                              "applyMatrix4",
                              "getBoundingSphere",
                              "intersectsSphere",
                              "intersectsPlane",
                              "toJSON",
                              "fromJSON",
                              "intersectsTriangle"};
      bind_ops(obj, volume, u_count(volume), kind, volume_op);
    }
  } else if (kind == SEGMENT) {
    u_set(obj, "start", given(args, 0, vec3(0, 0, 0)));
    u_set(obj, "end", given(args, 1, vec3(0, 0, 0)));
    const char *names[] = {
        "distance",           "distanceSq", "delta",
        "getCenter",          "at",         "closestPointToPointParameter",
        "closestPointToPoint"};
    bind_ops(obj, names, u_count(names), kind, line_op);
    const char *edit[] = {"set",    "copy",         "clone",
                          "equals", "applyMatrix4", "distanceSqToLine3"};
    bind_ops(obj, edit, u_count(edit), kind, line_edit);
  } else if (kind == PLANE3) {
    u_set(obj, "normal", given(args, 0, vec3(1, 0, 0)));
    u_set(obj, "constant", three_option(u_at(args, 1), 0));
    const char *names[] = {
        "normalize",    "negate",        "setFromNormalAndCoplanarPoint",
        "translate",    "coplanarPoint", "distanceToPoint",
        "projectPoint", "intersectLine", "clone",
        "copy"};
    bind_ops(obj, names, u_count(names), kind, plane_op);
    const char *queries[] = {
        "set",           "setComponents",    "setFromCoplanarPoints",
        "equals",        "distanceToSphere", "intersectsLine",
        "intersectsBox", "intersectsSphere", "applyMatrix4"};
    bind_ops(obj, queries, u_count(queries), kind, plane_query);
  } else if (kind == BALL) {
    u_set(obj, "center", given(args, 0, vec3(0, 0, 0)));
    u_set(obj, "radius", three_option(u_at(args, 1), -1));
    const char *names[] = {"isEmpty",       "intersectsSphere", "translate",
                           "setFromPoints", "containsPoint",    "distanceToPoint",
                           "clampPoint",    "expandByPoint"};
    bind_ops(obj, names, u_count(names), kind, sphere_op);
    const char *bounds[] = {
        "set",    "copy",           "equals",        "clone",           "makeEmpty",
        "union",  "getBoundingBox", "intersectsBox", "intersectsPlane", "applyMatrix4",
        "toJSON", "fromJSON"};
    bind_ops(obj, bounds, u_count(bounds), kind, ball_bounds);
  } else if (kind == RAY3) {
    u_set(obj, "origin", given(args, 0, vec3(0, 0, 0)));
    u_set(obj, "direction", given(args, 1, vec3(0, 0, -1)));
    const char *names[] = {"set",
                           "lookAt",
                           "at",
                           "closestPointToPoint",
                           "distanceToPoint",
                           "distanceToPlane",
                           "intersectPlane",
                           "intersectSphere",
                           "intersectBox"};
    bind_ops(obj, names, u_count(names), kind, ray_op);
    const char *queries[] = {"clone",
                             "copy",
                             "equals",
                             "recast",
                             "applyMatrix4",
                             "distanceSqToPoint",
                             "intersectsBox",
                             "intersectsPlane",
                             "intersectsSphere",
                             "intersectTriangle",
                             "distanceSqToSegment"};
    bind_ops(obj, queries, u_count(queries), kind, ray_query);
  } else if (kind == TRIANGLE3) {
    u_set(obj, "a", given(args, 0, vec3(0, 0, 0)));
    u_set(obj, "b", given(args, 1, vec3(0, 0, 0)));
    u_set(obj, "c", given(args, 2, vec3(0, 0, 0)));
    triangle_methods(obj, 0);
  } else if (kind == FRUSTUM || kind == FRUSTUMS) {
    zx_value planes = zxv_array();
    for (int i = 0; i < 6; i++) {
      u_push(planes, given(args, i, spatial_item(PLANE3, zxv_array())));
    }
    u_set(obj, "planes", planes);
    const char *names[] = {"setFromProjectionMatrix",
                           "containsPoint",
                           "intersectsSphere",
                           "intersectsBox",
                           "intersectsObject",
                           "intersectsSprite",
                           "clone",
                           "set",
                           "copy"};
    if (kind == FRUSTUMS) {
      u_number(obj, "coordinateSystem", 2000);
    }
    for (int i = kind == FRUSTUMS ? FR_POINT : FR_PROJECTION;
         i <= (kind == FRUSTUMS ? FR_CLONE : FR_COPY); i++) {
      u_set(obj, names[i], u_bind(frustum_op, obj, i, kind));
    }
  } else if (kind == CASTER) {
    bind_cast_queries(obj);
    u_set(obj, "ray", spatial_item(RAY3, args));
    u_set(obj, "layers", make_layers());
    u_set(obj, "near", three_option(u_at(args, 2), 0));
    u_set(obj, "far", three_option(u_at(args, 3), INFINITY));
    u_set(obj, "set", zxv_bind(cast_op, obj));
    u_set(obj, "camera", zxv_null());
    u_set(obj, "setFromCamera", zxv_bind(cast_camera, obj));
  } else if (kind == HARMONICS) {
    zx_value coeff = zxv_array();
    for (int i = 0; i < 9; i++) {
      u_push(coeff, vec3(0, 0, 0));
    }
    u_set(obj, "coefficients", coeff);
    const char *names[] = {"fromArray", "toArray",         "scale", "zero",
                           "getAt",     "getIrradianceAt", "set",   "copy",
                           "clone",     "equals",          "add",   "addScaledSH",
                           "lerp"};
    bind_ops(obj, names, u_count(names), kind, harmonics_op);
  }
  return obj;
}

static zx_value constructor(zx_value type, zx_value args) {
  return spatial_item((int)zxv_as_number(type), args);
}

zx_value three_spatial(void) {
  zx_value api = zxv_object();
  for (int i = 0; i <= HARMONICS; i++) {
    u_set(api, spatial_name(i), zxv_bind(constructor, zxv_number(i)));
  }
  u_set(api, "attachGeometry", zxv_bind(attach_geometry, zxv_undefined()));
  triangle_methods(u_get(api, "Triangle"), 1);
  zx_value harmonics = u_get(api, "SphericalHarmonics3");
  u_set(harmonics, "getBasisAt", u_bind(harmonics_op, harmonics, SH_BASIS, HARMONICS));
  return api;
}
