#ifndef THREE_RENDER_STATE_H
#define THREE_RENDER_STATE_H

// The logical canvas rectangles survive target changes. Active rectangles are
// in framebuffer pixels, including the canvas pixel ratio only on the screen.
static void use_rectangle(zx_value self, int viewport, int restore) {
  zx_value rect = u_get(self, viewport ? "_viewport" : "_scissor");
  zx_value current = u_get(self, viewport ? "_currentViewport" : "_currentScissor");
  zxv_method1(current, "copy", rect);
  zxv_method1(current, "multiplyScalar", u_get(self, "_pixelRatio"));
  if (restore) {
    zxv_method0(current, "floor");
  } else {
    zxv_method0(current, "round");
  }
}

static void select_target(zx_value self, zx_value target, zx_value face,
                          zx_value level) {
  zx_value graphics = u_get(self, "_graphics");
  if (u_is_object(graphics)) {
    u_set(self, "_gpuTarget", zxv_method1(graphics, "select", target));
  }
  u_set(self, "_target", target);
  u_set(self, "_face", three_option(face, 0));
  u_set(self, "_level", three_option(level, 0));
  if (u_is_object(target)) {
    zxv_method1(u_get(self, "_currentViewport"), "copy", u_get(target, "viewport"));
    zxv_method1(u_get(self, "_currentScissor"), "copy", u_get(target, "scissor"));
    u_set(self, "_activeTest", u_get(target, "scissorTest"));
  } else {
    use_rectangle(self, 1, 1);
    use_rectangle(self, 0, 1);
    u_set(self, "_activeTest", u_get(self, "_scissorTest"));
  }
}

static double clear_channel(double v, int type) {
  if (type == 1016) {
    return half_bits(v);
  }
  if (type == 1015) {
    return single_precision(v);
  }
  return floor(fmin(1, fmax(0, v)) * 255 + 0.5);
}

// Keep the CPU attachments used by readRenderTargetPixels and texture copies
// in sync. A scissored clear preserves pixels outside the rectangle.
static void clear_attachment(zx_value self, zx_value image, int type, int channels,
                             const char *key, const double *values) {
  int w = (int)u_num(image, "width"), h = (int)u_num(image, "height");
  zx_value pixels = u_get(image, key);
  size_t length = (size_t)w * h * channels;
  if (!zxv_is_array(pixels) || u_length(pixels) != length) {
    pixels = zxv_array();
    for (size_t i = 0; i < length; i++) {
      u_push(pixels, zxv_number(0));
    }
    u_set(image, key, pixels);
  }
  int left = 0, bottom = 0, right = w, top = h;
  if (zxv_truth(u_get(self, "_activeTest"))) {
    zx_value rect = u_get(self, "_currentScissor");
    int x = (int)u_num(rect, "x"), y = (int)u_num(rect, "y");
    left = (int)fmax(0, x);
    bottom = (int)fmax(0, y);
    right = (int)fmin(w, x + u_num(rect, "z"));
    top = (int)fmin(h, y + u_num(rect, "w"));
  }
  double encoded[4];
  for (int c = 0; c < channels; c++) {
    encoded[c] = channels == 4 ? clear_channel(values[c], type) : values[c];
  }
  for (int y = bottom; y < top; y++) {
    for (int x = left; x < right; x++) {
      for (int c = 0; c < channels; c++) {
        zxv_set(pixels, zxv_number(((size_t)y * w + x) * channels + c),
                zxv_number(encoded[c]));
      }
    }
  }
}

static void clear_buffers(zx_value self, int color, int depth, int stencil) {
  zx_value target = u_get(self, "_target"), canvas = u_get(self, "domElement");
  if (zxv_truth(u_get(self, "_gpuTarget"))) {
    zxv_method3(u_get(self, "_graphics"), "clear", zxv_boolean(color),
                zxv_boolean(depth), zxv_boolean(stencil));
    return;
  }
  int screen = !u_is_object(target);
  zx_value texture = screen ? zxv_undefined() : u_get(target, "texture");
  zx_value image = screen ? canvas
                          : target_image(target, (int)u_num(self, "_face"),
                                         (int)u_num(self, "_level"));
  if (color) {
    zx_value col = u_get(self, "_clearColor");
    double a = u_num(self, "_clearAlpha");
    double factor =
        zxv_truth(u_get(u_get(self, "_attributes"), "premultipliedAlpha")) ? a : 1;
    double rgba[] = {u_num(col, "r") * factor, u_num(col, "g") * factor,
                     u_num(col, "b") * factor, a};
    clear_attachment(self, image, screen ? 1009 : (int)u_num(texture, "type"), 4,
                     "data", rgba);
  }
  zx_value attributes = screen ? u_get(self, "_attributes") : target;
  if (depth && zxv_truth(u_get(attributes, screen ? "depth" : "depthBuffer"))) {
    double farPlane[] = {1};
    clear_attachment(self, image, 0, 1, "_depth", farPlane);
  }
  if (stencil && zxv_truth(u_get(attributes, screen ? "stencil" : "stencilBuffer"))) {
    double zero[] = {0};
    clear_attachment(self, image, 0, 1, "_stencil", zero);
  }
}

enum {
  VIEW_SET,
  VIEW_GET,
  VIEW_CURRENT,
  SCISSOR_SET,
  SCISSOR_GET,
  TEST_SET,
  TEST_GET,
  TARGET_SET,
  TARGET_GET,
  FACE_GET,
  LEVEL_GET,
  STATE_RESET,
  COLOR_SET,
  COLOR_GET,
  ALPHA_SET,
  ALPHA_GET,
  CLEAR_ALL,
  CLEAR_COLOR,
  CLEAR_DEPTH,
  CLEAR_STENCIL,
  CONTEXT_ATTRIBUTES
};

static zx_value render_state(zx_value capture, zx_value args) {
  int op = u_int(capture, 1);
  zx_value self = u_at(capture, 0), arg = u_at(args, 0);
  switch (op) {
  case VIEW_SET:
  case SCISSOR_SET: {
    zx_value rect = u_get(self, op == VIEW_SET ? "_viewport" : "_scissor");
    if (u_is_object(arg)) {
      zxv_method1(rect, "copy", arg);
    } else {
      zxv_call(u_get(rect, "set"), args);
    }
    use_rectangle(self, op == VIEW_SET, 0);
    break;
  }
  case VIEW_GET:
    return zxv_method1(arg, "copy", u_get(self, "_viewport"));
  case VIEW_CURRENT:
    return zxv_method1(arg, "copy", u_get(self, "_currentViewport"));
  case SCISSOR_GET:
    return zxv_method1(arg, "copy", u_get(self, "_scissor"));
  case TEST_SET:
    u_set(self, "_scissorTest", arg);
    u_set(self, "_activeTest", arg);
    break;
  case TEST_GET:
    return u_get(self, "_scissorTest");
  case TARGET_SET:
    select_target(self, arg, u_at(args, 1), u_at(args, 2));
    break;
  case TARGET_GET:
    return u_get(self, "_target");
  case FACE_GET:
    return u_get(self, "_face");
  case LEVEL_GET:
    return u_get(self, "_level");
  case STATE_RESET:
    if (u_is_object(u_get(self, "_graphics"))) {
      select_target(self, zxv_null(), zxv_number(0), zxv_number(0));
      break;
    }
    u_set(self, "_target", zxv_null());
    u_number(self, "_face", 0);
    u_number(self, "_level", 0);
    break;
  case COLOR_SET:
    zxv_method1(u_get(self, "_clearColor"), "set", arg);
    u_set(self, "_clearAlpha", three_option(u_at(args, 1), 1));
    break;
  case COLOR_GET:
    return zxv_method1(arg, "copy", u_get(self, "_clearColor"));
  case ALPHA_SET:
    u_set(self, "_clearAlpha", arg);
    break;
  case ALPHA_GET:
    return u_get(self, "_clearAlpha");
  case CLEAR_ALL:
    clear_buffers(self, zxv_truth(three_option(arg, 1)),
                  zxv_truth(three_option(u_at(args, 1), 1)),
                  zxv_truth(three_option(u_at(args, 2), 1)));
    break;
  case CLEAR_COLOR:
  case CLEAR_DEPTH:
  case CLEAR_STENCIL:
    clear_buffers(self, op == CLEAR_COLOR, op == CLEAR_DEPTH, op == CLEAR_STENCIL);
    break;
  case CONTEXT_ATTRIBUTES:
    return u_get(self, "_attributes");
  }
  return zxv_undefined();
}

static void bind_render_state(zx_value obj, zx_value opts, zx_value api) {
  const char *methods[] = {"setViewport",
                           "getViewport",
                           "getCurrentViewport",
                           "setScissor",
                           "getScissor",
                           "setScissorTest",
                           "getScissorTest",
                           "setRenderTarget",
                           "getRenderTarget",
                           "getActiveCubeFace",
                           "getActiveMipmapLevel",
                           "resetState",
                           "setClearColor",
                           "getClearColor",
                           "setClearAlpha",
                           "getClearAlpha",
                           "clear",
                           "clearColor",
                           "clearDepth",
                           "clearStencil",
                           "getContextAttributes"};
  for (size_t i = 0; i < u_count(methods); i++) {
    u_set(obj, methods[i], u_bind(render_state, obj, i, 0));
  }
  const char *flags[] = {"autoClear", "autoClearColor", "autoClearDepth",
                         "autoClearStencil", "sortObjects"};
  for (size_t i = 0; i < u_count(flags); i++) {
    u_set(obj, flags[i], zxv_boolean(1));
  }
  u_set(obj, "debug",
        zxv_record("checkShaderErrors", zxv_boolean(1), "onShaderError", zxv_null()));
  u_set(obj, "clippingPlanes", zxv_array());
  u_set(obj, "localClippingEnabled", zxv_boolean(0));
  u_set(obj, "outputColorSpace", zxv_string("srgb"));
  u_number(obj, "toneMapping", 0);
  u_number(obj, "toneMappingExposure", 1);
  u_number(obj, "transmissionResolutionScale", 1);
  if (!u_is_object(opts)) {
    opts = zxv_object();
  }
  zx_value attributes = zxv_record("alpha", zxv_boolean(1));
  const char *options[] = {
      "depth",     "premultipliedAlpha",    "stencil",
      "antialias", "preserveDrawingBuffer", "failIfMajorPerformanceCaveat"};
  for (size_t i = 0; i < u_count(options); i++) {
    zx_value value = u_get(opts, options[i]);
    u_set(attributes, options[i], u_is_undefined(value) ? zxv_boolean(i < 2) : value);
  }
  u_set(obj, "_attributes", attributes);
  u_set(obj, "_clearColor", zxv_call1(u_get(api, "Color"), zxv_number(0)));
  u_number(obj, "_clearAlpha", zxv_truth(u_get(opts, "alpha")) ? 0 : 1);
  double w = u_num(obj, "_width"), h = u_num(obj, "_height");
  u_set(obj, "_viewport", vector(4, 0, 0, w, h));
  u_set(obj, "_scissor", vector(4, 0, 0, w, h));
  u_set(obj, "_currentViewport", vector(4, 0, 0, 0, 1));
  u_set(obj, "_currentScissor", vector(4, 0, 0, 0, 1));
  u_set(obj, "_scissorTest", zxv_boolean(0));
  select_target(obj, zxv_null(), zxv_number(0), zxv_number(0));
}
#endif
