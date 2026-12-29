/* Build indexed BufferGeometry once in portable ZX. The native GL and WebGL
 * renderers consume its ordinary attributes, including for ray picking. */
#include "vectors.h"
#include "core.h"
#include "triangulate.h"
#define PI 3.141592653589793

typedef struct {
  double x, y, nx, ny;
  int next;
} Point;

typedef struct {
  zx_value positions, normals, uvs, indices;
} Buffers;

zx_value three_vector2(zx_value x, zx_value y) {
  return vec2(u_value_number(x), u_value_number(y));
}

static double option(zx_value options, const char *name, double initial) {
  if (!u_is_object(options)) {
    return initial;
  }
  zx_value value = u_get(options, name);
  return u_is_undefined(value) ? initial : u_value_number(value);
}

static void triangle(zx_value index, int a, int b, int c) {
  u_push(index, zxv_number(a));
  u_push(index, zxv_number(b));
  u_push(index, zxv_number(c));
}

static void attribute(zx_value geometry, const char *name, zx_value values, int size) {
  zx_value attr = u_node("bufferAttribute", "", zxv_undefined());
  u_attr(attr, "attach", zxv_string(name));
  u_attr(attr, "array", values);
  u_attr(attr, "itemSize", zxv_number(size));
  u_push(u_get(geometry, "children"), attr);
}

static int same_corner(Corner a, Corner b) {
  return fabs(a.x - b.x) < 1e-7 && fabs(a.y - b.y) < 1e-7;
}

static zx_value build_shape(zx_value sampled, int solid, double depth, double bevel,
                            double thickness, int segments) {
  zx_value contour = u_get(sampled, "shape"), holes = u_get(sampled, "holes");
  size_t count = u_length(holes), capacity = u_length(contour);
  for (size_t i = 0; i < count; i++) {
    capacity += u_length(u_at(holes, i));
  }
  if (capacity > 8192 + count + 1 || count > 8192 / 3 || segments < 0 ||
      segments > 64 || depth < 0) {
    zxv_throw(zxv_string("Invalid Shape dimensions or segment count"));
  }
  Corner *corners = calloc(capacity + 2 * count + 1, sizeof *corners);
  int *leftmost = calloc(count + 1, sizeof *leftmost);
  Point *p = calloc(capacity + 1, sizeof *p);
  if (!corners || !leftmost || !p) {
    free(corners);
    free(leftmost);
    free(p);
    zxv_throw(zxv_error(zxv_string("Cannot allocate shape rings")));
  }
  int n = 0, outer = 0, rings = 0;
  for (size_t ring = 0; ring <= count; ring++) {
    zx_value points = ring ? u_at(holes, ring - 1) : contour;
    int start = n;
    for (size_t i = 0; i < u_length(points); i++) {
      zx_value v = u_at(points, i);
      corners[n].x = u_num(v, "x");
      corners[n].y = u_num(v, "y");
      if (n == start || !same_corner(corners[n - 1], corners[n])) {
        n++;
      }
    }
    if (n > start + 1 && same_corner(corners[start], corners[n - 1])) {
      n--;
    }
    if (ring && n == start) {
      continue;
    }
    int entry;
    if (n - start < 3 || n > 8192 ||
        fabs(polygon_ring(corners, start, n - start, ring != 0, &entry)) < 1e-9) {
      free(corners);
      free(leftmost);
      free(p);
      zxv_throw(zxv_string("Invalid Shape ring or vertex count"));
    }
    if (ring) {
      insert_hole(corners, leftmost, rings++, entry);
    } else {
      outer = entry;
    }
  }
  /* Save real boundary edges before clipping inserts temporary bridges. */
  double left = 1e30, right = -1e30, bottom = 1e30, top = -1e30;
  for (int i = 0; i < n; i++) {
    p[i].x = corners[i].x;
    p[i].y = corners[i].y;
    p[i].next = corners[i].next;
    left = fmin(left, p[i].x);
    right = fmax(right, p[i].x);
    bottom = fmin(bottom, p[i].y);
    top = fmax(top, p[i].y);
  }
  for (int i = 0; i < n; i++) {
    int j = p[i].next;
    double dx = p[j].x - p[i].x, dy = p[j].y - p[i].y, length = sqrt(dx * dx + dy * dy);
    p[i].nx += dy / length;
    p[i].ny -= dx / length;
    p[j].nx += dy / length;
    p[j].ny -= dx / length;
  }
  Buffers b = {zxv_array(), zxv_array(), zxv_array(), zxv_array()};
  /* Without a bevel the rim is a hard edge. Duplicate each cap ring so
   * the side vertices can use horizontal normals. */
  int last = solid ? (segments ? 2 * segments + 1 : 3) : 0;
  int complete = clip_polygon(corners, outer, n, leftmost, rings, b.indices, last * n);
  free(corners);
  free(leftmost);
  if (!complete) {
    free(p);
    zxv_throw(zxv_string("Shape must be a simple polygon"));
  }
  for (int row = 0; row <= last; row++) {
    int front = segments ? row > segments : row >= 2;
    double angle = segments ? (front ? last - row : row) * PI / (2 * segments) : 0;
    double side = sin(angle), cap = cos(angle) * (front || !solid ? 1 : -1);
    if (!segments && row > 0 && row < last) {
      side = 1;
      cap = 0;
    }
    double z = (front ? depth : 0) + cap * thickness;
    for (int i = 0; i < n; i++) {
      double len = sqrt(p[i].nx * p[i].nx + p[i].ny * p[i].ny);
      if (len < 1e-12) {
        len = 1;
      }
      double nx = p[i].nx / len, ny = p[i].ny / len;
      double outset = bevel * side * 2 / fmax(1, len);
      u_push(b.positions, zxv_number(p[i].x + nx * outset));
      u_push(b.positions, zxv_number(p[i].y + ny * outset));
      u_push(b.positions, zxv_number(z));
      u_push(b.normals, zxv_number(nx * side));
      u_push(b.normals, zxv_number(ny * side));
      u_push(b.normals, zxv_number(cap));
      u_push(b.uvs, zxv_number((p[i].x - left) / (right - left)));
      u_push(b.uvs, zxv_number((p[i].y - bottom) / (top - bottom)));
      if (row && (segments || row == 2)) {
        int a = (row - 1) * n + i, c = (row - 1) * n + p[i].next;
        triangle(b.indices, a, c, c + n);
        triangle(b.indices, a, c + n, a + n);
      }
    }
  }
  free(p);
  zx_value geometry = u_node("bufferGeometry", "", zxv_undefined());
  attribute(geometry, "attributes-position", b.positions, 3);
  attribute(geometry, "attributes-normal", b.normals, 3);
  attribute(geometry, "attributes-uv", b.uvs, 2);
  attribute(geometry, "index", b.indices, 1);
  return geometry;
}

static zx_value contour_list(zx_value shapes) {
  return zxv_is_array(shapes) ? shapes : zxv_list(shapes);
}

/* Each contour has local indices. Offset them by the number of vertices
 * already emitted, including the extra cap rings of extruded shapes. */
static void append_contour(zx_value dst, zx_value src) {
  zx_value to = u_get(dst, "children"), from = u_get(src, "children");
  const char *names[] = {"attributes-position", "attributes-normal", "attributes-uv",
                         "index"};
  if (!u_length(to)) {
    for (int i = 0; i < 4; i++) {
      attribute(dst, names[i], zxv_array(), i < 2 ? 3 : i == 2 ? 2 : 1);
    }
  }
  size_t base = u_length(u_get(u_get(u_at(to, 0), "props"), "array")) / 3;
  for (int i = 0; i < 4; i++) {
    zx_value a = u_get(u_get(u_at(to, i), "props"), "array"),
             b = u_get(u_get(u_at(from, i), "props"), "array");
    for (size_t j = 0; j < u_length(b); j++) {
      u_push(a, i == 3 ? zxv_number(base + u_at_number(b, j)) : u_at(b, j));
    }
  }
}

static zx_value contour_copy(zx_value dst, zx_value args) {
  zx_value src = u_at(args, 0), temp = u_node("bufferGeometry", "", zxv_undefined());
  if (u_length(u_get(src, "children"))) {
    append_contour(temp, src);
  }
  u_set(dst, "children", u_get(temp, "children"));
  u_set(dst, "name", u_get(src, "name"));
  u_set(dst, "parameters", three_shallow_copy(u_get(src, "parameters")));
  return dst;
}

static zx_value contour_json(zx_value obj, zx_value args) {
  (void)args;
  zx_value params = u_get(obj, "parameters"),
           shapes = contour_list(u_get(params, "shapes")), ids = zxv_array();
  for (size_t i = 0; i < u_length(shapes); i++) {
    u_push(ids, u_get(u_at(shapes, i), "uuid"));
  }
  zx_value meta =
      zxv_record("version", zxv_number(4.7), "type", zxv_string("BufferGeometry"),
                 "generator", zxv_string("BufferGeometry.toJSON"));
  zx_value out = zxv_record("metadata", meta, "uuid", u_get(obj, "uuid"), "type",
                            u_get(obj, "type"), "shapes", ids);
  if (zxv_truth(u_get(obj, "name"))) {
    u_set(out, "name", u_get(obj, "name"));
  }
  if (u_is_undefined(u_get(params, "options"))) {
    u_set(out, "curveSegments", u_get(params, "curveSegments"));
  } else {
    u_set(out, "options", three_shallow_copy(u_get(params, "options")));
  }
  return out;
}

static zx_value make_contour(zx_value which, zx_value args) {
  int solid = zxv_truth(which);
  zx_value input = u_at(args, 0), shapes = contour_list(input), options = u_at(args, 1);
  if (u_is_undefined(options)) {
    options = solid ? zxv_object() : zxv_number(12);
  }
  int curves =
      (int)(solid ? option(options, "curveSegments", 12) : u_value_number(options));
  if (curves < 1 || curves > 256) {
    zxv_throw(zxv_string("Invalid curveSegments"));
  }
  int segments = solid && option(options, "bevelEnabled", 1)
                     ? (int)option(options, "bevelSegments", 3)
                     : 0;
  double thickness = segments ? option(options, "bevelThickness", 0.2) : 0;
  double size = segments ? option(options, "bevelSize", thickness - 0.1) : 0;
  zx_value obj = u_node("bufferGeometry", "", zxv_undefined());
  for (size_t i = 0; i < u_length(shapes); i++) {
    zx_value part = build_shape(
        zxv_method1(u_at(shapes, i), "extractPoints", zxv_number(curves)), solid,
        solid ? option(options, "depth", 1) : 0, size, thickness, segments);
    if (!i) {
      obj = part;
    } else {
      append_contour(obj, part);
    }
  }
  u_set(obj, "uuid", three_uuid());
  u_set(obj, "name", zxv_string(""));
  u_set(obj, "type", zxv_string(solid ? "ExtrudeGeometry" : "ShapeGeometry"));
  zx_value params = zxv_record("shapes", input);
  u_set(params, solid ? "options" : "curveSegments", options);
  u_set(obj, "parameters", params);
  u_set(obj, "copy", zxv_bind(contour_copy, obj));
  u_set(obj, "toJSON", zxv_bind(contour_json, obj));
  return obj;
}

static zx_value restore_contour(zx_value which, zx_value args) {
  zx_value data = u_at(args, 0), lookup = u_at(args, 1), ids = u_get(data, "shapes"),
           shapes = zxv_array();
  for (size_t i = 0; i < u_length(ids); i++) {
    u_push(shapes, zxv_get(lookup, u_at(ids, i)));
  }
  return make_contour(
      which,
      zxv_list(shapes, u_get(data, zxv_truth(which) ? "options" : "curveSegments")));
}

zx_value three_shape_types(void) {
  zx_value types = zxv_object();
  for (int i = 0; i < 2; i++) {
    zx_value ctor = zxv_bind(make_contour, zxv_boolean(i));
    u_set(ctor, "fromJSON", zxv_bind(restore_contour, zxv_boolean(i)));
    u_set(types, i ? "ExtrudeGeometry" : "ShapeGeometry", ctor);
  }
  return types;
}
