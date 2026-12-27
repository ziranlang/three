#ifndef THREE_SOLIDS_H
#define THREE_SOLIDS_H
#include "space.h"
#include "core.h"
#define TAU3 6.2831853071795864769

enum {
  POLY,
  TETRA,
  OCTA,
  ICOSA,
  DODECA,
  LATHE,
  CAPSULE,
  TORUS,
  KNOT,
  TUBE,
  EDGES,
  WIRE
};

typedef struct {
  zx_value points, normals, uv, index;
} SurfaceData;

static const char *solid_name(int k) {
  const char *names[] = {
      "PolyhedronGeometry",  "TetrahedronGeometry",  "OctahedronGeometry",
      "IcosahedronGeometry", "DodecahedronGeometry", "LatheGeometry",
      "CapsuleGeometry",     "TorusGeometry",        "TorusKnotGeometry",
      "TubeGeometry",        "EdgesGeometry",        "WireframeGeometry"};
  return names[k];
}

static double argument(zx_value args, int i, double init) {
  return u_value_number(three_option(u_at(args, i), init));
}

static void push_xyz(zx_value out, XYZ v) {
  u_push(out, zxv_number(v.x));
  u_push(out, zxv_number(v.y));
  u_push(out, zxv_number(v.z));
}

static XYZ array_xyz(zx_value in, int index) {
  return xyz(u_at_number(in, index * 3), u_at_number(in, index * 3 + 1),
             u_at_number(in, index * 3 + 2));
}

static void vertex3(SurfaceData s, XYZ point, XYZ normal, double u, double v) {
  push_xyz(s.points, point);
  push_xyz(s.normals, normal);
  u_push(s.uv, zxv_number(u));
  u_push(s.uv, zxv_number(v));
}

static void grid_faces(SurfaceData s, int rows, int cols, int orientation) {
  for (int i = 0; i < rows; i++) {
    for (int j = 0; j < cols; j++) {
      int a = i * (cols + 1) + j, b = a + cols + 1, c = b + 1, d = a + 1;
      if (orientation == 1) {
        int t = b;
        b = a;
        a = t;
        t = d;
        d = c;
        c = t;
      }
      if (orientation == 2) {
        int t = b;
        b = d;
        d = t;
      }
      push_xyz(s.index, xyz(a, b, d));
      push_xyz(s.index, xyz(b, c, d));
    }
  }
}

static void polygon_face(SurfaceData s, XYZ a, XYZ b, XYZ c, double radius,
                         int smooth) {
  XYZ pts[] = {unit3(a), unit3(b), unit3(c)};
  XYZ normal = unit3(cross3(minus3(pts[1], pts[0]), minus3(pts[2], pts[0])));
  double us[3], lo = 1, hi = 0;
  for (int i = 0; i < 3; i++) {
    us[i] = atan2(pts[i].z, -pts[i].x) / TAU3 + .5;
    lo = fmin(lo, us[i]);
    hi = fmax(hi, us[i]);
  }
  for (int i = 0; i < 3; i++) {
    XYZ p = pts[i];
    double u = us[i];
    if (hi > .9 && lo < .1 && u < .2) {
      u++;
    }
    vertex3(s, scale3(p, radius), smooth ? p : normal, u,
            .5 + asin(limit3(p.y, -1, 1)) / (TAU3 / 2));
  }
}

static XYZ bary(XYZ a, XYZ b, XYZ c, int i, int j, int n) {
  return scale3(plus3(scale3(a, n - i - j), plus3(scale3(b, j), scale3(c, i))), 1. / n);
}

static void subdivide(SurfaceData s, XYZ a, XYZ b, XYZ c, double radius, int n) {
  for (int i = 0; i < n; i++) {
    for (int j = 0; j < n - i; j++) {
      XYZ p = bary(a, b, c, i, j + 1, n), q = bary(a, b, c, i + 1, j, n);
      polygon_face(s, p, q, bary(a, b, c, i, j, n), radius, n > 1);
      if (i + j + 1 < n) {
        polygon_face(s, p, bary(a, b, c, i + 1, j + 1, n), q, radius, n > 1);
      }
    }
  }
}

static void indexed_faces(SurfaceData s, const double *vertices, const int *indices,
                          size_t count, double radius, int n) {
  for (size_t i = 0; i < count; i += 3) {
    XYZ p[3];
    for (int j = 0; j < 3; j++) {
      int q = indices[i + j] * 3;
      p[j] = xyz(vertices[q], vertices[q + 1], vertices[q + 2]);
    }
    subdivide(s, p[0], p[1], p[2], radius, n);
  }
}

/* Platonic solid layouts from Three.js r180 (see THREE-LICENSE). */
static void poly_faces(SurfaceData s, int kind, zx_value args) {
  int offset = kind == POLY ? 2 : 0;
  double radius = argument(args, offset, 1);
  int n = 1 + (int)fmax(0, argument(args, offset + 1, 0));
  if (kind == POLY) {
    zx_value points = u_at(args, 0), indices = u_at(args, 1);
    for (size_t i = 0; i + 2 < u_length(indices); i += 3) {
      subdivide(s, array_xyz(points, u_int(indices, i)),
                array_xyz(points, u_int(indices, i + 1)),
                array_xyz(points, u_int(indices, i + 2)), radius, n);
    }
    return;
  }
  const double t = (1 + sqrt(5)) * .5, r = 1 / t;
  if (kind == TETRA) {
    const double vertices[] = {1, 1, 1, -1, -1, 1, -1, 1, -1, 1, -1, -1};
    const int indices[] = {2, 1, 0, 0, 3, 2, 1, 3, 0, 2, 3, 1};
    indexed_faces(s, vertices, indices, u_count(indices), radius, n);
  }
  if (kind == OCTA) {
    const double vertices[] = {1, 0, 0, -1, 0, 0, 0, 1, 0, 0, -1, 0, 0, 0, 1, 0, 0, -1};
    const int indices[] = {0, 2, 4, 0, 4, 3, 0, 3, 5, 0, 5, 2,
                           1, 2, 5, 1, 5, 3, 1, 3, 4, 1, 4, 2};
    indexed_faces(s, vertices, indices, u_count(indices), radius, n);
  }
  if (kind == ICOSA) {
    const double vertices[] = {-1, t,  0,  1, t, 0, -1, -t, 0,  1,  -t, 0,
                               0,  -1, t,  0, 1, t, 0,  -1, -t, 0,  1,  -t,
                               t,  0,  -1, t, 0, 1, -t, 0,  -1, -t, 0,  1};
    const int indices[] = {0, 11, 5, 0, 5,  1,  0,  1,  7,  0,  7, 10, 0, 10, 11,
                           1, 5,  9, 5, 11, 4,  11, 10, 2,  10, 7, 6,  7, 1,  8,
                           3, 9,  4, 3, 4,  2,  3,  2,  6,  3,  6, 8,  3, 8,  9,
                           4, 9,  5, 2, 4,  11, 6,  2,  10, 8,  6, 7,  9, 8,  1};
    indexed_faces(s, vertices, indices, u_count(indices), radius, n);
  }
  if (kind == DODECA) {
    const double vertices[] = {
        -1, -1, -1, -1, -1, 1,  -1, 1, -1, -1, 1,  1, 1,  -1, -1, 1, -1, 1,  1, 1,
        -1, 1,  1,  1,  0,  -r, -t, 0, -r, t,  0,  r, -t, 0,  r,  t, -r, -t, 0, -r,
        t,  0,  r,  -t, 0,  r,  t,  0, -t, 0,  -r, t, 0,  -r, -t, 0, r,  t,  0, r};
    const int indices[] = {
        3,  11, 7,  3,  7,  15, 3,  15, 13, 7,  19, 17, 7,  17, 6,  7,  6,  15,
        17, 4,  8,  17, 8,  10, 17, 10, 6,  8,  0,  16, 8,  16, 2,  8,  2,  10,
        0,  12, 1,  0,  1,  18, 0,  18, 16, 6,  10, 2,  6,  2,  13, 6,  13, 15,
        2,  16, 18, 2,  18, 3,  2,  3,  13, 18, 1,  9,  18, 9,  11, 18, 11, 3,
        4,  14, 12, 4,  12, 0,  4,  0,  8,  11, 9,  5,  11, 5,  19, 11, 19, 7,
        19, 5,  14, 19, 14, 4,  19, 4,  17, 1,  12, 14, 1,  14, 5,  1,  5,  9};
    indexed_faces(s, vertices, indices, u_count(indices), radius, n);
  }
}

static void lathe_faces(SurfaceData s, zx_value args) {
  zx_value pts = u_at(args, 0);
  if (u_is_undefined(pts)) {
    pts = zxv_list(vec2(0, -.5), vec2(.5, 0), vec2(0, .5));
  }
  int rows = (int)fmax(1, argument(args, 1, 12)), cols = (int)u_length(pts) - 1;
  double start = argument(args, 2, 0), arc = limit3(argument(args, 3, TAU3), 0, TAU3);
  if (cols < 1) {
    zxv_throw(zxv_string("LatheGeometry needs at least two profile points"));
  }
  for (int i = 0; i <= rows; i++) {
    double u = (double)i / rows, angle = start + u * arc, sn = sin(angle),
           cs = cos(angle);
    XYZ prev = xyz(0, 0, 0);
    for (int j = 0; j <= cols; j++) {
      XYZ p = coord(u_at(pts, j)), next = prev;
      if (j < cols) {
        XYZ diff = minus3(coord(u_at(pts, j + 1)), p);
        next = xyz(diff.y, -diff.x, 0);
      }
      XYZ normal = unit3(plus3(next, prev));
      prev = next;
      vertex3(s, xyz(p.x * sn, p.y, p.x * cs),
              xyz(normal.x * sn, normal.y, normal.x * cs), u, (double)j / cols);
    }
  }
  grid_faces(s, rows, cols, 0);
}

static void capsule_faces(SurfaceData s, zx_value args) {
  double radius = argument(args, 0, 1), height = argument(args, 1, 1);
  int caps = (int)fmax(1, argument(args, 2, 4)),
      cols = (int)fmax(3, argument(args, 3, 8)),
      middle = (int)fmax(1, argument(args, 4, 1)), rows = caps * 2 + middle;
  double arc = TAU3 * radius / 4;
  for (int i = 0; i <= rows; i++) {
    double t = limit3((double)(i - caps) / middle, 0, 1),
           angle = i <= caps           ? (double)(i - caps) / caps * TAU3 / 4
                   : i > caps + middle ? (double)(i - caps - middle) / caps * TAU3 / 4
                                       : 0;
    double y = height * (t - .5),
           v = (arc + angle * radius + t * height) / (2 * arc + height);
    for (int j = 0; j <= cols; j++) {
      double u = (double)j / cols, theta = u * TAU3;
      XYZ normal = xyz(-cos(angle) * cos(theta), sin(angle), cos(angle) * sin(theta));
      vertex3(s, plus3(xyz(0, y, 0), scale3(normal, radius)), normal,
              u + (i == 0      ? .5
                   : i == rows ? -.5
                               : 0) /
                      cols,
              v);
    }
  }
  grid_faces(s, rows, cols, 2);
}

static void torus_faces(SurfaceData s, zx_value args) {
  double radius = argument(args, 0, 1), tube = argument(args, 1, .4),
         arc = argument(args, 4, TAU3);
  int rows = (int)fmax(1, argument(args, 2, 12)),
      cols = (int)fmax(1, argument(args, 3, 48));
  for (int i = 0; i <= rows; i++) {
    for (int j = 0; j <= cols; j++) {
      double u = (double)j / cols, v = (double)i / rows, a = u * arc, b = v * TAU3;
      XYZ center = xyz(radius * cos(a), radius * sin(a), 0),
          normal = xyz(cos(b) * cos(a), cos(b) * sin(a), sin(b));
      vertex3(s, plus3(center, scale3(normal, tube)), normal, u, v);
    }
  }
  grid_faces(s, rows, cols, 1);
}

static XYZ knot_point(double a, double p, double q, double r) {
  double b = a * q / p;
  return xyz(.5 * r * (2 + cos(b)) * cos(a), .5 * r * (2 + cos(b)) * sin(a),
             .5 * r * sin(b));
}

static void sweep_faces(zx_value geo, SurfaceData s, zx_value args, int knot) {
  int rows = (int)fmax(1, argument(args, knot ? 2 : 1, 64)),
      cols = (int)fmax(3, argument(args, 3, 8));
  double radius = argument(args, knot ? 1 : 2, knot ? .4 : 1), p = argument(args, 4, 2),
         q = argument(args, 5, 3), major = argument(args, 0, 1);
  int closed = !knot && zxv_truth(u_at(args, 4));
  zx_value path = u_at(args, 0);
  if (!knot) {
    zx_value frames =
        zxv_method2(path, "computeFrenetFrames", zxv_number(rows), zxv_boolean(closed));
    u_set(geo, "tangents", u_get(frames, "tangents"));
    u_set(geo, "normals", u_get(frames, "normals"));
    u_set(geo, "binormals", u_get(frames, "binormals"));
  }
  for (int i = 0; i <= rows; i++) {
    int k = closed && i == rows ? 0 : i;
    double u = (double)k / rows;
    XYZ center, n, b;
    if (knot) {
      double a = u * p * TAU3;
      center = knot_point(a, p, q, major);
      XYZ second = knot_point(a + .01, p, q, major);
      XYZ t = unit3(minus3(second, center));
      b = unit3(cross3(t, plus3(second, center)));
      n = unit3(cross3(b, t));
    } else {
      center = coord(zxv_method1(path, "getPointAt", zxv_number(u)));
      n = coord(u_at(u_get(geo, "normals"), k));
      b = coord(u_at(u_get(geo, "binormals"), k));
    }
    for (int j = 0; j <= cols; j++) {
      double v = (double)j / cols;
      XYZ direction = unit3(plus3(scale3(n, -cos(v * TAU3)), scale3(b, sin(v * TAU3))));
      vertex3(s, plus3(center, scale3(direction, radius)), direction, (double)i / rows,
              v);
    }
  }
  grid_faces(s, rows, cols, 0);
}

static zx_value edge_coord(XYZ p, int exact) {
  zx_value values = zxv_array();
  if (!exact) {
    p = xyz(round(p.x * 1e4), round(p.y * 1e4), round(p.z * 1e4));
  }
  push_xyz(values, p);
  return zxv_method1(values, "join", zxv_string(","));
}

static void outline(SurfaceData s, zx_value args, int wire) {
  zx_value geo = u_at(args, 0);
  if (!u_is_object(geo)) {
    return;
  }
  zx_value position = u_get(u_get(geo, "attributes"), "position"),
           index = u_get(geo, "index"), edges = zxv_object(), list = zxv_array();
  int indexed = u_is_object(index);
  int count = (int)u_num(indexed ? index : position, "count");
  double limit = cos(argument(args, 1, 1) * TAU3 / 360);
  for (int i = 0; i + 2 < count; i += 3) {
    XYZ points[3];
    zx_value keys[3];
    for (int j = 0; j < 3; j++) {
      int k = indexed ? (int)read_component(index, element_index(index, i + j)) : i + j;
      int offset = element_index(position, k);
      points[j] =
          xyz(read_component(position, offset), read_component(position, offset + 1),
              read_component(position, offset + 2));
      keys[j] = edge_coord(points[j], wire);
    }
    XYZ normal =
        unit3(cross3(minus3(points[1], points[0]), minus3(points[2], points[0])));
    for (int j = 0; j < 3; j++) {
      int h = (j + 1) % 3;
      zx_value a = keys[j], b = keys[h];
      if (zxv_equal(a, b)) {
        continue;
      }
      zx_value key = zxv_concat(zxv_concat(a, zxv_string("|")), b),
               other = zxv_concat(zxv_concat(b, zxv_string("|")), a),
               pair = zxv_get(edges, key);
      if (!zxv_is_array(pair)) {
        pair = zxv_get(edges, other);
      }
      if (!zxv_is_array(pair)) {
        pair = zxv_array();
        push_xyz(pair, points[j]);
        push_xyz(pair, points[h]);
        push_xyz(pair, normal);
        zxv_set(edges, key, pair);
        u_push(list, pair);
      } else if (!wire && dot3(normal, array_xyz(pair, 2)) > limit) {
        u_push(pair, zxv_boolean(0));
      }
    }
  }
  for (size_t i = 0; i < u_length(list); i++) {
    zx_value pair = u_at(list, i);
    if (u_length(pair) == 9) {
      push_xyz(s.points, array_xyz(pair, 0));
      push_xyz(s.points, array_xyz(pair, 1));
    }
  }
}

static void surface_attribute(zx_value geo, const char *key, zx_value array, int size) {
  u_set(u_get(geo, "attributes"), key,
        make_attribute(zxv_number(F32), zxv_list(array, zxv_number(size))));
}

/* Named arguments serve the constructor, JSON reader and parameters object.
 * Keep the supplied values here, before tessellation rounds segment counts. */
static zx_value solid_parameters(zx_value curves, int kind, zx_value args, int json) {
  zx_value fields = zxv_object();
  if (kind <= DODECA) {
    if (kind == POLY) {
      u_set(fields, "vertices", zxv_array());
      u_set(fields, "indices", zxv_array());
    }
    u_number(fields, "radius", 1);
    u_number(fields, "detail", 0);
  } else if (kind == LATHE) {
    u_set(fields, "points", zxv_list(vec2(0, -.5), vec2(.5, 0), vec2(0, .5)));
    u_number(fields, "segments", 12);
    u_number(fields, "phiStart", 0);
    u_number(fields, "phiLength", TAU3);
  } else if (kind == CAPSULE) {
    fields = zxv_record("radius", zxv_number(1), "height", zxv_number(1), "capSegments",
                        zxv_number(4), "radialSegments", zxv_number(8),
                        "heightSegments", zxv_number(1));
  } else if (kind == TORUS || kind == KNOT) {
    u_number(fields, "radius", 1);
    u_number(fields, "tube", .4);
    if (kind == TORUS) {
      u_number(fields, "radialSegments", 12);
      u_number(fields, "tubularSegments", 48);
      u_number(fields, "arc", TAU3);
    } else {
      u_number(fields, "tubularSegments", 64);
      u_number(fields, "radialSegments", 8);
      u_number(fields, "p", 2);
      u_number(fields, "q", 3);
    }
  } else if (kind == TUBE) {
    fields = zxv_record("path", zxv_null(), "tubularSegments", zxv_number(64), "radius",
                        zxv_number(1), "radialSegments", zxv_number(8), "closed",
                        zxv_boolean(0));
  } else {
    u_set(fields, "geometry", zxv_null());
    if (kind == EDGES) {
      u_number(fields, "thresholdAngle", 1);
    }
  }
  zx_value keys = zxv_keys(fields), data = u_at(args, 0);
  for (size_t i = 0; i < u_length(keys); i++) {
    zx_value key = u_at(keys, i), value = json ? zxv_get(data, key) : u_at(args, i);
    /* r180's generic polyhedron reader uses the plural JSON key. */
    if (json && kind == POLY && u_is(key, "detail")) {
      value = u_get(data, "details");
    }
    if (kind == TUBE && !i) {
      if (json) {
        zx_value ctor = zxv_get(curves, u_get(value, "type"));
        if (!u_is_function(ctor)) {
          zxv_throw(zxv_string("Unknown tube curve type"));
        }
        value = zxv_method1(zxv_call0(ctor), "fromJSON", value);
      } else if (u_is_undefined(value)) {
        value = zxv_call3(u_get(curves, "QuadraticBezierCurve3"), vec3(-1, -1, 0),
                          vec3(-1, 1, 0), vec3(1, 1, 0));
      }
    }
    if (!u_is_undefined(value)) {
      zxv_set(fields, key, value);
    }
  }
  return fields;
}

static zx_value copy_fields(zx_value src) {
  zx_value keys = zxv_keys(src), out = zxv_object();
  for (size_t i = 0; i < u_length(keys); ++i) {
    zx_value key = u_at(keys, i);
    zxv_set(out, key, zxv_get(src, key));
  }
  return out;
}

static zx_value solid_attribute(zx_value attr, zx_value buffers) {
  zx_value size = u_get(attr, "itemSize"), norm = u_get(attr, "normalized");
  zx_value format = u_get(attr, "_format");
  if (zxv_truth(u_get(attr, "isInterleavedBufferAttribute"))) {
    /* Retain sharing between views, but never with the original geometry. */
    zx_value source = u_get(attr, "data"), clone = zxv_null();
    for (size_t i = 0; i < u_length(buffers); i += 2) {
      if (zxv_equal(source, u_at(buffers, i))) {
        clone = u_at(buffers, i + 1);
        break;
      }
    }
    if (!u_is_object(clone)) {
      zx_value array = zxv_method0(u_get(source, "array"), "slice");
      clone = interleaved_buffer(
          u_get(source, "isInstancedInterleavedBuffer"),
          zxv_list(array, u_get(source, "stride"), u_get(source, "meshPerAttribute")));
      u_set(clone, "usage", u_get(source, "usage"));
      u_push(buffers, source);
      u_push(buffers, clone);
    }
    return make_attribute(format, zxv_list(clone, size, u_get(attr, "offset"), norm));
  }
  zx_value data = u_get(attr, "array");
  if (u_value_number(format) == RAW) {
    data = zxv_method0(data, "slice");
  }
  zx_value copy =
      zxv_truth(u_get(attr, "isInstancedBufferAttribute"))
          ? instanced_attribute(
                format, zxv_list(data, size, norm, u_get(attr, "meshPerAttribute")))
          : make_attribute(format, zxv_list(data, size, norm));
  u_set(copy, "name", u_get(attr, "name"));
  u_set(copy, "usage", u_get(attr, "usage"));
  return copy;
}

static zx_value solid_copy(zx_value geo, zx_value args) {
  zx_value src = u_at(args, 0), attrs = u_get(src, "attributes"),
           keys = zxv_keys(attrs);
  zx_value next = zxv_object(), index = u_get(src, "index"), buffers = zxv_array();
  for (size_t i = 0; i < u_length(keys); ++i) {
    zx_value key = u_at(keys, i), attr = zxv_get(attrs, key);
    if (u_is_object(attr)) {
      zxv_set(next, key, solid_attribute(attr, buffers));
    }
  }
  u_set(geo, "attributes", next);
  u_set(geo, "index",
        u_is_object(index) ? solid_attribute(index, buffers) : zxv_null());
  u_set(geo, "parameters", copy_fields(u_get(src, "parameters")));
  u_set(geo, "name", u_get(src, "name"));
  u_set(geo, "userData", u_get(src, "userData"));
  refresh_children(geo);
  return geo;
}

static zx_value tube_json(zx_value geo, zx_value args) {
  (void)args;
  zx_value data = copy_fields(u_get(geo, "parameters"));
  u_set(data, "metadata",
        zxv_record("version", zxv_number(4.7), "type", zxv_string("BufferGeometry"),
                   "generator", zxv_string("BufferGeometry.toJSON")));
  u_set(data, "type", u_get(geo, "type"));
  u_set(data, "uuid", u_get(geo, "uuid"));
  if (u_length(u_get(geo, "name"))) {
    u_set(data, "name", u_get(geo, "name"));
  }
  if (u_length(zxv_keys(u_get(geo, "userData")))) {
    u_set(data, "userData", u_get(geo, "userData"));
  }
  u_set(data, "path", zxv_method0(u_get(data, "path"), "toJSON"));
  return data;
}

static zx_value build_solid(zx_value cap, zx_value input) {
  int kind = u_int(cap, 1);
  zx_value geo = three_buffer_geometry(zxv_boolean(0));
  zx_value params =
      solid_parameters(u_get(u_at(cap, 0), "curves"), kind, input, u_int(cap, 2));
  zx_value keys = zxv_keys(params), args = zxv_array();
  for (size_t i = 0; i < u_length(keys); ++i) {
    u_push(args, zxv_get(params, u_at(keys, i)));
  }
  u_set(geo, "uuid", three_uuid());
  u_set(geo, "name", zxv_string(""));
  u_set(geo, "userData", zxv_object());
  u_set(geo, "parameters", params);
  u_set(geo, "copy", zxv_bind(solid_copy, geo));
  if (kind == TUBE) {
    u_set(geo, "toJSON", zxv_bind(tube_json, geo));
  }
  SurfaceData s = {zxv_array(), zxv_array(), zxv_array(), zxv_array()};
  if (kind <= DODECA) {
    poly_faces(s, kind, args);
  } else if (kind == LATHE) {
    lathe_faces(s, args);
  } else if (kind == CAPSULE) {
    capsule_faces(s, args);
  } else if (kind == TORUS) {
    torus_faces(s, args);
  } else if (kind == TUBE || kind == KNOT) {
    sweep_faces(geo, s, args, kind == KNOT);
  } else {
    outline(s, args, kind == WIRE);
  }
  u_set(geo, "type", zxv_string(solid_name(kind)));
  surface_attribute(geo, "position", s.points, 3);
  if (u_length(s.normals)) {
    surface_attribute(geo, "normal", s.normals, 3);
    surface_attribute(geo, "uv", s.uv, 2);
  }
  if (u_length(s.index)) {
    zxv_call1(u_get(geo, "setIndex"), s.index);
  } else {
    refresh_children(geo);
  }
  return geo;
}

zx_value three_solids(void) {
  zx_value api = zxv_object();
  for (int i = 0; i <= WIRE; i++) {
    zx_value ctor = u_bind(build_solid, api, i, 0);
    if (i <= TUBE) {
      u_set(ctor, "fromJSON", u_bind(build_solid, api, i, 1));
    }
    u_set(api, solid_name(i), ctor);
  }
  return api;
}
#endif
