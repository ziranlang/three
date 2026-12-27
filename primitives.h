#ifndef THREE_PRIMITIVES_H
#define THREE_PRIMITIVES_H

/* Use the same indexed attributes for rendering, CPU queries and independent
 * copies. The per-face UV seams and material groups follow Three.js r180. */
static void primitive_defaults(zx_value p, int kind) {
  if (kind == SOLID_PLANE || kind == SOLID_BOX) {
    u_number(p, "width", 1);
    u_number(p, "height", 1);
    if (kind == SOLID_BOX) {
      u_number(p, "depth", 1);
    }
    u_number(p, "widthSegments", 1);
    u_number(p, "heightSegments", 1);
    if (kind == SOLID_BOX) {
      u_number(p, "depthSegments", 1);
    }
  } else {
    u_number(p, "radius", 1);
    if (kind == SOLID_SPHERE) {
      u_number(p, "widthSegments", 32);
      u_number(p, "heightSegments", 16);
      u_number(p, "phiStart", 0);
      u_number(p, "phiLength", TAU3);
    } else {
      u_number(p, "segments", 32);
    }
    u_number(p, "thetaStart", 0);
    u_number(p, "thetaLength", kind == SOLID_SPHERE ? TAU3 / 2 : TAU3);
  }
}

/* The ZX buffer index is an integer. Check both dimensions before casting
 * or multiplying so an unrepresentable grid cannot wrap. */
static int primitive_count(double requested, int minimum) {
  double count = fmax(minimum, floor(requested));
  if (!isfinite(requested) || count > 2147483645) {
    zxv_throw(zxv_string("Invalid geometry segment count"));
    return 0;
  }
  return (int)count;
}

static void primitive_grid_size(int rows, int cols, SurfaceData s) {
  if ((double)rows * cols * 6 + u_length(s.index) > 2147483647 ||
      (rows + 1.0) * (cols + 1.0) * 3 + u_length(s.points) > 2147483647) {
    zxv_throw(zxv_string("Geometry exceeds the buffer index range"));
  }
}

static void rectangular_faces(zx_value geo, SurfaceData s, zx_value p, int box) {
  double size[] = {u_num(p, "width"), u_num(p, "height"), box ? u_num(p, "depth") : 0};
  int counts[] = {primitive_count(u_num(p, "widthSegments"), 0),
                  primitive_count(u_num(p, "heightSegments"), 0),
                  box ? primitive_count(u_num(p, "depthSegments"), 0) : 0};
  for (int face = box ? 0 : 4; face < (box ? 6 : 5); face++) {
    int w = face / 2, u = w == 0 ? 2 : 0, v = w == 1 ? 2 : 1;
    int dx = face == 0 || face == 5 ? -1 : 1, dy = face == 2 ? 1 : -1;
    int rows = counts[v], cols = counts[u], start = (int)u_length(s.index),
        offset = (int)u_length(s.points) / 3;
    primitive_grid_size(rows, cols, s);
    double xyz1[3] = {0}, normal[3] = {0};
    xyz1[w] = (face % 2 ? -.5 : .5) * size[w];
    normal[w] = !box || xyz1[w] > 0 ? 1 : -1;
    for (int y = 0; y <= rows; y++) {
      xyz1[v] = (y * (size[v] / rows) - size[v] / 2) * dy;
      for (int x = 0; x <= cols; x++) {
        xyz1[u] = (x * (size[u] / cols) - size[u] / 2) * dx;
        vertex3(s, xyz(xyz1[0], xyz1[1], xyz1[2]), xyz(normal[0], normal[1], normal[2]),
                (double)x / cols, 1 - (double)y / rows);
      }
    }
    grid_faces_at(s, rows, cols, 0, offset);
    if (box) {
      zxv_call3(u_get(geo, "addGroup"), zxv_number(start),
                zxv_number(u_length(s.index) - start), zxv_number(face));
    }
  }
}

static void circle_faces(SurfaceData s, zx_value p) {
  double r = u_num(p, "radius"), segments = fmax(3, u_num(p, "segments"));
  int count = primitive_count(segments, 3);
  primitive_grid_size(1, count, s);
  vertex3(s, xyz(0, 0, 0), xyz(0, 0, 1), .5, .5);
  for (int i = 0; i <= count; i++) {
    double angle = u_num(p, "thetaStart") + i / segments * u_num(p, "thetaLength");
    double x = r * cos(angle), y = r * sin(angle);
    vertex3(s, xyz(x, y, 0), xyz(0, 0, 1), (x / r + 1) / 2, (y / r + 1) / 2);
    if (i) {
      push_xyz(s.index, xyz(i, i + 1, 0));
    }
  }
}

static void sphere_faces(SurfaceData s, zx_value p) {
  int cols = primitive_count(u_num(p, "widthSegments"), 3),
      rows = primitive_count(u_num(p, "heightSegments"), 2);
  primitive_grid_size(rows, cols, s);
  double radius = u_num(p, "radius"), phi = u_num(p, "phiStart"),
         span = u_num(p, "phiLength");
  double start = u_num(p, "thetaStart"), length = u_num(p, "thetaLength");
  int south = start + length >= TAU3 / 2;
  for (int i = 0; i <= rows; i++) {
    double v = (double)i / rows, t = start + v * length;
    double shift = i == 0 && start == 0 ? .5 / cols
                   : i == rows && south ? -.5 / cols
                                        : 0;
    for (int j = 0; j <= cols; j++) {
      double u = (double)j / cols, a = phi + u * span;
      XYZ point =
          xyz(-radius * cos(a) * sin(t), radius * cos(t), radius * sin(a) * sin(t));
      vertex3(s, point, unit3(point), u + shift, 1 - v);
      if (i < rows && j < cols) {
        int b = i * (cols + 1) + j, c = b + cols + 1;
        if (i || start > 0) {
          push_xyz(s.index, xyz(b + 1, b, c + 1));
        }
        if (i + 1 < rows || !south) {
          push_xyz(s.index, xyz(b, c, c + 1));
        }
      }
    }
  }
}
#endif
