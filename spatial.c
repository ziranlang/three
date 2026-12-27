#include "core.h"
#include "space.h"
#include "matrices.h"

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

static zx_value triangle_op(zx_value c, zx_value args) {
  zx_value self = u_at(c, 0), arg = u_at(args, 0);
  int op = u_int(c, 1);
  XYZ a = field3(self, "a"), b = field3(self, "b"), d = field3(self, "c"),
      e = minus3(b, a), f = minus3(d, a), n = cross3(e, f);
  if (op == 0) {
    return zxv_number(len3(n) * .5);
  }
  if (op == 1) {
    return put3(arg, unit3(n));
  }
  if (op == 2) {
    return put3(arg, scale3(plus3(a, plus3(b, d)), 1. / 3));
  }
  XYZ q = minus3(coord(arg), a);
  double ee = dot3(e, e), ef = dot3(e, f), ff = dot3(f, f), eq = dot3(e, q),
         fq = dot3(f, q), det = ee * ff - ef * ef;
  if (!det) {
    return op == 3 ? zxv_boolean(0) : zxv_null();
  }
  double v = (ff * eq - ef * fq) / det, w = (ee * fq - ef * eq) / det;
  return op == 3 ? zxv_boolean(v >= 0 && w >= 0 && v + w <= 1)
                 : put3(u_at(args, 1), xyz(1 - v - w, v, w));
}

/* Extract inward-facing half spaces from column-major clip matrices. */
static void projection_planes(zx_value planes, zx_value m, int system, int reverse) {
  for (int i = 0; i < 6; i++) {
    double a[4], sign = (i == 0 || i == 3 || i == 4) ? -1 : 1;
    int depthOnly = (i == 4 && reverse) || (i == 5 && !reverse && system == 2001);
    if (i == 5 && reverse) {
      sign = -1;
    }
    for (int j = 0; j < 4; j++) {
      double v = u_at_number(m, 4 * j + i / 2);
      a[j] = depthOnly ? v : u_at_number(m, 4 * j + 3) + sign * v;
    }
    XYZ n = xyz(a[0], a[1], a[2]);
    double size = len3(n);
    zx_value p = u_at(planes, i);
    put3(u_get(p, "normal"), unit3(n));
    u_number(p, "constant", a[3] / size);
  }
}

static int visible_in(zx_value planes, int op, zx_value item) {
  for (int i = 0; i < 6; i++) {
    zx_value p = u_at(planes, i);
    XYZ v;
    if (op == 1) {
      v = coord(item);
    } else if (op == 2) {
      v = field3(item, "center");
    } else {
      XYZ low = field3(item, "min"), high = field3(item, "max"),
          n = field3(p, "normal");
      v = xyz(n.x > 0 ? high.x : low.x, n.y > 0 ? high.y : low.y,
              n.z > 0 ? high.z : low.z);
    }
    if (plane_distance(p, v) < (op == 2 ? -u_num(item, "radius") : 0)) {
      return 0;
    }
  }
  return 1;
}

static zx_value frustum_op(zx_value c, zx_value args) {
  zx_value self = u_at(c, 0), arg = u_at(args, 0), planes = u_get(self, "planes");
  int op = u_int(c, 1);
  if (!op) {
    projection_planes(planes, u_get(arg, "elements"), u_int(args, 1),
                      zxv_truth(u_at(args, 2)));
    return self;
  }
  if (u_int(c, 2) == FRUSTUM) {
    return zxv_boolean(visible_in(planes, op, arg));
  }
  zx_value array = u_at(args, 1);
  if (!u_is_object(array)) {
    return zxv_boolean(0);
  }
  zx_value cameras = u_get(array, "cameras"), elements = zxv_array();
  for (size_t i = 0; i < u_length(cameras); i++) {
    zx_value cam = u_at(cameras, i);
    matrix_product(elements, u_get(u_get(cam, "projectionMatrix"), "elements"),
                   u_get(u_get(cam, "matrixWorldInverse"), "elements"), 4);
    projection_planes(planes, elements, (int)u_num(cam, "coordinateSystem"),
                      zxv_truth(u_get(cam, "reversedDepth")));
    if (visible_in(planes, op, arg)) {
      return zxv_boolean(1);
    }
  }
  return zxv_boolean(0);
}

static zx_value harmonics_op(zx_value c, zx_value args) {
  zx_value self = u_at(c, 0), arg = u_at(args, 0), coeff = u_get(self, "coefficients");
  int op = u_int(c, 1);
  if (op == 0 || op == 1) {
    zx_value out = u_is_undefined(arg) ? zxv_array() : arg;
    int offset = u_int(args, 1);
    for (int i = 0; i < 9; i++) {
      zxv_call2(u_get(u_at(coeff, i), op ? "toArray" : "fromArray"), out,
                zxv_number(offset + 3 * i));
    }
    return op ? out : self;
  }
  if (op == 2 || op == 3) {
    for (int i = 0; i < 9; i++) {
      zxv_call1(u_get(u_at(coeff, i), "multiplyScalar"), op == 2 ? arg : zxv_number(0));
    }
    return self;
  }
  XYZ n = coord(arg), sum = xyz(0, 0, 0);
  double x = n.x, y = n.y, z = n.z;
  double l = op == 4 ? .488603 : 1.023328, q = op == 4 ? 1.092548 : .858086;
  double basis[] = {op == 4 ? .282095 : .886227,
                    l * y,
                    l * z,
                    l * x,
                    q * x * y,
                    q * y * z,
                    op == 4 ? .315392 * (3 * z * z - 1) : .743125 * z * z - .247708,
                    q * x * z,
                    .5 * q * (x * x - y * y)};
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
      const char *volume[] = {"setFromArray",     "setFromBufferAttribute",
                              "applyMatrix4",     "getBoundingSphere",
                              "intersectsSphere", "intersectsPlane",
                              "toJSON",           "fromJSON"};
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
  } else if (kind == PLANE3) {
    u_set(obj, "normal", given(args, 0, vec3(1, 0, 0)));
    u_set(obj, "constant", three_option(u_at(args, 1), 0));
    const char *names[] = {
        "normalize",    "negate",        "setFromNormalAndCoplanarPoint",
        "translate",    "coplanarPoint", "distanceToPoint",
        "projectPoint", "intersectLine", "clone",
        "copy"};
    bind_ops(obj, names, u_count(names), kind, plane_op);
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
  } else if (kind == TRIANGLE3) {
    u_set(obj, "a", given(args, 0, vec3(0, 0, 0)));
    u_set(obj, "b", given(args, 1, vec3(0, 0, 0)));
    u_set(obj, "c", given(args, 2, vec3(0, 0, 0)));
    const char *names[] = {"getArea", "getNormal", "getMidpoint", "containsPoint",
                           "getBarycoord"};
    bind_ops(obj, names, u_count(names), kind, triangle_op);
  } else if (kind == FRUSTUM || kind == FRUSTUMS) {
    zx_value planes = zxv_array();
    for (int i = 0; i < 6; i++) {
      u_push(planes, given(args, i, spatial_item(PLANE3, zxv_array())));
    }
    u_set(obj, "planes", planes);
    const char *names[] = {"setFromProjectionMatrix", "containsPoint",
                           "intersectsSphere", "intersectsBox"};
    bind_ops(obj, names, u_count(names), kind, frustum_op);
  } else if (kind == CASTER) {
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
    const char *names[] = {"fromArray", "toArray", "scale",
                           "zero",      "getAt",   "getIrradianceAt"};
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
  return api;
}
