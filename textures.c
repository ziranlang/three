#include "core.h"
#include "matrices.h"
#include "vectors.h"
#include "color.h"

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
    return zxv_call3(u_get(target, "set"), u_get(data, "width"), u_get(data, "height"),
                     zxv_number(u_num(data, "depth")));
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
  return zxv_record("url", image);
}

static zx_value source(zx_value data) {
  zx_value obj = zxv_record("isSource", zxv_boolean(1), "data",
                            u_is_undefined(data) ? zxv_null() : data, "dataReady",
                            zxv_boolean(1), "version", zxv_number(0));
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
  double x = u_num(center, "x"), y = u_num(center, "y"), sx = u_num(repeat, "x"),
         sy = u_num(repeat, "y"), angle = u_num(self, "rotation");
  double a = sx * cos(angle), b = sx * sin(angle), c = -sy * sin(angle),
         d = sy * cos(angle);
  zxv_invoke(u_get(u_get(self, "matrix"), "set"), zxv_number(a), zxv_number(b),
             zxv_number(x + u_num(offset, "x") - a * x - b * y), zxv_number(c),
             zxv_number(d), zxv_number(y + u_num(offset, "y") - c * x - d * y),
             zxv_number(0), zxv_number(0), zxv_number(1));
}

static zx_value layer_contains(zx_value self, zx_value args) {
  return zxv_boolean(three_index(u_get(self, "items"), u_at(args, 0)) >= 0);
}

static void copy_sampler(zx_value dest, zx_value src) {
  const char *fields[] = {"name",
                          "source",
                          "image",
                          "images",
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
  touch_texture(dest);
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
    zx_value dest = op == TEX_CLONE ? texture(kind, zxv_array()) : self;
    copy_sampler(dest, op == TEX_COPY ? arg : self);
    return dest;
  }
  if (op == TEX_SET) {
    zx_value keys = zxv_keys(arg);
    for (size_t i = 0; i < u_length(keys); i++) {
      zx_value key = u_at(keys, i), value = zxv_get(arg, key),
               field = zxv_get(self, key);
      if (u_is_object(field) && zxv_truth(u_get(field, "isVector2"))) {
        zxv_call1(u_get(field, "copy"), value);
      } else if (u_is(key, "needsUpdate") && zxv_truth(value)) {
        touch_texture(self);
      } else if (!u_is_undefined(field) && !u_is_function(field)) {
        zxv_set(self, key, value);
      }
    }
  }
  if (op == TEX_DISPOSE) {
    zxv_call1(u_get(self, "dispatchEvent"), zxv_record("type", zxv_string("dispose")));
  }
  if (op == TEX_RANGE) {
    u_push(u_get(self, "updateRanges"),
           zxv_record("start", arg, "count", u_at(args, 1)));
  }
  if (op == TEX_CLEAR) {
    u_set(self, "updateRanges", zxv_array());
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
    u_set(u_get(self, "source"), "data", arg);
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
      image = zxv_null();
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
    u_set(obj, "images", image);
  }
  if (compressed) {
    u_set(obj, "isCompressedTexture", zxv_boolean(1));
  }
  if (video) {
    u_set(obj, "isVideoTexture", zxv_boolean(1));
  }
  u_set(obj, "source", source(image));
  u_set(obj, "image", image);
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

static zx_value target_action(zx_value captured, zx_value args) {
  zx_value obj = u_at(captured, 0);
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
  for (int i = 0; i < count; i++) {
    zx_value map;
    if (volume) {
      map = texture(kind == RT_ARRAY ? TEX_ARRAY : TEX_3D,
                    zxv_list(zxv_null(), w, h, depth));
    } else if (kind == RT_CUBE) {
      zx_value images = zxv_array();
      for (int j = 0; j < 6; j++) {
        u_push(images, zxv_record("width", w, "height", h, "depth", depth));
      }
      map = texture(TEX_CUBE, zxv_list(images));
    } else {
      map = texture(TEX, zxv_list(zxv_record("width", w, "height", h, "depth", depth)));
    }
    u_set(map, "isRenderTargetTexture", zxv_boolean(1));
    u_set(map, "renderTarget", obj);
    u_set(map, "flipY", zxv_boolean(0));
    u_set(map, "generateMipmaps", zxv_boolean(0));
    u_number(map, "minFilter", 1006);
    u_number(map, "magFilter", 1006);
    const char *keys[] = {
        "wrapS", "wrapT",      "magFilter",  "minFilter",       "format",
        "type",  "anisotropy", "colorSpace", "generateMipmaps", "internalFormat"};
    for (size_t j = 0; j < u_count(keys); j++) {
      zx_value value = u_get(options, keys[j]);
      if (!u_is_undefined(value)) {
        u_set(map, keys[j], value);
      }
    }
    u_push(textures, map);
  }
  u_set(obj, "textures", textures);
  u_set(obj, "texture", u_at(textures, 0));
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
  for (int i = 0; i <= RT_CUBE; i++) {
    u_set(api, target_name(i), zxv_bind(make_target, zxv_number(i)));
  }
  u_set(api, "TextureUtils",
        zxv_record("contain", zxv_bind(texture_util, zxv_number(0)), "cover",
                   zxv_bind(texture_util, zxv_number(1)), "fill",
                   zxv_bind(texture_util, zxv_number(2)), "getByteLength",
                   zxv_bind(texture_util, zxv_number(3))));
  u_set(api, "ImageUtils",
        zxv_record("sRGBToLinear", zxv_bind(texture_util, zxv_number(4))));
  return api;
}
