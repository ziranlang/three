#ifndef THREE_ENVIRONMENT_H
#define THREE_ENVIRONMENT_H
#include "precision.h"
#include "space.h"

/* The cube UV face order, one-texel gutters and extra roughness levels follow
 * Three.js r180 (see THREE-LICENSE). Sampling is a CPU spherical Gaussian
 * quadrature, so it works without a window or a graphics context. */
static XYZ cube_direction(int face, double u, double v) {
  switch (face) {
  case 0:
    return xyz(1, v, u);
  case 1:
    return xyz(-u, 1, -v);
  case 2:
    return xyz(-u, v, 1);
  case 3:
    return xyz(-1, v, -u);
  case 4:
    return xyz(-u, -1, v);
  default:
    return xyz(u, v, -1);
  }
}

static XYZ sample_panorama(zx_value data, int w, int h, int type, XYZ direction) {
  const double pi = 3.141592653589793;
  int x = (int)floor((.5 + atan2(direction.z, direction.x) / (2 * pi)) * w);
  int y = (int)floor((.5 + asin(fmin(1, fmax(-1, direction.y))) / pi) * h);
  size_t i = 4 * ((size_t)(y >= h ? h - 1 : y) * w + (x >= w ? 0 : x));
  XYZ c = xyz(u_at_number(data, i), u_at_number(data, i + 1), u_at_number(data, i + 2));
  if (type == 1016) {
    return xyz(half_value((int)c.x), half_value((int)c.y), half_value((int)c.z));
  }
  return type == 1009 ? scale3(c, 1.0 / 255) : c;
}

static void prefilter_level(zx_value src, int w, int h, int type, zx_value dst,
                            int stride, int left, int top, int size, double sigma) {
  /* Pair each tap with its opposite to preserve the center of the kernel. */
  XYZ kernel[16];
  for (int i = 0; i < 8; i++) {
    double angle = i * 2.399963229728653;
    double radius = sigma * sqrt(-2 * log((i + .5) / 8));
    XYZ tap = xyz(cos(angle) * sin(radius), sin(angle) * sin(radius), cos(radius));
    kernel[2 * i] = tap;
    kernel[2 * i + 1] = xyz(-tap.x, -tap.y, tap.z);
  }
  for (int face = 0; face < 6; face++) {
    int ox = left + (face % 3) * size, oy = top + (face / 3) * size;
    for (int y = 0; y < size; y++) {
      double v = (2.0 * y + 1 - size) / (size - 2);
      for (int x = 0; x < size; x++) {
        double u = (2.0 * x + 1 - size) / (size - 2);
        XYZ n = unit3(cube_direction(face, u, v)), color = xyz(0, 0, 0);
        if (sigma == 0) {
          color = sample_panorama(src, w, h, type, n);
        } else {
          XYZ axis = fabs(n.y) < .99 ? xyz(0, 1, 0) : xyz(1, 0, 0);
          XYZ tangent = unit3(cross3(axis, n)), bitangent = cross3(n, tangent);
          for (int i = 0; i < 16; i++) {
            XYZ tap = kernel[i];
            XYZ offset = plus3(scale3(tangent, tap.x), scale3(bitangent, tap.y));
            XYZ sample = plus3(offset, scale3(n, tap.z));
            color = plus3(color, sample_panorama(src, w, h, type, sample));
          }
          color = scale3(color, 1.0 / 16);
        }
        size_t offset = 4 * ((size_t)(oy + y) * stride + ox + x);
        zxv_set(dst, zxv_number(offset), zxv_number(half_bits(color.x)));
        zxv_set(dst, zxv_number(offset + 1), zxv_number(half_bits(color.y)));
        zxv_set(dst, zxv_number(offset + 2), zxv_number(half_bits(color.z)));
        zxv_set(dst, zxv_number(offset + 3), zxv_number(0x3c00));
      }
    }
  }
}

static zx_value prefilter(zx_value self, zx_value args) {
  zx_value texture = u_at(args, 0), image = u_get(texture, "image");
  if (!u_is_object(image) || u_num(texture, "format") != 1023) {
    zxv_throw(zxv_string("PMREM requires an RGBA panorama"));
  }
  zx_value data = u_get(image, "data");
  double width = u_num(image, "width"), height = u_num(image, "height");
  int type = (int)u_num(texture, "type");
  if ((type != 1015 && type != 1009 && type != 1016) || width < 64 || height < 1 ||
      width != floor(width) || height != floor(height) ||
      width * height * 4 != u_length(data) || width * width > 2147483647 ||
      !u_is_function(u_get(self, "_makeTarget"))) {
    zxv_throw(zxv_string(
        "PMREM needs a live generator and numeric RGBA data at least 64 pixels wide"));
  }
  int w = (int)width, h = (int)height, base = 16;
  while (base * 8 <= w) {
    base *= 2;
  }
  int stride = 3 * (base < 112 ? 112 : base), rows = 4 * base;
  zx_value options =
      zxv_record("type", zxv_number(1016), "colorSpace", zxv_string("srgb-linear"),
                 "depthBuffer", zxv_boolean(0));
  zx_value target = zxv_call3(u_get(self, "_makeTarget"), zxv_number(stride),
                              zxv_number(rows), options);
  zx_value map = u_get(target, "texture"), output = zxv_array();
  u_number(map, "mapping", 306);
  u_set(map, "name", zxv_string("PMREM.cubeUv"));
  u_set(u_get(map, "image"), "data", output);
  for (int i = 0; i < stride * rows * 4; i++) {
    u_push(output, zxv_number(0));
  }
  for (int size = base; size >= 16; size /= 2) {
    prefilter_level(data, w, h, type, output, stride, 0, 4 * (base - size), size,
                    size == base ? 0 : 1.0 / size);
  }
  const double sigma[] = {.125, .215, .35, .446, .526, .582};
  for (int i = 0; i < 6; i++) {
    prefilter_level(data, w, h, type, output, stride, 48 * (i + 1), 4 * (base - 16), 16,
                    sigma[i]);
  }
  return target;
}

static zx_value dispose_generator(zx_value obj, zx_value args) {
  (void)args;
  u_set(obj, "_makeTarget", zxv_undefined());
  u_set(obj, "_renderer", zxv_undefined());
  return zxv_undefined();
}

static zx_value make_generator(zx_value make_target, zx_value args) {
  zx_value obj = zxv_record("_makeTarget", make_target, "_renderer", u_at(args, 0));
  u_set(obj, "fromEquirectangular", zxv_bind(prefilter, obj));
  u_set(obj, "dispose", zxv_bind(dispose_generator, obj));
  return obj;
}

// Cube faces share a public image descriptor but have separate framebuffer storage.
static zx_value target_image(zx_value target, int face, int level) {
  zx_value image = u_get(u_get(target, "texture"), "image");
  if (!zxv_is_array(image) && !level) {
    return image;
  }
  if (face < 0 || face >= 6 || level < 0 || level > 30) {
    zxv_throw(zxv_string("Invalid render target face or level"));
    return zxv_undefined();
  }
  zx_value attachments = u_get(target, "_attachments");
  if (!zxv_is_array(attachments)) {
    attachments = zxv_array();
    u_set(target, "_attachments", attachments);
  }
  int index = level * 6 + face;
  zx_value surface = u_at(attachments, index);
  double w = fmax(1, (int)u_num(target, "width") >> level),
         h = fmax(1, (int)u_num(target, "height") >> level);
  if (!u_is_object(surface) || u_num(surface, "width") != w ||
      u_num(surface, "height") != h) {
    surface = zxv_record("width", zxv_number(w), "height", zxv_number(h));
    zxv_set(attachments, zxv_number(index), surface);
  }
  return surface;
}

static void read_target_pixels(zx_value args) {
  zx_value target = u_at(args, 0), dst = u_at(args, 5);
  zx_value image = target_image(target, u_int(args, 6), 0);
  zx_value src = u_get(image, "data");
  int w = (int)u_num(target, "width"), h = (int)u_num(target, "height");
  int x = u_int(args, 1), y = u_int(args, 2), cols = u_int(args, 3),
      rows = u_int(args, 4);
  if (x < 0 || y < 0 || cols < 0 || rows < 0 || cols > w - x || rows > h - y ||
      !zxv_is_array(src) || u_length(src) != 4.0 * w * h ||
      u_num(dst, "length") < 4.0 * cols * rows) {
    zxv_throw(zxv_string("Expected readable RGBA storage and an in-bounds rectangle"));
  }
  for (int row = 0; row < rows; row++) {
    size_t offset = 4 * ((size_t)(y + row) * w + x);
    for (int i = 0; i < 4 * cols; i++) {
      zxv_set(dst, zxv_number(4 * (size_t)row * cols + i), u_at(src, offset + i));
    }
  }
}
#endif
