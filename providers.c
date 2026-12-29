#include "core.h"
#include "environment.h"
#include "render_state.h"
#include "transfers.h"

/* The host owns the actual ES context. Expose the same numeric format tokens
 * to portable clients, including the packed types used for HDR textures. */
typedef struct {
  int type;
  const char *name;
  unsigned token;
} FormatToken;

static const FormatToken formats[] = {{1009, "UNSIGNED_BYTE", 0x1401},
                                      {1010, "BYTE", 0x1400},
                                      {1011, "SHORT", 0x1402},
                                      {1012, "UNSIGNED_SHORT", 0x1403},
                                      {1013, "INT", 0x1404},
                                      {1014, "UNSIGNED_INT", 0x1405},
                                      {1015, "FLOAT", 0x1406},
                                      {1016, "HALF_FLOAT", 0x140B},
                                      {1017, "UNSIGNED_SHORT_4_4_4_4", 0x8033},
                                      {1018, "UNSIGNED_SHORT_5_5_5_1", 0x8034},
                                      {1020, "UNSIGNED_INT_24_8", 0x84FA},
                                      {1021, "ALPHA", 0x1906},
                                      {1022, "RGB", 0x1907},
                                      {1023, "RGBA", 0x1908},
                                      {1026, "DEPTH_COMPONENT", 0x1902},
                                      {1027, "DEPTH_STENCIL", 0x84F9},
                                      {1028, "RED", 0x1903},
                                      {1029, "RED_INTEGER", 0x8D94},
                                      {1030, "RG", 0x8227},
                                      {1031, "RG_INTEGER", 0x8228},
                                      {1033, "RGBA_INTEGER", 0x8D99},
                                      {35902, "UNSIGNED_INT_5_9_9_9_REV", 0x8C3E},
                                      {35899, "UNSIGNED_INT_10F_11F_11F_REV", 0x8C3B}};

static zx_value convert_format(zx_value context, zx_value args) {
  int type = u_int(args, 0);
  for (size_t i = 0; i < u_count(formats); i++) {
    if (formats[i].type == type) {
      return u_get(context, formats[i].name);
    }
  }
  return zxv_null();
}

static zx_value make_utils(zx_value unused, zx_value args) {
  (void)unused;
  return zxv_record("convert", zxv_bind(convert_format, u_at(args, 0)));
}

static zx_value canvas_tick(zx_value props, zx_value args) {
  zx_value loop = u_get(props, "_loop");
  if (u_is_function(loop)) {
    zxv_call2(loop, u_at(args, 0), zxv_undefined());
  }
  return zxv_boolean(u_is_function(u_get(props, "_loop")));
}

static zx_value current_scene(zx_value props, zx_value args) {
  (void)args;
  return u_get(props, "_scene");
}

static zx_value create_canvas(zx_value build, zx_value args) {
  (void)args;
  zx_value props =
      zxv_record("style", zxv_string("display:block;width:300px;height:150px"),
                 "children", zxv_array(), "flat", zxv_boolean(1));
  u_set(props, "_scene", zxv_array());
  u_set(props, "onFrame", zxv_bind(canvas_tick, props));
  u_set(props, "children", zxv_bind(current_scene, props));
  zx_value canvas = zxv_call1(build, props);
  u_set(canvas, "_canvasProps", props);
  u_set(canvas, "style", zxv_record("display", zxv_string("block")));
  u_number(canvas, "width", 300);
  u_number(canvas, "height", 150);
  return canvas;
}

static zx_value buffer_dimension(zx_value renderer, const char *axis) {
  return zxv_number(floor(u_num(renderer, axis) * u_num(renderer, "_pixelRatio")));
}

static void resize_canvas(zx_value renderer, int update_style) {
  zx_value canvas = u_get(renderer, "domElement");
  double w = u_num(renderer, "_width"), h = u_num(renderer, "_height");
  zxv_invoke(u_get(u_get(renderer, "_viewport"), "set"), zxv_number(0), zxv_number(0),
             zxv_number(w), zxv_number(h));
  use_rectangle(renderer, 1, 0);
  u_set(canvas, "width", buffer_dimension(renderer, "_width"));
  u_set(canvas, "height", buffer_dimension(renderer, "_height"));
  if (update_style) {
    zx_value style = u_get(canvas, "style");
    u_set(style, "width", u_pixels("", w, "px"));
    u_set(style, "height", u_pixels("", h, "px"));
  }
  /* Without explicit CSS lengths, intrinsic canvas dimensions control layout. */
  zx_value style = u_get(canvas, "style"), width = u_get(style, "width"),
           height = u_get(style, "height");
  if (u_is_undefined(width)) {
    width = u_pixels("", u_num(canvas, "width"), "px");
  }
  if (u_is_undefined(height)) {
    height = u_pixels("", u_num(canvas, "height"), "px");
  }
  if (u_is_object(u_get(renderer, "_graphics"))) {
    return;
  }
  u_set(u_get(canvas, "_canvasProps"), "style",
        zxv_concat(zxv_concat(zxv_string("display:block;width:"), width),
                   zxv_concat(zxv_string(";height:"), height)));
}

/* Submission statistics are collected before the platform draws or culls. */
static zx_value count_draw(zx_value stats, zx_value args) {
  zx_value node = u_at(args, 0), geometry = u_get(node, "geometry");
  if (!u_is_object(geometry) || !u_is(u_get(node, "type"), "Mesh")) {
    return zxv_undefined();
  }
  zx_value index = u_get(geometry, "index"), attrs = u_get(geometry, "attributes");
  int triangles = 0;
  if (u_is_object(index)) {
    triangles = (int)u_num(index, "count") / 3;
  } else if (u_is_object(attrs) && u_is_object(u_get(attrs, "position"))) {
    triangles = (int)u_num(u_get(attrs, "position"), "count") / 3;
  } else {
    zx_value tag = u_get(geometry, "tag"),
             values = u_get(u_get(geometry, "props"), "args");
    if (u_is(tag, "boxGeometry")) {
      triangles = 12;
    }
    if (u_is(tag, "planeGeometry")) {
      triangles = 2;
    }
    if (u_is(tag, "sphereGeometry")) {
      triangles = 2 * u_int(values, 1) * (u_int(values, 2) - 1);
    }
    if (u_is(tag, "circleGeometry")) {
      triangles = u_int(values, 1);
    }
  }
  zx_value group = u_at(args, 1), range = u_get(geometry, "drawRange");
  double first = 0, last = 3.0 * triangles;
  if (u_is_object(range)) {
    first = u_num(range, "start");
    last = fmin(last, first + u_num(range, "count"));
  }
  if (u_is_object(group)) {
    first = fmax(first, u_num(group, "start"));
    last = fmin(last, u_num(group, "start") + u_num(group, "count"));
  }
  triangles = (int)(fmax(0, last - first) / 3);
  if (triangles > 0) {
    u_number(stats, "calls", u_num(stats, "calls") + 1);
    u_number(stats, "triangles", u_num(stats, "triangles") + triangles);
  }
  return zxv_undefined();
}

#include "offscreen.h"
#include "draw_queue.h"

static void submit_scene(zx_value renderer, zx_value scene, zx_value camera) {
  zx_value graphics = u_get(renderer, "_graphics");
  if (u_is_object(graphics) && !u_is_object(u_get(renderer, "_target"))) {
    if (!zxv_truth(zxv_method1(graphics, "begin", scene))) {
      return;
    }
  } else {
    zx_value props = u_get(u_get(renderer, "domElement"), "_canvasProps");
    zx_value view = zxv_object(), look = u_get(u_get(camera, "props"), "lookAt");
    const char *keys[] = {"fov", "near", "far", "zoom", "view"};
    for (size_t i = 0; i < u_count(keys); i++) {
      zx_value value = u_get(camera, keys[i]);
      if (!u_is_null(value) && !u_is_undefined(value)) {
        u_set(view, keys[i], value);
      }
    }
    u_set(view, "position", zxv_call0(u_get(u_get(camera, "position"), "toArray")));
    if (zxv_is_array(look)) {
      u_set(view, "lookAt", look);
    } else {
      u_set(view, "rotation", zxv_call0(u_get(u_get(camera, "rotation"), "toArray")));
    }
    if (u_is_object(u_get(renderer, "_target"))) {
      zx_value background = u_get(scene, "background"),
               previous = u_get(renderer, "_clearColor"),
               alpha = u_get(renderer, "_clearAlpha");
      int solid = u_is_object(background) && zxv_truth(u_get(background, "isColor"));
      if (solid) {
        u_set(renderer, "_clearColor", background);
        u_number(renderer, "_clearAlpha", 1);
      }
      if (solid || zxv_truth(u_get(renderer, "autoClear"))) {
        clear_buffers(renderer, zxv_truth(u_get(renderer, "autoClearColor")),
                      zxv_truth(u_get(renderer, "autoClearDepth")),
                      zxv_truth(u_get(renderer, "autoClearStencil")));
      }
      u_set(renderer, "_clearColor", previous);
      u_set(renderer, "_clearAlpha", alpha);
    } else {
      u_set(props, "orthographic",
            zxv_boolean(zxv_truth(u_get(camera, "isOrthographicCamera"))));
      u_set(props, "camera", view);
      u_set(props, "_scene", scene);
    }
  }
  zx_value stats = u_get(u_get(renderer, "info"), "render");
  u_number(stats, "calls", 0);
  u_number(stats, "triangles", 0);
  u_number(stats, "frame", u_num(stats, "frame") + 1);
  submit_queues(renderer, scene, camera, stats);
}

enum {
  SET_SIZE,
  SET_BUFFER_SIZE,
  GET_SIZE,
  BUFFER_SIZE,
  SET_RATIO,
  GET_RATIO,
  GET_CONTEXT,
  RENDER,
  READ_PIXELS,
  READ_ASYNC,
  INIT_TARGET,
  INIT_TEXTURE,
  COPY_FRAME,
  COPY_TEXTURE,
  OPAQUE_SORT,
  TRANSPARENT_SORT,
  ANIMATION_LOOP,
  DIRECT_DRAW,
  DISPOSE
};

static zx_value renderer_op(zx_value captured, zx_value args) {
  zx_value self = u_at(captured, 0), canvas = u_get(self, "domElement"),
           arg = u_at(args, 0);
  int action = u_int(captured, 1);
  switch (action) {
  case SET_SIZE:
  case SET_BUFFER_SIZE:
    u_set(self, "_width", arg);
    u_set(self, "_height", u_at(args, 1));
    if (action == SET_BUFFER_SIZE) {
      u_set(self, "_pixelRatio", u_at(args, 2));
    }
    resize_canvas(self,
                  action == SET_SIZE && !zxv_equal(u_at(args, 2), zxv_boolean(0)));
    break;
  case SET_RATIO:
    if (!u_is_undefined(arg)) {
      u_set(self, "_pixelRatio", arg);
      resize_canvas(self, 0);
    }
    break;
  case GET_RATIO:
    return u_get(self, "_pixelRatio");
  case GET_SIZE:
    return zxv_call2(u_get(arg, "set"), u_get(self, "_width"), u_get(self, "_height"));
  case BUFFER_SIZE:
    return zxv_call2(u_get(arg, "set"), buffer_dimension(self, "_width"),
                     buffer_dimension(self, "_height"));
  case GET_CONTEXT:
    return u_get(self, "_context");
  case RENDER:
    submit_scene(self, arg, u_at(args, 1));
    break;
  case READ_PIXELS:
    read_target_pixels(args);
    break;
  case READ_ASYNC: {
    zx_value p = zxv_awaitable_new(), out = zxv_protect(zxv_bind(read_region, args));
    zxv_awaitable_settle(p, u_at(out, 1), !zxv_truth(u_at(out, 0)));
    return p;
  }
  case INIT_TARGET: {
    int count = zxv_is_array(u_get(u_get(arg, "texture"), "image")) ? 6 : 1;
    for (int i = 0; i < count; i++) {
      allocate_color(target_image(arg, i, 0));
    }
    break;
  }
  case INIT_TEXTURE:
    transfer_image(arg, 0);
    break;
  case COPY_FRAME: {
    zx_value target = u_get(self, "_target"),
             src = u_is_object(target) ? target_image(target, (int)u_num(self, "_face"),
                                                      (int)u_num(self, "_level"))
                                       : canvas;
    transfer_rect(src, transfer_image(arg, u_int(args, 2)), u_at(args, 1), zxv_null(),
                  zxv_null(), 1);
    break;
  }
  case COPY_TEXTURE: {
    zx_value region = u_at(args, 2), dest = u_at(args, 1);
    if (!zxv_equal(u_get(arg, "type"), u_get(dest, "type"))) {
      zxv_throw(zxv_string("Expected matching texture component types"));
    }
    transfer_rect(
        transfer_image(arg, u_int(args, 4)), transfer_image(dest, u_int(args, 5)),
        zxv_truth(region) ? u_get(region, "min") : zxv_null(),
        zxv_truth(region) ? u_get(region, "max") : zxv_null(), u_at(args, 3), 0);
    break;
  }
  case OPAQUE_SORT:
  case TRANSPARENT_SORT:
    u_set(self, action == OPAQUE_SORT ? "_opaqueSort" : "_transparentSort", arg);
    break;
  case ANIMATION_LOOP:
    u_set(u_get(canvas, "_canvasProps"), "_loop", arg);
    break;
  case DIRECT_DRAW:
    direct_triangles(self, arg, u_at(args, 2), u_at(args, 3), u_at(args, 4),
                     u_at(args, 5));
    count_draw(u_get(u_get(self, "info"), "render"),
               zxv_list(u_at(args, 4), u_at(args, 5)));
    break;
  case DISPOSE: {
    if (u_is_object(u_get(self, "_graphics"))) {
      return zxv_method0(u_get(self, "_graphics"), "dispose");
    }
    zx_value props = u_get(canvas, "_canvasProps");
    u_set(props, "_loop", zxv_null());
    u_set(props, "_scene", zxv_array());
    u_set(props, "camera", zxv_undefined());
    break;
  }
  }
  return zxv_undefined();
}

static zx_value make_renderer(zx_value builder, zx_value args) {
  zx_value opts = u_at(args, 0),
           canvas = u_is_object(opts) ? u_get(opts, "canvas") : zxv_undefined();
  zx_value supplied = u_is_object(opts) ? u_get(opts, "context") : zxv_undefined();
  if (u_is_object(supplied)) {
    if (!u_is_undefined(canvas) && !zxv_equal(canvas, u_get(supplied, "canvas"))) {
      zxv_throw(zxv_string("The WebGL context belongs to another canvas"));
    }
    canvas = u_get(supplied, "canvas");
  }
  if (u_is_undefined(canvas)) {
    canvas = zxv_call0(u_get(builder, "createCanvasElement"));
  }
  if (!u_is_object(canvas) ||
      (!u_is_object(supplied) && !u_is_object(u_get(canvas, "_canvasProps")))) {
    zxv_throw(zxv_string("WebGLRenderer needs a Three canvas"));
  }
  zx_value context = zxv_object();
  for (size_t i = 0; i < u_count(formats); i++) {
    u_number(context, formats[i].name, formats[i].token);
  }
  zx_value stats = zxv_record("frame", zxv_number(0), "calls", zxv_number(0),
                              "triangles", zxv_number(0));
  zx_value obj =
      zxv_record("domElement", canvas, "_pixelRatio", zxv_number(1), "_width",
                 u_get(canvas, "width"), "_height", u_get(canvas, "height"));
  bind_render_state(obj, opts, builder);
  u_set(obj, "isWebGLRenderer", zxv_boolean(1));
  zxv_define_property(obj, zxv_string("coordinateSystem"),
                      zxv_record("value", zxv_number(2000)));
  u_set(obj, "info", zxv_record("render", stats));
  u_set(obj, "_context", context);
  u_set(obj, "xr", xr_manager(builder));
  u_set(obj, "extensions", zxv_object());
  const char *names[] = {"setSize",
                         "setDrawingBufferSize",
                         "getSize",
                         "getDrawingBufferSize",
                         "setPixelRatio",
                         "getPixelRatio",
                         "getContext",
                         "render",
                         "readRenderTargetPixels",
                         "readRenderTargetPixelsAsync",
                         "initRenderTarget",
                         "initTexture",
                         "copyFramebufferToTexture",
                         "copyTextureToTexture",
                         "setOpaqueSort",
                         "setTransparentSort",
                         "setAnimationLoop",
                         "renderBufferDirect",
                         "dispose"};
  for (int i = 0; i <= DISPOSE; i++) {
    u_set(obj, names[i], u_bind(renderer_op, obj, i, 0));
  }
  if (u_is_object(supplied)) {
    zxv_call2(u_get(builder, "attachWebGL"), obj, supplied);
  }
  return obj;
}

zx_value three_providers(zx_value api) {
  zx_value canvas = zxv_bind(create_canvas, u_get(api, "Canvas"));
  u_set(api, "createCanvasElement", canvas);
  u_set(api, "WebGLRenderer", zxv_bind(make_renderer, api));
  u_set(api, "WebGLUtils", zxv_bind(make_utils, zxv_null()));
  u_set(api, "PMREMGenerator", zxv_bind(make_generator, api));
  return api;
}
