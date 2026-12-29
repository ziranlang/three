#ifndef THREE_PANORAMA_H
#define THREE_PANORAMA_H
#include "space.h"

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

static size_t panorama_offset(int w, int h, XYZ direction) {
  const double pi = 3.141592653589793;
  int x = (int)floor((.5 + atan2(direction.z, direction.x) / (2 * pi)) * w);
  int y = (int)floor((.5 + asin(fmin(1, fmax(-1, direction.y))) / pi) * h);
  return 4 * ((size_t)(y >= h ? h - 1 : y) * w + (x >= w ? 0 : x));
}
#endif
