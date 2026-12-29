#include "core.h"
#include "matrices.h"
#include "vectors.h"
#include "color.h"
#include "panorama.h"

/* Image data stays in the source while samplers copy their own UV transforms.
 * Render targets resize their attachments together and dispatch disposal on
 * storage changes. No graphics context is needed for these operations. */
static zx_value source_image(zx_value image) {
  if (zxv_truth(u_get(image, "isDataTexture"))) {
    image = u_get(image, "image");
  }
  zx_value data = u_get(image, "data");
  if (u_is_undefined(data) || u_is_null(data)) {
    return zxv_object();
  }
  zx_value result =
      zxv_record("width", u_get(image, "width"), "height", u_get(image, "height"),
                 "data", zxv_method0(data, "slice"));
  if (zxv_is_array(data)) {
    u_set(result, "type", zxv_string("Array"));
  }
  return result;
}

static zx_value source_method(zx_value captured, zx_value args) {
  zx_value obj = u_at(captured, 0), data = u_get(obj, "data"), target = u_at(args, 0);
  if (u_int(captured, 1) == 0) {
    if (!u_is_object(data)) {
      return zxv_call3(u_get(target, "set"), zxv_number(0), zxv_number(0),
                       zxv_number(0));
    }
    zx_value depth = u_get(data, "depth");
    return zxv_call3(u_get(target, "set"), u_get(data, "width"), u_get(data, "height"),
                     zxv_truth(depth) ? depth : zxv_number(0));
  }
  zx_value images = u_is_object(target) ? u_get(target, "images") : zxv_undefined(),
           id = u_get(obj, "uuid");
  if (u_is_object(images) && !u_is_undefined(zxv_get(images, id))) {
    return zxv_get(images, id);
  }
  zx_value image = zxv_string("");
  if (zxv_is_array(data)) {
    image = zxv_array();
    for (size_t i = 0; i < u_length(data); i++) {
      u_push(image, source_image(u_at(data, i)));
    }
  } else if (u_is_object(data)) {
    image = source_image(data);
  }
  zx_value result = zxv_record("uuid", id, "url", image);
  if (u_is_object(images)) {
    zxv_set(images, id, result);
  }
  return result;
}

static zx_value texture_json(zx_value obj, zx_value args) {
  zx_value meta = u_at(args, 0), id = u_get(obj, "uuid");
  zx_value cache = u_is_object(meta) ? u_get(meta, "textures") : zxv_undefined();
  if (u_is_object(cache) && !u_is_undefined(zxv_get(cache, id))) {
    return zxv_get(cache, id);
  }
  zx_value info = zxv_record("version", zxv_number(4.7), "type", zxv_string("Texture"),
                             "generator", zxv_string("Texture.toJSON"));
  zx_value image = zxv_method1(u_get(obj, "source"), "toJSON", meta);
  zx_value out =
      zxv_record("metadata", info, "uuid", id, "image", u_get(image, "uuid"));
  const char *fields[] = {"name",
                          "mapping",
                          "channel",
                          "rotation",
                          "format",
                          "internalFormat",
                          "type",
                          "colorSpace",
                          "minFilter",
                          "magFilter",
                          "anisotropy",
                          "flipY",
                          "generateMipmaps",
                          "premultiplyAlpha",
                          "unpackAlignment"};
  for (size_t i = 0; i < u_count(fields); i++) {
    u_set(out, fields[i], u_get(obj, fields[i]));
  }
  const char *vectors[] = {"repeat", "offset", "center"};
  for (size_t i = 0; i < u_count(vectors); i++) {
    u_set(out, vectors[i], zxv_method0(u_get(obj, vectors[i]), "toArray"));
  }
  u_set(out, "wrap", zxv_list(u_get(obj, "wrapS"), u_get(obj, "wrapT")));
  if (u_length(zxv_keys(u_get(obj, "userData")))) {
    u_set(out, "userData", u_get(obj, "userData"));
  }
  if (zxv_truth(u_get(obj, "isDepthTexture")) &&
      !u_is_null(u_get(obj, "compareFunction"))) {
    u_set(out, "compareFunction", u_get(obj, "compareFunction"));
  }
  if (u_is_object(cache)) {
    zxv_set(cache, id, out);
  }
  return out;
}

static unsigned next_source_id, next_texture_id;

static zx_value mark_source(zx_value obj, zx_value args) {
  if (zxv_equal(u_at(args, 0), zxv_boolean(1))) {
    u_number(obj, "version", u_num(obj, "version") + 1);
  }
  return zxv_undefined();
}

static zx_value source(zx_value data) {
  zx_value obj = zxv_record("isSource", zxv_boolean(1), "data",
                            u_is_undefined(data) ? zxv_null() : data, "dataReady",
                            zxv_boolean(1), "version", zxv_number(0));
  zxv_define_property(obj, zxv_string("id"),
                      zxv_record("value", zxv_number(next_source_id++)));
  u_set(obj, "uuid", three_uuid());
  zxv_define_property(obj, zxv_string("needsUpdate"),
                      zxv_record("set", zxv_bind(mark_source, obj)));
  u_set(obj, "getSize", u_bind(source_method, obj, 0, 0));
  u_set(obj, "toJSON", u_bind(source_method, obj, 1, 0));
  return obj;
}

enum TextureKind {
  TEX,
  TEX_DATA,
  TEX_ARRAY,
  TEX_3D,
  TEX_CANVAS,
  TEX_CUBE,
  TEX_COMPRESSED,
  TEX_COMP_ARRAY,
  TEX_COMP_CUBE,
  TEX_DEPTH,
  TEX_EXTERNAL,
  TEX_FRAMEBUFFER,
  TEX_VIDEO,
  TEX_VIDEO_FRAME,
  TEX_SOURCE
};

enum TextureOp {
  TEX_MATRIX,
  TEX_UV,
  TEX_COPY,
  TEX_CLONE,
  TEX_DISPOSE,
  TEX_SET,
  TEX_RANGE,
  TEX_CLEAR,
  TEX_LAYER,
  TEX_CLEAR_LAYERS,
  TEX_VIDEO_UPDATE,
  TEX_FRAME
};

static const char *texture_name(int kind) {
  const char *names[] = {"Texture",
                         "DataTexture",
                         "DataArrayTexture",
                         "Data3DTexture",
                         "CanvasTexture",
                         "CubeTexture",
                         "CompressedTexture",
                         "CompressedArrayTexture",
                         "CompressedCubeTexture",
                         "DepthTexture",
                         "ExternalTexture",
                         "FramebufferTexture",
                         "VideoTexture",
                         "VideoFrameTexture",
                         "Source"};
  return names[kind];
}

static zx_value texture(int kind, zx_value args);

static void touch_texture(zx_value obj) {
  zx_value src = u_get(obj, "source");
  u_number(obj, "version", u_num(obj, "version") + 1);
  u_number(src, "version", u_num(src, "version") + 1);
}

static zx_value texture_update(zx_value captured, zx_value args) {
  zx_value obj = u_at(captured, 0);
  if (zxv_equal(u_at(args, 0), zxv_boolean(1))) {
    if (u_int(captured, 1)) {
      u_number(obj, "pmremVersion", u_num(obj, "pmremVersion") + 1);
    } else {
      touch_texture(obj);
    }
  }
  return zxv_undefined();
}

/* All samplers of a source see replacements of its image immediately. */
static zx_value texture_image(zx_value obj, zx_value args) {
  zx_value src = u_get(obj, "source");
  if (u_length(args)) {
    zx_value image = u_at(args, 0);
    u_set(src, "data", u_is_undefined(image) ? zxv_null() : image);
  }
  return u_get(src, "data");
}

static zx_value texture_dimension(zx_value captured, zx_value args) {
  (void)args;
  zx_value self = u_at(captured, 0), size = vector(3, 0, 0, 0, 0);
  size = zxv_method1(u_get(self, "source"), "getSize", size);
  return u_get(size, u_int(captured, 1) == 0   ? "x"
                     : u_int(captured, 1) == 1 ? "y"
                                               : "z");
}

static zx_value independent_image(zx_value texture) {
  zx_value image = u_get(texture, "image"), copy = zxv_object();
  if (u_is_object(image) || zxv_is_array(image)) {
    zx_value keys = zxv_keys(image);
    for (size_t i = 0; i < u_length(keys); i++) {
      zx_value key = u_at(keys, i);
      zxv_set(copy, key, zxv_get(image, key));
    }
  }
  return source(copy);
}

static double wrap_uv(double u, int mode) {
  if (u >= 0 && u <= 1) {
    return u;
  }
  if (mode == 1000) {
    return u - floor(u);
  }
  if (mode == 1001) {
    return u < 0 ? 0 : 1;
  }
  if (mode == 1002) {
    return fmod(fabs(floor(u)), 2) == 1 ? ceil(u) - u : u - floor(u);
  }
  return u;
}

static void update_uv(zx_value self) {
  zx_value repeat = u_get(self, "repeat"), center = u_get(self, "center"),
           offset = u_get(self, "offset");
  zxv_invoke(u_get(u_get(self, "matrix"), "setUvTransform"), u_get(offset, "x"),
             u_get(offset, "y"), u_get(repeat, "x"), u_get(repeat, "y"),
             u_get(self, "rotation"), u_get(center, "x"), u_get(center, "y"));
}

static zx_value layer_contains(zx_value self, zx_value args) {
  return zxv_boolean(three_index(u_get(self, "items"), u_at(args, 0)) >= 0);
}

static void copy_sampler(zx_value dest, zx_value src) {
  const char *fields[] = {"name",
                          "source",
                          "renderTarget",
                          "channel",
                          "mapping",
                          "wrapS",
                          "wrapT",
                          "wrapR",
                          "magFilter",
                          "minFilter",
                          "anisotropy",
                          "format",
                          "internalFormat",
                          "type",
                          "rotation",
                          "matrixAutoUpdate",
                          "generateMipmaps",
                          "premultiplyAlpha",
                          "flipY",
                          "unpackAlignment",
                          "colorSpace",
                          "isArrayTexture",
                          "isRenderTargetTexture",
                          "sourceTexture",
                          "compareFunction"};
  for (size_t i = 0; i < u_count(fields); i++) {
    zx_value field = u_get(src, fields[i]);
    if (!u_is_undefined(field)) {
      u_set(dest, fields[i], field);
    }
  }
  const char *copies[] = {"offset", "repeat", "center", "matrix"};
  for (size_t i = 0; i < u_count(copies); i++) {
    zxv_call1(u_get(u_get(dest, copies[i]), "copy"), u_get(src, copies[i]));
  }
  u_set(dest, "mipmaps", zxv_method0(u_get(src, "mipmaps"), "slice"));
  u_set(
      dest, "userData",
      u_get(zxv_json_parse_safe(zxv_json_stringify(u_get(src, "userData"))), "value"));
  touch_texture(dest);
  if (zxv_truth(u_get(dest, "isDepthTexture"))) {
    u_set(dest, "source", independent_image(src));
  }
}

/* A video callback is one-shot. Keep the latest request for cancellation. */
static zx_value video_frame(zx_value context, zx_value args) {
  (void)args;
  zx_value self = u_at(context, 0), video = u_at(context, 1);
  touch_texture(self);
  u_set(self, "_requestVideoFrameCallbackId",
        zxv_method1(video, "requestVideoFrameCallback", u_at(context, 2)));
  return zxv_undefined();
}

static zx_value texture_action(zx_value captured, zx_value args) {
  zx_value self = u_at(captured, 0), arg = u_at(args, 0);
  int op = u_int(captured, 1), kind = u_int(captured, 2);
  if (op == TEX_MATRIX) {
    update_uv(self);
  }
  if (op == TEX_UV) {
    if (u_num(self, "mapping") == 300) {
      zxv_call1(u_get(arg, "applyMatrix3"), u_get(self, "matrix"));
      double x = wrap_uv(u_num(arg, "x"), (int)u_num(self, "wrapS")),
             y = wrap_uv(u_num(arg, "y"), (int)u_num(self, "wrapT"));
      u_number(arg, "x", x);
      u_number(arg, "y", zxv_truth(u_get(self, "flipY")) ? 1 - y : y);
    }
    return arg;
  }
  if (op == TEX_CLONE || op == TEX_COPY) {
    zx_value dest = self;
    if (op == TEX_CLONE) {
      dest = texture(kind,
                     kind == TEX_VIDEO ? zxv_list(u_get(self, "image")) : zxv_array());
    }
    copy_sampler(dest, op == TEX_COPY ? arg : self);
    return dest;
  }
  if (op == TEX_SET) {
    zx_value keys = zxv_keys(arg);
    for (size_t i = 0; i < u_length(keys); i++) {
      zx_value key = u_at(keys, i), value = zxv_get(arg, key),
               field = zxv_get(self, key);
      if (u_is_undefined(value)) {
        continue;
      }
      if (u_is_object(field) && u_is_object(value) &&
          ((zxv_truth(u_get(field, "isVector2")) &&
            zxv_truth(u_get(value, "isVector2"))) ||
           (zxv_truth(u_get(field, "isMatrix3")) &&
            zxv_truth(u_get(value, "isMatrix3"))))) {
        zxv_call1(u_get(field, "copy"), value);
      } else if (!u_is_undefined(field) && !u_is_function(field)) {
        zxv_set(self, key, value);
      }
    }
  }
  if (op == TEX_DISPOSE) {
    if (kind == TEX_VIDEO && zxv_truth(u_get(self, "_requestVideoFrameCallbackId"))) {
      zxv_method1(u_get(self, "image"), "cancelVideoFrameCallback",
                  u_get(self, "_requestVideoFrameCallbackId"));
    }
    zxv_call1(u_get(self, "dispatchEvent"), zxv_record("type", zxv_string("dispose")));
  }
  if (op == TEX_RANGE) {
    u_push(u_get(self, "updateRanges"),
           zxv_record("start", arg, "count", u_at(args, 1)));
  }
  if (op == TEX_CLEAR) {
    u_number(u_get(self, "updateRanges"), "length", 0);
  }
  if (op == TEX_LAYER || op == TEX_CLEAR_LAYERS) {
    zx_value set = u_get(self, "layerUpdates"), items = u_get(set, "items");
    if (op == TEX_CLEAR_LAYERS) {
      items = zxv_array();
      u_set(set, "items", items);
    } else if (three_index(items, arg) < 0) {
      u_push(items, arg);
    }
    u_number(set, "size", u_length(items));
  }
  if (op == TEX_FRAME) {
    u_set(self, "image", arg);
    touch_texture(self);
  }
  if (op == TEX_VIDEO_UPDATE && kind == TEX_VIDEO) {
    zx_value video = u_get(self, "image");
    if (u_is_object(video) &&
        !u_is_function(u_get(video, "requestVideoFrameCallback")) &&
        zxv_is_number(u_get(video, "HAVE_CURRENT_DATA")) &&
        u_num(video, "readyState") >= u_num(video, "HAVE_CURRENT_DATA")) {
      touch_texture(self);
    }
  }
  return zxv_undefined();
}

static zx_value texture(int kind, zx_value args) {
  zx_value first = u_at(args, 0), image = u_is_undefined(first) ? zxv_null() : first;
  if (kind == TEX_SOURCE) {
    return source(first);
  }
  zx_value obj = attach_events(zxv_object()), mips = zxv_array();
  u_set(obj, "isTexture", zxv_boolean(1));
  zxv_set(obj, zxv_concat(zxv_string("is"), zxv_string(texture_name(kind))),
          zxv_boolean(1));
  int data = kind >= TEX_DATA && kind <= TEX_3D,
      compressed = kind >= TEX_COMPRESSED && kind <= TEX_COMP_CUBE;
  int volume = kind == TEX_ARRAY || kind == TEX_3D || kind == TEX_COMP_ARRAY;
  int nearest = data || kind == TEX_FRAMEBUFFER || kind == TEX_DEPTH;
  int video = kind == TEX_VIDEO || kind == TEX_VIDEO_FRAME;
  int cube = kind == TEX_CUBE || kind == TEX_COMP_CUBE;
  int start = 1;
  zx_value format = zxv_undefined(), type = zxv_undefined(), space = zxv_undefined();
  if (data || kind == TEX_COMPRESSED || kind == TEX_COMP_ARRAY) {
    image = zxv_record("width", three_option(u_at(args, 1), 1), "height",
                       three_option(u_at(args, 2), 1));
    if (data) {
      u_set(image, "data", u_is_undefined(first) ? zxv_null() : first);
    } else if (zxv_is_array(first)) {
      mips = first;
    }
    if (volume) {
      u_set(image, "depth", three_option(u_at(args, 3), 1));
    }
    start = volume ? 6 : 5;
    format = u_at(args, start - 2);
    type = u_at(args, start - 1);
    space = u_at(args, start + 6);
  } else if (kind == TEX_DEPTH || kind == TEX_FRAMEBUFFER) {
    image = zxv_record("width", first, "height", u_at(args, 1));
    start = 3;
    if (kind == TEX_DEPTH) {
      u_set(image, "depth", three_option(u_at(args, 10), 1));
      type = three_option(u_at(args, 2), 1014);
      format = three_option(u_at(args, 9), 1026);
      if (u_value_number(format) != 1026 && u_value_number(format) != 1027) {
        zxv_throw(zxv_string("DepthTexture needs a depth or depth-stencil format"));
      }
      u_set(obj, "compareFunction", zxv_null());
    }
  } else if (kind == TEX_EXTERNAL) {
    u_set(obj, "sourceTexture", image);
    image = zxv_null();
  } else if (kind == TEX_COMP_CUBE) {
    format = u_at(args, 1);
    type = u_at(args, 2);
    start = 3;
  } else {
    if (kind == TEX_VIDEO_FRAME) {
      image = zxv_object();
      start = 0;
    }
    format = u_at(args, start + 5);
    type = u_at(args, start + 6);
    space = u_at(args, start + 8);
  }
  if (cube) {
    if (u_is_null(image)) {
      image = zxv_array();
    }
    u_set(obj, "isCubeTexture", zxv_boolean(1));
  }
  if (compressed) {
    u_set(obj, "isCompressedTexture", zxv_boolean(1));
  }
  if (video) {
    u_set(obj, "isVideoTexture", zxv_boolean(1));
  }
  u_set(obj, "source", source(image));
  u_set(obj, "toJSON", zxv_bind(texture_json, obj));
  const char *dimensions[] = {"width", "height", "depth"};
  for (int i = 0; i < 3; i++) {
    zxv_define_property(obj, zxv_string(dimensions[i]),
                        zxv_record("get", u_bind(texture_dimension, obj, i, 0)));
  }
  zx_value image_access = zxv_bind(texture_image, obj);
  zx_value descriptor = zxv_record("get", image_access, "set", image_access);
  zxv_define_property(obj, zxv_string("image"), descriptor);
  if (cube) {
    zxv_define_property(obj, zxv_string("images"), descriptor);
  }
  zxv_define_property(obj, zxv_string("id"),
                      zxv_record("value", zxv_number(next_texture_id++)));
  u_set(obj, "uuid", three_uuid());
  u_set(obj, "userData", zxv_object());
  u_set(obj, "internalFormat", zxv_null());
  u_set(obj, "premultiplyAlpha", zxv_boolean(0));
  u_set(obj, "isArrayTexture",
        zxv_boolean(kind == TEX && u_is_object(image) && u_num(image, "depth") > 1));
  u_set(obj, "isRenderTargetTexture", zxv_boolean(0));
  u_set(obj, "renderTarget", zxv_null());
  u_set(obj, "onUpdate", zxv_null());
  u_number(obj, "pmremVersion", 0);
  zxv_define_property(obj, zxv_string("needsUpdate"),
                      zxv_record("set", u_bind(texture_update, obj, 0, 0)));
  zxv_define_property(obj, zxv_string("needsPMREMUpdate"),
                      zxv_record("set", u_bind(texture_update, obj, 1, 0)));
  u_set(obj, "mipmaps", mips);
  u_set(obj, "name", zxv_string(""));
  u_set(obj, "updateRanges", zxv_array());
  u_number(obj, "version", 0);
  u_number(obj, "channel", 0);
  u_set(obj, "mapping", three_option(u_at(args, start), cube ? 301 : 300));
  u_set(obj, "wrapS", three_option(u_at(args, start + 1), 1001));
  u_set(obj, "wrapT", three_option(u_at(args, start + 2), 1001));
  if (volume) {
    u_number(obj, "wrapR", 1001);
  }
  u_set(obj, "magFilter", three_option(u_at(args, start + 3), nearest ? 1003 : 1006));
  u_set(obj, "minFilter",
        three_option(u_at(args, start + 4), nearest ? 1003
                                            : video ? 1006
                                                    : 1008));
  u_set(obj, "format", three_option(format, 1023));
  u_set(obj, "type", three_option(type, 1009));
  u_set(obj, "anisotropy",
        three_option(
            u_at(args, start + (data || compressed || kind == TEX_DEPTH ? 5 : 7)), 1));
  u_set(obj, "colorSpace", u_is_undefined(space) ? zxv_string("") : space);
  u_set(obj, "offset", vec2(0, 0));
  u_set(obj, "repeat", vec2(1, 1));
  u_set(obj, "center", vec2(0, 0));
  u_number(obj, "rotation", 0);
  u_set(obj, "matrix", matrix(3, zxv_array()));
  u_set(obj, "matrixAutoUpdate", zxv_boolean(1));
  u_set(obj, "flipY", zxv_boolean(!data && !cube && !compressed && kind != TEX_DEPTH));
  u_set(obj, "generateMipmaps", zxv_boolean(!nearest && !compressed && !video));
  u_number(obj, "unpackAlignment", data ? 1 : 4);
  const char *methods[] = {
      "updateMatrix",   "transformUv",       "copy",           "clone",
      "dispose",        "setValues",         "addUpdateRange", "clearUpdateRanges",
      "addLayerUpdate", "clearLayerUpdates", "update",         "setFrame"};
  for (int i = 0; i <= TEX_FRAME; i++) {
    if (i <= TEX_CLEAR ||
        ((i == TEX_LAYER || i == TEX_CLEAR_LAYERS) &&
         (kind == TEX_ARRAY || kind == TEX_COMP_ARRAY)) ||
        (i == TEX_VIDEO_UPDATE && video) ||
        (i == TEX_FRAME && kind == TEX_VIDEO_FRAME)) {
      u_set(obj, methods[i], u_bind(texture_action, obj, i, kind));
    }
  }
  if (kind == TEX_ARRAY || kind == TEX_COMP_ARRAY) {
    zx_value layers = zxv_record("size", zxv_number(0), "items", zxv_array());
    u_set(layers, "has", zxv_bind(layer_contains, layers));
    u_set(obj, "layerUpdates", layers);
  }
  if (kind == TEX_VIDEO && u_is_object(image) &&
      u_is_function(u_get(image, "requestVideoFrameCallback"))) {
    zx_value context = zxv_list(obj, image);
    zx_value callback = zxv_bind(video_frame, context);
    u_push(context, callback);
    u_set(obj, "_requestVideoFrameCallbackId",
          zxv_method1(image, "requestVideoFrameCallback", callback));
  }
  if (kind == TEX_CANVAS || kind == TEX_FRAMEBUFFER) {
    touch_texture(obj);
  }
  return obj;
}

enum { RT_BASE, RT_3D, RT_WEBGL, RT_GL3D, RT_ARRAY, RT_CUBE };

static const char *target_name(int kind) {
  const char *names[] = {"RenderTarget",           "RenderTarget3D",
                         "WebGLRenderTarget",      "WebGL3DRenderTarget",
                         "WebGLArrayRenderTarget", "WebGLCubeRenderTarget"};
  return names[kind];
}

static void resize_image(zx_value image, zx_value w, zx_value h, zx_value depth) {
  u_set(image, "width", w);
  u_set(image, "height", h);
  u_set(image, "depth", depth);
}

static zx_value make_target(zx_value type, zx_value args);

static zx_value target_attachment(zx_value captured, zx_value args) {
  zx_value obj = u_at(captured, 0), value = u_at(args, 0);
  if (!u_int(captured, 1)) {
    zx_value maps = u_get(obj, "textures");
    if (u_length(args)) {
      zxv_set(maps, zxv_number(0), value);
    }
    return u_at(maps, 0);
  }
  zx_value old = u_get(obj, "_depthTexture");
  if (u_length(args)) {
    if (u_is_object(old)) {
      u_set(old, "renderTarget", zxv_null());
    }
    if (u_is_object(value)) {
      u_set(value, "renderTarget", obj);
    }
    u_set(obj, "_depthTexture", value);
  }
  return old;
}

static zx_value copy_target(zx_value dest, zx_value src) {
  const char *fields[] = {"width",
                          "height",
                          "depth",
                          "scissorTest",
                          "depthBuffer",
                          "stencilBuffer",
                          "resolveDepthBuffer",
                          "resolveStencilBuffer",
                          "samples"};
  for (size_t i = 0; i < u_count(fields); i++) {
    u_set(dest, fields[i], u_get(src, fields[i]));
  }
  zxv_method1(u_get(dest, "viewport"), "copy", u_get(src, "viewport"));
  zxv_method1(u_get(dest, "scissor"), "copy", u_get(src, "scissor"));
  zx_value maps = u_get(dest, "textures"), original = u_get(src, "textures");
  u_number(maps, "length", 0);
  for (size_t i = 0; i < u_length(original); i++) {
    zx_value map = u_at(original, i), clone = zxv_method0(map, "clone");
    u_set(clone, "isRenderTargetTexture", zxv_boolean(1));
    u_set(clone, "renderTarget", dest);
    u_set(clone, "source", independent_image(map));
    u_push(maps, clone);
  }
  zx_value depth = u_get(src, "depthTexture");
  if (u_is_object(depth)) {
    u_set(dest, "depthTexture", zxv_method0(depth, "clone"));
  }
  return dest;
}

static zx_value target_action(zx_value captured, zx_value args) {
  zx_value obj = u_at(captured, 0);
  if (u_int(captured, 1) == 2) {
    return copy_target(obj, u_at(args, 0));
  }
  if (u_int(captured, 1) == 3) {
    return copy_target(make_target(u_at(captured, 2), zxv_array()), obj);
  }
  if (u_int(captured, 1) == 1) {
    zxv_call1(u_get(obj, "dispatchEvent"), zxv_record("type", zxv_string("dispose")));
    return zxv_undefined();
  }
  zx_value w = u_at(args, 0), h = u_at(args, 1), depth = three_option(u_at(args, 2), 1);
  if (!zxv_equal(u_get(obj, "width"), w) || !zxv_equal(u_get(obj, "height"), h) ||
      !zxv_equal(u_get(obj, "depth"), depth)) {
    resize_image(obj, w, h, depth);
    zx_value textures = u_get(obj, "textures");
    for (size_t i = 0; i < u_length(textures); i++) {
      zx_value map = u_at(textures, i), image = u_get(map, "image");
      /* r180 preserves the six original cube face descriptors. */
      if (!zxv_is_array(image)) {
        resize_image(image, w, h, depth);
      }
      u_set(map, "isArrayTexture", zxv_boolean(u_value_number(depth) > 1));
    }
    zxv_call0(u_get(obj, "dispose"));
  }
  zxv_invoke(u_get(u_get(obj, "viewport"), "set"), zxv_number(0), zxv_number(0), w, h);
  zxv_invoke(u_get(u_get(obj, "scissor"), "set"), zxv_number(0), zxv_number(0), w, h);
  return zxv_undefined();
}

static zx_value capture_panorama(zx_value cube, zx_value args) {
  zx_value src = u_at(args, 1), dst = u_get(cube, "texture"),
           image = u_get(src, "image"), pixels = u_get(image, "data");
  int w = (int)u_num(image, "width"), h = (int)u_num(image, "height"),
      n = (int)u_num(cube, "width");
  if (w < 1 || h < 1 || n < 1 || u_num(src, "format") != 1023 ||
      u_num(pixels, "length") != 4.0 * w * h) {
    zxv_throw(zxv_string("Expected RGBA panorama data"));
  }
  const char *keys[] = {"type", "colorSpace", "generateMipmaps", "minFilter",
                        "magFilter"};
  for (size_t k = 0; k < u_count(keys); k++) {
    u_set(dst, keys[k], u_get(src, keys[k]));
  }
  for (int face = 0; face < 6; face++) {
    zx_value out = zxv_array();
    for (int y = 0; y < n; y++) {
      for (int x = 0; x < n; x++) {
        double u = (2.0 * x + 1) / n - 1, v = (2.0 * y + 1) / n - 1,
               sign = face % 2 ? -1 : 1;
        XYZ ray = face < 2   ? xyz(sign, -v, -sign * u)
                  : face < 4 ? xyz(u, sign, sign * v)
                             : xyz(sign * u, -v, sign);
        size_t offset = panorama_offset(w, h, unit3(ray));
        for (int c = 0; c < 4; c++) {
          u_push(out, u_at(pixels, offset + c));
        }
      }
    }
    u_set(target_image(cube, face, 0), "data", out);
  }
  u_set(dst, "needsPMREMUpdate", zxv_boolean(1));
  return cube;
}

static zx_value clear_cube(zx_value cube, zx_value args) {
  zx_value renderer = u_at(args, 0), prior = zxv_method0(renderer, "getRenderTarget");
  for (int i = 0; i < 6; i++) {
    zxv_method2(renderer, "setRenderTarget", cube, zxv_number(i));
    zxv_call3(u_get(renderer, "clear"), three_option(u_at(args, 1), 1),
              three_option(u_at(args, 2), 1), three_option(u_at(args, 3), 1));
  }
  zxv_method1(renderer, "setRenderTarget", prior);
  return zxv_undefined();
}

static zx_value make_target(zx_value type, zx_value args) {
  int kind = (int)zxv_as_number(type),
      volume = kind == RT_3D || kind == RT_GL3D || kind == RT_ARRAY;
  zx_value options = u_at(args, kind == RT_CUBE ? 1 : volume ? 3 : 2);
  if (!u_is_object(options)) {
    options = zxv_object();
  }
  zx_value w = three_option(u_at(args, 0), 1),
           h = kind == RT_CUBE ? w : three_option(u_at(args, 1), 1),
           depth = three_option(volume ? u_at(args, 2) : u_get(options, "depth"), 1);
  zx_value obj = attach_events(zxv_object()), textures = zxv_array();
  resize_image(obj, w, h, depth);
  u_set(obj, "isRenderTarget", zxv_boolean(1));
  if (kind >= RT_WEBGL) {
    u_set(obj, "isWebGLRenderTarget", zxv_boolean(1));
  }
  zxv_set(obj, zxv_concat(zxv_string("is"), zxv_string(target_name(kind))),
          zxv_boolean(1));
  u_set(obj, "viewport", vector(4, 0, 0, u_value_number(w), u_value_number(h)));
  u_set(obj, "scissor", vector(4, 0, 0, u_value_number(w), u_value_number(h)));
  u_set(obj, "scissorTest", zxv_boolean(0));
  u_set(obj, "samples", three_option(u_get(options, "samples"), 0));
  u_set(obj, "depthBuffer",
        zxv_boolean(!zxv_equal(u_get(options, "depthBuffer"), zxv_boolean(0))));
  u_set(obj, "stencilBuffer", zxv_boolean(zxv_truth(u_get(options, "stencilBuffer"))));
  u_set(obj, "setSize", u_bind(target_action, obj, 0, kind));
  u_set(obj, "dispose", u_bind(target_action, obj, 1, kind));
  int count = (int)u_value_number(three_option(u_get(options, "count"), 1));
  if (count < 1) {
    zxv_throw(zxv_string("A render target needs at least one attachment"));
  }
  /* Ordinary color attachments share a source until the target is copied.
   * 3D, array and cube constructors replace only the first sampler. */
  zx_value base =
      texture(TEX, zxv_list(zxv_record("width", w, "height", h, "depth",
                                       three_option(u_get(options, "depth"), 1))));
  for (int i = 0; i < count; i++) {
    zx_value map = zxv_method0(base, "clone");
    u_set(map, "renderTarget", obj);
    if (i == 0 && volume) {
      map = texture(kind == RT_ARRAY ? TEX_ARRAY : TEX_3D,
                    zxv_list(zxv_null(), w, h, depth));
    } else if (i == 0 && kind == RT_CUBE) {
      zx_value face = zxv_record("width", w, "height", h, "depth", zxv_number(1));
      map = texture(TEX_CUBE, zxv_list(zxv_list(face, face, face, face, face, face)));
      u_set(map, "_cubeOwner", obj);
      u_set(obj, "fromEquirectangularTexture", zxv_bind(capture_panorama, obj));
      u_set(obj, "clear", zxv_bind(clear_cube, obj));
    }
    u_set(map, "isRenderTargetTexture", zxv_boolean(1));
    u_set(map, "flipY", zxv_boolean(0));
    u_set(map, "generateMipmaps", zxv_boolean(0));
    u_number(map, "minFilter", 1006);
    const char *keys[] = {
        "mapping",    "flipY",      "wrapS",           "wrapT",
        "magFilter",  "minFilter",  "format",          "type",
        "anisotropy", "colorSpace", "generateMipmaps", "internalFormat"};
    for (size_t j = 0; j < u_count(keys); j++) {
      zx_value value = u_get(options, keys[j]);
      if (!u_is_undefined(value)) {
        u_set(map, keys[j], value);
      }
    }
    if (!u_is_undefined(u_get(map, "wrapR")) &&
        !u_is_undefined(u_get(options, "wrapR"))) {
      u_set(map, "wrapR", u_get(options, "wrapR"));
    }
    u_push(textures, map);
  }
  u_set(obj, "textures", textures);
  u_set(obj, "copy", u_bind(target_action, obj, 2, kind));
  u_set(obj, "clone", u_bind(target_action, obj, 3, kind));
  u_set(obj, "_depthTexture", zxv_null());
  const char *names[] = {"texture", "depthTexture"};
  for (int i = 0; i < 2; i++) {
    zx_value access = u_bind(target_attachment, obj, i, 0);
    zxv_define_property(obj, zxv_string(names[i]),
                        zxv_record("get", access, "set", access));
  }
  zx_value attachment = u_get(options, "depthTexture");
  if (!u_is_undefined(attachment)) {
    u_set(obj, "depthTexture", attachment);
  }
  const char *options_names[] = {"resolveDepthBuffer", "resolveStencilBuffer",
                                 "multiview"};
  for (int i = 0; i < 3; i++) {
    zx_value option = u_get(options, options_names[i]);
    u_set(obj, options_names[i], u_is_undefined(option) ? zxv_boolean(i != 2) : option);
  }
  return obj;
}

static zx_value constructor(zx_value which, zx_value args) {
  return texture((int)zxv_as_number(which), args);
}

static zx_value byte_length(zx_value args) {
  int format = u_int(args, 2), type = u_int(args, 3);
  double w = u_at_number(args, 0), h = u_at_number(args, 1);
  if (format >= 33776 && format <= 33779) {
    return zxv_number(ceil(w / 4) * ceil(h / 4) * (format < 33778 ? 8 : 16));
  }
  int components = format == 1028 || format == 1029   ? 1
                   : format == 1030 || format == 1031 ? 2
                   : format == 1022                   ? 3
                   : format == 1023 || format == 1033 ? 4
                                                      : 0;
  if (format == 1021) {
    return zxv_number(w * h);
  }
  if (!components) {
    zxv_throw(zxv_string("Unsupported texture format for byte length"));
  }
  double size = 0;
  if (type == 1009 || type == 1010) {
    size = 1;
  }
  if (type == 1011 || type == 1012 || type == 1016) {
    size = 2;
  }
  if (type == 1013 || type == 1014 || type == 1015) {
    size = 4;
  }
  if (type == 1017 || type == 1018) {
    size = .5;
  }
  if (type == 35902 || type == 35899) {
    size = 4. / 3;
  }
  if (!size) {
    zxv_throw(zxv_string("Unsupported texture component type"));
  }
  return zxv_number(w * h * components * size);
}

static zx_value texture_util(zx_value which, zx_value args) {
  int op = (int)zxv_as_number(which);
  zx_value obj = u_at(args, 0);
  if (op == 5) {
    zx_value src = u_get(obj, "src"), type = u_at(args, 1);
    if (u_is_function(u_get(obj, "toDataURL")) && !zxv_truth(src)) {
      return zxv_method1(obj, "toDataURL",
                         u_is_undefined(type) ? zxv_string("image/png") : type);
    }
    return src;
  }
  if (op == 3) {
    return byte_length(args);
  }
  if (op == 4) {
    zx_value data = u_get(obj, "data"), out = zxv_array();
    for (size_t i = 0; i < u_length(data); i++) {
      u_push(out, zxv_number(decode_srgb(u_at_number(data, i))));
    }
    return zxv_record("width", u_get(obj, "width"), "height", u_get(obj, "height"),
                      "data", out);
  }
  zx_value image = u_get(obj, "image");
  double x = 1, y = 1;
  if (op != 2) {
    double aspect = u_at_number(args, 1),
           ratio = u_is_object(image) && u_num(image, "width")
                       ? u_num(image, "width") / u_num(image, "height")
                       : 1;
    if ((ratio > aspect) == (op == 0)) {
      y = ratio / aspect;
    } else {
      x = aspect / ratio;
    }
  }
  zxv_call2(u_get(u_get(obj, "repeat"), "set"), zxv_number(x), zxv_number(y));
  zxv_call2(u_get(u_get(obj, "offset"), "set"), zxv_number((1 - x) / 2),
            zxv_number((1 - y) / 2));
  return obj;
}

zx_value three_textures(void) {
  zx_value api = zxv_object();
  for (int i = 0; i <= TEX_SOURCE; i++) {
    u_set(api, texture_name(i), zxv_bind(constructor, zxv_number(i)));
  }
  zx_value base = u_get(api, "Texture");
  u_set(base, "DEFAULT_IMAGE", zxv_null());
  u_number(base, "DEFAULT_MAPPING", 300);
  u_number(base, "DEFAULT_ANISOTROPY", 1);
  for (int i = 0; i <= RT_CUBE; i++) {
    u_set(api, target_name(i), zxv_bind(make_target, zxv_number(i)));
  }
  u_set(api, "TextureUtils",
        zxv_record("contain", zxv_bind(texture_util, zxv_number(0)), "cover",
                   zxv_bind(texture_util, zxv_number(1)), "fill",
                   zxv_bind(texture_util, zxv_number(2)), "getByteLength",
                   zxv_bind(texture_util, zxv_number(3))));
  u_set(api, "ImageUtils",
        zxv_record("getDataURL", zxv_bind(texture_util, zxv_number(5)), "sRGBToLinear",
                   zxv_bind(texture_util, zxv_number(4))));
  return api;
}
