/* Build indexed BufferGeometry once in portable ZX. The native GL and WebGL
 * renderers consume its ordinary attributes, including for ray picking. */
#include "../ui/components.h"
#include <stdlib.h>
#define PI 3.141592653589793

typedef struct {
  double x, y, nx, ny;
} Point;

typedef struct {
  zx_value positions, normals, uvs, indices;
} Buffers;

zx_value three_vector2(zx_value x, zx_value y) {
  zx_value p = zxv_object();
  u_number(p, "x", u_value_number(x));
  u_number(p, "y", u_value_number(y));
  return p;
}

static zx_value command(zx_value captures, zx_value args) {
  zx_value shape = u_at(captures, 0);
  int op = u_int(captures, 1);
  if (op == 0 && u_length(u_get(shape, "path"))) {
    zxv_throw(zxv_string("Shape requires one continuous contour"));
  }
  zx_value path = u_get(shape, "path");
  if (op == 3) {
    if (u_length(path)) {
      zx_value first = u_at(path, 0);
      if (u_length(first) == 2) {
        u_push(path, first);
      } else {
        double x = u_at_number(first, 0), y = u_at_number(first, 1),
               r = u_at_number(first, 2), a = u_at_number(first, 3);
        u_push(path, zxv_list(zxv_number(x + r * cos(a)), zxv_number(y + r * sin(a))));
      }
    }
  } else {
    u_push(path, args);
  }
  return shape;
}

zx_value three_shape(zx_value points) {
  zx_value shape = zxv_object(), path = zxv_array();
  for (size_t i = 0; i < u_length(points); i++) {
    zx_value v = u_at(points, i);
    u_push(path, zxv_list(u_get(v, "x"), u_get(v, "y")));
  }
  u_set(shape, "path", path);
  u_set(shape, "moveTo", u_bind(command, shape, 0, 0));
  u_set(shape, "lineTo", u_bind(command, shape, 1, 0));
  u_set(shape, "absarc", u_bind(command, shape, 2, 0));
  u_set(shape, "closePath", u_bind(command, shape, 3, 0));
  return shape;
}

static double option(zx_value options, const char *name, double initial) {
  if (!u_is_object(options)) {
    return initial;
  }
  zx_value value = u_get(options, name);
  return u_is_undefined(value) ? initial : u_value_number(value);
}

static void append_point(zx_value points, double x, double y) {
  int n = (int)u_length(points);
  if (n && fabs(x - u_at_number(points, n - 2)) < 1e-7 &&
      fabs(y - u_at_number(points, n - 1)) < 1e-7) {
    return;
  }
  u_push(points, zxv_number(x));
  u_push(points, zxv_number(y));
}

static zx_value flatten(zx_value shape, int segments) {
  zx_value points = zxv_array(), path = u_get(shape, "path");
  for (size_t i = 0; i < u_length(path); i++) {
    zx_value op = u_at(path, i);
    double x = u_at_number(op, 0), y = u_at_number(op, 1);
    if (u_length(op) == 2) {
      append_point(points, x, y);
      continue;
    }
    double r = u_at_number(op, 2), start = u_at_number(op, 3),
           sweep = u_at_number(op, 4) - start;
    if (fabs(sweep) > 2 * PI) {
      sweep = fmod(sweep, 2 * PI);
    }
    if (sweep < 0) {
      sweep += 2 * PI;
    }
    if (u_int(op, 5) && sweep > 0) {
      sweep = sweep == 2 * PI ? -2 * PI : sweep - 2 * PI;
    }
    for (int j = 0; j <= segments * 2; j++) {
      double angle = start + sweep * j / (segments * 2);
      append_point(points, x + r * cos(angle), y + r * sin(angle));
    }
  }
  return points;
}

static double cross(Point *p, int a, int b, int c) {
  return (p[b].x - p[a].x) * (p[c].y - p[a].y) - (p[b].y - p[a].y) * (p[c].x - p[a].x);
}

static void triangle(zx_value index, int a, int b, int c) {
  u_push(index, zxv_number(a));
  u_push(index, zxv_number(b));
  u_push(index, zxv_number(c));
}

/* Ear clipping preserves the notches in concave shapes. Caps have opposite
 * winding, and all rings use the same counterclockwise vertex order. */
static void caps(Point *p, int n, int top, zx_value index) {
  int *next = malloc(n * sizeof(int));
  for (int i = 0; i < n; i++) {
    next[i] = (i + 1) % n;
  }
  int a = 0, remaining = n, attempts = 0;
  while (remaining > 2) {
    int b = next[a], c = next[b];
    int ear = cross(p, a, b, c) > 1e-9;
    for (int k = next[c]; ear && k != a; k = next[k]) {
      if (cross(p, a, b, k) >= -1e-9 && cross(p, b, c, k) >= -1e-9 &&
          cross(p, c, a, k) >= -1e-9) {
        ear = 0;
      }
    }
    if (ear) {
      triangle(index, top + a, top + b, top + c);
      if (top) {
        triangle(index, c, b, a);
      }
      next[a] = c;
      remaining--;
      attempts = 0;
    } else {
      a = b;
      if (++attempts >= remaining) {
        free(next);
        zxv_throw(zxv_string("Shape must be a simple polygon"));
        return;
      }
    }
  }
  free(next);
}

static void attribute(zx_value geometry, const char *name, zx_value values, int size) {
  zx_value attr = u_node("bufferAttribute", "", zxv_undefined());
  u_attr(attr, "attach", zxv_string(name));
  u_attr(attr, "array", values);
  u_attr(attr, "itemSize", zxv_number(size));
  u_push(u_get(geometry, "children"), attr);
}

static zx_value build_shape(zx_value path, int solid, double depth, double bevel,
                            double thickness, int segments) {
  int n = (int)u_length(path) / 2;
  if (n > 1 && fabs(u_at_number(path, 0) - u_at_number(path, 2 * n - 2)) < 1e-7 &&
      fabs(u_at_number(path, 1) - u_at_number(path, 2 * n - 1)) < 1e-7) {
    n--;
  }
  if (n < 3 || n > 8192 || segments < 0 || segments > 64 || depth < 0) {
    zxv_throw(zxv_string("Invalid Shape dimensions or segment count"));
  }
  double area = 0;
  for (int i = 0; i < n; i++) {
    int j = (i + 1) % n;
    area += u_at_number(path, 2 * i) * u_at_number(path, 2 * j + 1) -
            u_at_number(path, 2 * j) * u_at_number(path, 2 * i + 1);
  }
  if (fabs(area) < 1e-9) {
    zxv_throw(zxv_string("Shape has no area"));
  }
  Point *p = calloc(n, sizeof(Point));
  double left = 1e30, right = -1e30, bottom = 1e30, top = -1e30;
  for (int i = 0; i < n; i++) {
    int j = area > 0 ? i : n - i - 1;
    p[i].x = u_at_number(path, 2 * j);
    p[i].y = u_at_number(path, 2 * j + 1);
    left = fmin(left, p[i].x);
    right = fmax(right, p[i].x);
    bottom = fmin(bottom, p[i].y);
    top = fmax(top, p[i].y);
  }
  for (int i = 0; i < n; i++) {
    int j = (i + 1) % n;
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
  caps(p, n, last * n, b.indices);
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
        int a = (row - 1) * n + i, c = (row - 1) * n + (i + 1) % n;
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

zx_value three_shape_geometry(zx_value shape, zx_value segments) {
  int curves = u_is_undefined(segments) ? 12 : (int)u_value_number(segments);
  if (curves < 1 || curves > 256) {
    zxv_throw(zxv_string("Invalid curveSegments"));
  }
  return build_shape(flatten(shape, curves), 0, 0, 0, 0, 0);
}

zx_value three_extrude(zx_value shape, zx_value options) {
  int curves = (int)option(options, "curveSegments", 12);
  if (curves < 1 || curves > 256) {
    zxv_throw(zxv_string("Invalid curveSegments"));
  }
  int segments =
      option(options, "bevelEnabled", 1) ? (int)option(options, "bevelSegments", 3) : 0;
  double thickness = segments ? option(options, "bevelThickness", 0.2) : 0;
  double size = segments ? option(options, "bevelSize", thickness - 0.1) : 0;
  return build_shape(flatten(shape, curves), 1, option(options, "depth", 1), size,
                     thickness, segments);
}
