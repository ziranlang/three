#ifndef THREE_OFFSCREEN_H
#define THREE_OFFSCREEN_H

// The canvas host draws the visible scene. Offscreen RGBA attachments need
// their own depth-tested pixels for readback and environment capture.
static double edge2(XYZ a, XYZ b, XYZ p) {
  return (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x);
}

// Only one triangle owns each shared edge, including samples exactly on it.
static int owns_edge(XYZ a, XYZ b, double area) {
  return a.y == b.y ? (b.x - a.x) * area > 0 : (b.y - a.y) * area < 0;
}

static void shade_face(zx_value renderer, zx_value image, zx_value material, int type,
                       XYZ a, XYZ b, XYZ c) {
  int width = (int)u_num(image, "width"), height = (int)u_num(image, "height");
  double area = edge2(a, b, c);
  int side = (int)u_num(material, "side");
  if (area == 0 || !isfinite(area) || (area < 0 && side == 0) ||
      (area > 0 && side == 1)) {
    return;
  }
  double left = fmax(0, floor(fmin(a.x, fmin(b.x, c.x)))),
         bottom = fmax(0, floor(fmin(a.y, fmin(b.y, c.y))));
  double right = fmin(width, ceil(fmax(a.x, fmax(b.x, c.x)))),
         top = fmin(height, ceil(fmax(a.y, fmax(b.y, c.y))));
  if (zxv_truth(u_get(renderer, "_activeTest"))) {
    zx_value rect = u_get(renderer, "_currentScissor");
    left = fmax(left, u_num(rect, "x"));
    bottom = fmax(bottom, u_num(rect, "y"));
    right = fmin(right, u_num(rect, "x") + u_num(rect, "z"));
    top = fmin(top, u_num(rect, "y") + u_num(rect, "w"));
  }
  if (left >= right || bottom >= top) {
    return;
  }
  zx_value pixels = allocate_color(image), depth = u_get(image, "_depth"),
           color = u_get(material, "color");
  int test = zxv_is_array(depth) && zxv_truth(u_get(material, "depthTest")),
      write = test && zxv_truth(u_get(material, "depthWrite"));
  double opacity =
      zxv_truth(u_get(material, "transparent")) ? u_num(material, "opacity") : 1;
  double rgba[] = {u_num(color, "r"), u_num(color, "g"), u_num(color, "b"), 1};
  for (int y = (int)bottom; y < top; y++) {
    for (int x = (int)left; x < right; x++) {
      XYZ sample = xyz(x + .5, y + .5, 0);
      double u = edge2(b, c, sample) / area, v = edge2(c, a, sample) / area,
             w = edge2(a, b, sample) / area;
      if (u < 0 || v < 0 || w < 0 || (u == 0 && !owns_edge(b, c, area)) ||
          (v == 0 && !owns_edge(c, a, area)) || (w == 0 && !owns_edge(a, b, area))) {
        continue;
      }
      double z = (1 + u * a.z + v * b.z + w * c.z) * .5;
      size_t index = (size_t)y * width + x;
      if (z < 0 || z > 1 || (test && z > u_at_number(depth, index))) {
        continue;
      }
      if (write) {
        zxv_set(depth, zxv_number(index), zxv_number(z));
      }
      if (!zxv_truth(u_get(material, "colorWrite"))) {
        continue;
      }
      for (int k = 0; k < 4; k++) {
        size_t offset = 4 * index + k;
        double value = rgba[k];
        if (opacity < 1) {
          double prior = u_at_number(pixels, offset);
          if (type == 1009) {
            prior /= 255;
          }
          if (type == 1016) {
            prior = half_value((int)prior);
          }
          value = opacity * value + (1 - opacity) * prior;
        }
        zxv_set(pixels, zxv_number(offset), zxv_number(clear_channel(value, type)));
      }
    }
  }
}

// Clip in eye space before dividing by w. A triangle clipped by two parallel
// planes has at most five vertices.
static int depth_clip(XYZ *in, int count, XYZ *out, double plane, int sign) {
  int n = 0;
  for (int i = 0; i < count; i++) {
    XYZ a = in[(i + count - 1) % count], b = in[i];
    int keepA = sign * (a.z - plane) >= 0, keepB = sign * (b.z - plane) >= 0;
    if (keepA != keepB) {
      out[n++] = plus3(a, scale3(minus3(b, a), (plane - a.z) / (b.z - a.z)));
    }
    if (keepB) {
      out[n++] = b;
    }
  }
  return n;
}

static void direct_triangles(zx_value renderer, zx_value camera, zx_value geo,
                             zx_value mat, zx_value obj, zx_value group) {
  zx_value target = u_get(renderer, "_target"),
           position = u_get(u_get(geo, "attributes"), "position");
  zx_value graphics = u_get(renderer, "_graphics");
  if (u_is_object(graphics) && zxv_truth(u_get(renderer, "_gpuTarget"))) {
    zxv_call_this(u_get(graphics, "draw"), graphics,
                  zxv_list(camera, geo, mat, obj, group));
    return;
  }
  if (!u_is_object(target) || !u_is_object(position) ||
      !zxv_truth(u_get(mat, "isMeshBasicMaterial"))) {
    return;
  }
  zx_value image = target_image(target, (int)u_num(renderer, "_face"),
                                (int)u_num(renderer, "_level"));
  zx_value rect = u_get(renderer, "_currentViewport"), index = u_get(geo, "index"),
           range = u_get(geo, "drawRange"), vertex = vec3(0, 0, 0);
  int type = (int)u_num(u_get(target, "texture"), "type"), indexed = u_is_object(index);
  double count = u_num(indexed ? index : position, "count"),
         start = u_num(range, "start"),
         end = fmin(count, start + u_num(range, "count"));
  if (u_is_object(group)) {
    start = fmax(start, u_num(group, "start"));
    end = fmin(end, u_num(group, "start") + u_num(group, "count"));
  }
  for (int i = (int)fmax(0, start); i + 2 < end; i += 3) {
    XYZ p[6], tmp[6];
    for (int j = 0; j < 3; j++) {
      zx_value id =
          indexed ? zxv_method1(index, "getX", zxv_number(i + j)) : zxv_number(i + j);
      if (zxv_equal(geo, u_get(obj, "geometry"))) {
        zxv_method2(obj, "getVertexPosition", id, vertex);
      } else {
        zxv_method2(vertex, "fromBufferAttribute", position, id);
      }
      zxv_method1(vertex, "applyMatrix4", u_get(obj, "matrixWorld"));
      zxv_method1(vertex, "applyMatrix4", u_get(camera, "matrixWorldInverse"));
      p[j] = coord(vertex);
    }
    int n = depth_clip(p, 3, tmp, -u_num(camera, "near"), -1);
    n = depth_clip(tmp, n, p, -u_num(camera, "far"), 1);
    for (int j = 0; j < n; j++) {
      put3(vertex, p[j]);
      zxv_method1(vertex, "applyMatrix4", u_get(camera, "projectionMatrix"));
      p[j] = coord(vertex);
      p[j].x = u_num(rect, "x") + (p[j].x + 1) * u_num(rect, "z") / 2;
      p[j].y = u_num(rect, "y") + (p[j].y + 1) * u_num(rect, "w") / 2;
    }
    for (int j = 2; j < n; j++) {
      shade_face(renderer, image, mat, type, p[0], p[j - 1], p[j]);
    }
  }
}
#endif
