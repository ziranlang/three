#ifndef THREE_TRANSFERS_H
#define THREE_TRANSFERS_H

// Render targets own their storage. Uploaded 2D texture pixels stay separate
// from image.data so copies do not mutate application-owned input buffers.
static zx_value allocate_color(zx_value image) {
  double n = 4 * u_num(image, "width") * u_num(image, "height");
  if (!(n > 0 && n <= 2147483647 && floor(n) == n)) {
    zxv_throw(zxv_string("Invalid RGBA dimensions"));
  }
  zx_value data = u_get(image, "data");
  if (!zxv_is_array(data) || u_length(data) != (size_t)n) {
    data = zxv_array();
    for (size_t i = 0; i < (size_t)n; i++) {
      u_push(data, zxv_number(0));
    }
    u_set(image, "data", data);
  }
  return data;
}

static zx_value transfer_image(zx_value texture, int level) {
  zx_value target = u_get(texture, "renderTarget");
  if (u_is_object(target)) {
    return target_image(target, 0, level);
  }
  if (level < 0 || level > 30 || u_num(texture, "format") != 1023) {
    zxv_throw(zxv_string("Expected a 2D RGBA mip level"));
  }
  zx_value source = u_get(texture, "image"), levels = u_get(texture, "_uploadedLevels"),
           version = u_get(texture, "version");
  if (!zxv_is_array(levels) ||
      !zxv_equal(version, u_get(texture, "_uploadedVersion"))) {
    levels = zxv_array();
    u_set(texture, "_uploadedLevels", levels);
    u_set(texture, "_uploadedVersion", version);
  }
  zx_value image = u_at(levels, level);
  if (u_is_object(image)) {
    return image;
  }
  int width = (int)u_num(source, "width") >> level,
      height = (int)u_num(source, "height") >> level;
  image = zxv_record("width", zxv_number(width), "height", zxv_number(height));
  zx_value data = allocate_color(image),
           pixels =
               u_get(level ? u_at(u_get(texture, "mipmaps"), level) : source, "data");
  if (zxv_truth(pixels)) {
    if (u_length(data) != u_num(pixels, "length")) {
      zxv_throw(zxv_string("Expected RGBA texture pixels"));
    }
    for (size_t i = 0; i < u_length(data); i++) {
      zxv_set(data, zxv_number(i), zxv_get(pixels, zxv_number(i)));
    }
  }
  zxv_set(levels, zxv_number(level), image);
  if (!level && u_is_function(u_get(texture, "onUpdate"))) {
    zxv_method1(texture, "onUpdate", texture);
  }
  return image;
}

static void transfer_rect(zx_value src, zx_value dst, zx_value start, zx_value end,
                          zx_value position, int framebuffer) {
  int sw = (int)u_num(src, "width"), sh = (int)u_num(src, "height"),
      dw = (int)u_num(dst, "width"), dh = (int)u_num(dst, "height");
  int x = zxv_truth(start) ? (int)u_num(start, "x") : 0,
      y = zxv_truth(start) ? (int)u_num(start, "y") : 0;
  int dx = zxv_truth(position) ? (int)u_num(position, "x") : 0,
      dy = zxv_truth(position) ? (int)u_num(position, "y") : 0;
  int w = framebuffer      ? dw
          : zxv_truth(end) ? (int)u_num(end, "x") - x
                           : sw,
      h = framebuffer      ? dh
          : zxv_truth(end) ? (int)u_num(end, "y") - y
                           : sh;
  if (x < 0 || y < 0 || dx < 0 || dy < 0 || w < 0 || h < 0 || w > sw - x ||
      h > sh - y || w > dw - dx || h > dh - dy) {
    zxv_throw(zxv_string("Texture copy exceeds image bounds"));
  }
  zx_value from = allocate_color(src), to = allocate_color(dst);
  if (zxv_equal(from, to)) {
    from = zxv_method0(from, "slice");
  }
  for (int j = 0; j < h; j++) {
    size_t in = 4 * ((size_t)(y + j) * sw + x), out = 4 * ((size_t)(dy + j) * dw + dx);
    for (size_t k = 0; k < 4 * (size_t)w; k++) {
      zxv_set(to, zxv_number(out + k), u_at(from, in + k));
    }
  }
}

static zx_value read_region(zx_value args, zx_value unused) {
  (void)unused;
  read_target_pixels(args);
  return u_at(args, 5);
}

static zx_value controller_space(zx_value cap, zx_value args) {
  zx_value controllers = u_at(cap, 0), key = u_at(args, 0),
           controller = zxv_get(controllers, key);
  if (!u_is_object(controller)) {
    controller = zxv_call0(u_at(cap, 1));
    zxv_set(controllers, key, controller);
  }
  const char *method[] = {"getTargetRaySpace", "getGripSpace", "getHandSpace"};
  return zxv_call0(u_get(controller, method[u_int(cap, 2)]));
}

static zx_value xr_manager(zx_value builder) {
  zx_value xr = zxv_record("enabled", zxv_boolean(0), "isPresenting", zxv_boolean(0),
                           "cameraAutoUpdate", zxv_boolean(1)),
           controllers = zxv_array();
  const char *keys[] = {"getController", "getControllerGrip", "getHand"};
  for (int i = 0; i < 3; i++) {
    u_set(xr, keys[i],
          zxv_bind(
              controller_space,
              zxv_list(controllers, u_get(builder, "WebXRController"), zxv_number(i))));
  }
  return xr;
}
#endif
