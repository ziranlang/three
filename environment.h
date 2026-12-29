#ifndef THREE_ENVIRONMENT_H
#define THREE_ENVIRONMENT_H
#include "precision.h"
#include "space.h"
#include "panorama.h"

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

// A zero height selects the six face buffers. Negative width denotes an
// imported cube, whose positive X axis is reversed relative to a capture.
static XYZ sample_environment(zx_value data, int w, int h, int type, XYZ direction) {
  size_t i;
  if (h) {
    i = panorama_offset(w, h, direction);
  } else {
    if (w < 0) {
      direction.x = -direction.x;
      w = -w;
    }
    double x = direction.x, y = direction.y, z = direction.z;
    double a = fabs(x), b = fabs(y), c = fabs(z), u, v;
    int face;
    if (a >= b && a >= c) {
      face = x < 0;
      u = -z / x;
      v = -y / a;
    } else if (b >= c) {
      face = 2 + (y < 0);
      u = x / b;
      v = z / y;
    } else {
      face = 4 + (z < 0);
      u = x / z;
      v = -y / c;
    }
    int col = (int)fmin(w - 1, floor((1 + u) * w / 2)),
        row = (int)fmin(w - 1, floor((1 + v) * w / 2));
    data = u_at(data, face);
    i = 4 * ((size_t)row * w + col);
  }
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
          color = sample_environment(src, w, h, type, n);
        } else {
          XYZ axis = fabs(n.y) < .99 ? xyz(0, 1, 0) : xyz(1, 0, 0);
          XYZ tangent = unit3(cross3(axis, n)), bitangent = cross3(n, tangent);
          for (int i = 0; i < 16; i++) {
            XYZ tap = kernel[i];
            XYZ offset = plus3(scale3(tangent, tap.x), scale3(bitangent, tap.y));
            XYZ sample = plus3(offset, scale3(n, tap.z));
            color = plus3(color, sample_environment(src, w, h, type, sample));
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

static zx_value prefilter(zx_value cap, zx_value args) {
  zx_value self = u_at(cap, 0), texture = u_at(args, 0),
           image = u_get(texture, "image"), data = zxv_array();
  int type = (int)u_num(texture, "type"), cube = u_int(cap, 1);
  if (!u_is_function(u_get(self, "_makeTarget")) || u_num(texture, "format") != 1023 ||
      (type != 1009 && type != 1015 && type != 1016)) {
    zxv_throw(zxv_string("Expected a live generator and an RGBA environment"));
  }
  int w, h, base = 16;
  if (cube) {
    zx_value owner = u_get(texture, "_cubeOwner");
    w = 0;
    h = 0;
    for (int face = 0; face < 6; face++) {
      zx_value surface =
          u_is_object(owner) ? target_image(owner, face, 0) : u_at(image, face);
      if (zxv_truth(u_get(surface, "isDataTexture"))) {
        surface = u_get(surface, "image");
      }
      if (!face) {
        w = (int)u_num(surface, "width");
      }
      if (w < 16 || w > 11585 || u_num(surface, "width") != w ||
          u_num(surface, "height") != w ||
          u_num(u_get(surface, "data"), "length") != 4.0 * w * w) {
        zxv_throw(
            zxv_string("Expected six equal square RGBA faces at least 16 pixels wide"));
      }
      u_push(data, u_get(surface, "data"));
    }
    while (base * 2 <= w) {
      base *= 2;
    }
    if (!zxv_truth(u_get(texture, "isRenderTargetTexture"))) {
      w = -w;
    }
  } else {
    data = u_get(image, "data");
    w = (int)u_num(image, "width");
    h = (int)u_num(image, "height");
    if (w < 64 || w > 46340 || h < 1 || w != u_num(image, "width") ||
        h != u_num(image, "height") || 4.0 * w * h != u_num(data, "length")) {
      zxv_throw(zxv_string("Expected an RGBA panorama at least 64 pixels wide"));
    }
    while (base * 8 <= w) {
      base *= 2;
    }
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
  double blur = u_int(cap, 1) == 2 ? u_at_number(args, 1) : 0;
  int first = base;
  if (type == 1009 && blur == 0 && u_is_function(u_get(self, "_project"))) {
    zx_value pixels =
        zxv_call_this(u_get(self, "_project"), self,
                      zxv_list(data, zxv_number(w), zxv_number(h), zxv_number(base)));
    for (int y = 0; y < 2 * base; y++) {
      for (int x = 0; x < 12 * base; x++) {
        double channel = u_at_number(pixels, (size_t)y * 12 * base + x);
        zxv_set(output, zxv_number((size_t)y * 4 * stride + x),
                zxv_number(half_bits(channel / 255)));
      }
    }
    first /= 2;
  }
  for (int size = first; size >= 16; size /= 2) {
    prefilter_level(data, w, h, type, output, stride, 0, 4 * (base - size), size,
                    size == base ? blur : sqrt(blur * blur + 1.0 / (size * size)));
  }
  const double sigma[] = {.125, .215, .35, .446, .526, .582};
  for (int i = 0; i < 6; i++) {
    prefilter_level(data, w, h, type, output, stride, 48 * (i + 1), 4 * (base - 16), 16,
                    sqrt(blur * blur + sigma[i] * sigma[i]));
  }
  return target;
}

static zx_value dispose_generator(zx_value obj, zx_value args) {
  (void)args;
  if (u_is_function(u_get(obj, "_release"))) {
    zxv_method0(obj, "_release");
  }
  u_set(obj, "_makeTarget", zxv_undefined());
  u_set(obj, "_renderer", zxv_undefined());
  return zxv_undefined();
}

static zx_value scene_environment(zx_value cap, zx_value args) {
  zx_value self = u_at(cap, 0), api = u_at(cap, 1), renderer = u_get(self, "_renderer"),
           opts = u_at(args, 4);
  double size =
      u_is_object(opts) ? zxv_as_number(three_option(u_get(opts, "size"), 256)) : 256;
  if (!u_is_object(renderer) || !(size >= 16 && size < 16384)) {
    zxv_throw(zxv_string("Expected a live generator and a cube size of at least 16"));
  }
  int n = 16;
  while (n * 2 <= size) {
    n *= 2;
  }
  zx_value cube = zxv_call2(u_get(api, "WebGLCubeRenderTarget"), zxv_number(n),
                            zxv_record("type", zxv_number(1016)));
  zx_value camera = zxv_call3(u_get(api, "CubeCamera"), three_option(u_at(args, 2), .1),
                              three_option(u_at(args, 3), 100), cube);
  if (u_is_object(opts) && u_is_object(u_get(opts, "position"))) {
    zxv_method1(u_get(camera, "position"), "copy", u_get(opts, "position"));
  }
  zxv_method2(camera, "update", renderer, u_at(args, 0));
  zx_value result =
      prefilter(zxv_list(self, zxv_number(2)),
                zxv_list(u_get(cube, "texture"), three_option(u_at(args, 1), 0)));
  u_set(result, "depthBuffer", zxv_boolean(1));
  zxv_method0(cube, "dispose");
  return result;
}

static zx_value make_generator(zx_value api, zx_value args) {
  zx_value make_target = u_get(api, "WebGLRenderTarget");
  zx_value obj = zxv_record("_makeTarget", make_target, "_renderer", u_at(args, 0));
  u_set(obj, "fromEquirectangular", u_bind(prefilter, obj, 0, 0));
  u_set(obj, "fromScene", zxv_bind(scene_environment, zxv_list(obj, api)));
  u_set(obj, "fromCubemap", u_bind(prefilter, obj, 1, 0));
  u_set(obj, "dispose", zxv_bind(dispose_generator, obj));
  zx_value graphics = u_get(u_at(args, 0), "_graphics");
  if (u_is_object(graphics)) {
    zxv_method1(graphics, "attachGenerator", obj);
  }
  return obj;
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
