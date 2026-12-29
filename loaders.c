#include "core.h"

enum {
  MANAGER,
  LOADER,
  FILE_DATA,
  IMAGE_DATA,
  BITMAP_DATA,
  MAP_DATA,
  CUBE_DATA,
  COMPRESSED_DATA,
  RAW_DATA,
  AUDIO_DATA,
  ANIMATION_DATA,
  GEOMETRY_DATA,
  MATERIAL_DATA,
  OBJECT_DATA
};

static const char *loader_name(int k) {
  const char *names[] = {"LoadingManager",    "Loader",
                         "FileLoader",        "ImageLoader",
                         "ImageBitmapLoader", "TextureLoader",
                         "CubeTextureLoader", "CompressedTextureLoader",
                         "DataTextureLoader", "AudioLoader",
                         "AnimationLoader",   "BufferGeometryLoader",
                         "MaterialLoader",    "ObjectLoader"};
  return names[k];
}

static zx_value cache_action(zx_value cap, zx_value args) {
  zx_value obj = u_at(cap, 0), key = u_at(args, 0), files = u_get(obj, "files");
  int op = u_int(cap, 1);
  if (op == 3) {
    u_set(obj, "files", zxv_object());
  } else if (op == 2) {
    zxv_delete_property(files, key);
  } else if (zxv_truth(u_get(obj, "enabled"))) {
    if (op == 1) {
      return zxv_get(files, key);
    }
    zxv_set(files, key, u_at(args, 1));
  }
  return zxv_undefined();
}

static zx_value url_action(zx_value which, zx_value args) {
  zx_value url = u_at(args, 0), path = u_at(args, 1);
  if (!zxv_is_string(url)) {
    return zxv_string("");
  }
  if (!zxv_as_number(which)) {
    int slash = (int)zxv_as_number(zxv_method1(url, "lastIndexOf", zxv_string("/")));
    return slash < 0 ? zxv_string("./")
                     : zxv_method2(url, "slice", zxv_number(0), zxv_number(slash + 1));
  }
  if (!u_length(url)) {
    return url;
  }
  zx_value lower = zxv_method0(url, "toLowerCase");
  const char *prefixes[] = {"https://", "http://", "//", "data:", "blob:"};
  for (int i = 0; i < 5; i++) {
    if (zxv_truth(zxv_method1(lower, "startsWith", zxv_string(prefixes[i]))) &&
        (i != 3 || zxv_truth(zxv_method1(url, "includes", zxv_string(","))))) {
      return url;
    }
  }
  if (zxv_truth(zxv_method1(url, "startsWith", zxv_string("/")))) {
    zx_value parts = zxv_method1(path, "split", zxv_string("/"));
    zx_value scheme = zxv_method0(u_at(parts, 0), "toLowerCase");
    if (u_length(parts) > 2 && !u_length(u_at(parts, 1)) && u_length(u_at(parts, 2)) &&
        (u_is(scheme, "https:") || u_is(scheme, "http:"))) {
      path = zxv_concat(zxv_concat(u_at(parts, 0), zxv_string("//")), u_at(parts, 2));
    }
  }
  return zxv_concat(path, url);
}

static zx_value manage(zx_value cap, zx_value args) {
  zx_value obj = u_at(cap, 0), url = u_at(args, 0);
  int op = u_int(cap, 1);
  double done = u_num(obj, "_done"), total = u_num(obj, "_total");
  if (op == 0) {
    u_number(obj, "_total", total + 1);
    if (!zxv_truth(u_get(obj, "_loading")) && u_is_function(u_get(obj, "onStart"))) {
      zxv_call3(u_get(obj, "onStart"), url, zxv_number(done), zxv_number(total + 1));
    }
    u_set(obj, "_loading", zxv_boolean(1));
  }
  if (op == 1) {
    u_number(obj, "_done", done + 1);
    if (u_is_function(u_get(obj, "onProgress"))) {
      zxv_call3(u_get(obj, "onProgress"), url, zxv_number(done + 1), zxv_number(total));
    }
    /* Progress handlers can enqueue more work before this batch completes. */
    if (u_num(obj, "_done") == u_num(obj, "_total")) {
      u_set(obj, "_loading", zxv_boolean(0));
      if (u_is_function(u_get(obj, "onLoad"))) {
        zxv_call0(u_get(obj, "onLoad"));
      }
    }
  }
  if (op == 2 && u_is_function(u_get(obj, "onError"))) {
    zxv_call1(u_get(obj, "onError"), url);
  }
  if (op == 3) {
    u_set(obj, "_modify", url);
    return obj;
  }
  if (op == 4) {
    zx_value modifier = u_get(obj, "_modify");
    return u_is_function(modifier) ? zxv_call1(modifier, url) : url;
  }
  if (op >= 5) {
    zx_value handlers = u_get(obj, "_handlers");
    if (op == 5) {
      u_push(handlers, url);
      u_push(handlers, u_at(args, 1));
      return obj;
    }
    if (op == 6) {
      int index = three_index(handlers, url);
      if (index >= 0) {
        zxv_method2(handlers, "splice", zxv_number(index), zxv_number(2));
      }
      return obj;
    }
    for (size_t i = 0; i < u_length(handlers); i += 2) {
      zx_value pattern = u_at(handlers, i);
      if (zxv_truth(u_get(pattern, "global"))) {
        u_number(pattern, "lastIndex", 0);
      }
      if (zxv_truth(zxv_method1(pattern, "test", url))) {
        return u_at(handlers, i + 1);
      }
    }
    return zxv_null();
  }
  return zxv_undefined();
}

#include "loader_state.h"

static zx_value manager(zx_value args) {
  zx_value obj =
      zxv_record("onLoad", u_at(args, 0), "onProgress", u_at(args, 1), "onError",
                 u_at(args, 2), "_done", zxv_number(0), "_total", zxv_number(0));
  u_set(obj, "abortController", new_controller());
  u_set(obj, "abort", u_bind(abort_load, obj, MANAGER, 0));
  u_set(obj, "_handlers", zxv_array());
  u_set(obj, "_loading", zxv_boolean(0));
  const char *names[] = {"itemStart",  "itemEnd",    "itemError",     "setURLModifier",
                         "resolveURL", "addHandler", "removeHandler", "getHandler"};
  for (size_t i = 0; i < u_count(names); i++) {
    u_set(obj, names[i], u_bind(manage, obj, i, 0));
  }
  return obj;
}

static zx_value clip_from_json(zx_value api, zx_value json) {
  return zxv_method1(u_get(u_get(api, "motion"), "AnimationClip"), "parse", json);
}

static zx_value read_geometry(zx_value api, zx_value json) {
  zx_value data = u_get(json, "data"), attrs = u_get(data, "attributes"),
           keys = zxv_keys(attrs),
           geo =
               zxv_call0(u_get(api, u_is(u_get(json, "type"), "InstancedBufferGeometry")
                                        ? "InstancedBufferGeometry"
                                        : "BufferGeometry"));
  for (size_t i = 0; i < u_length(keys); i++) {
    zx_value key = u_at(keys, i), value = zxv_get(attrs, key),
             type = u_get(value, "type");
    zx_value ctor =
        zxv_get(u_get(api, "attributes"),
                zxv_concat(zxv_method2(type, "slice", zxv_number(0), zxv_number(-5)),
                           zxv_string("BufferAttribute")));
    if (!u_is_function(ctor)) {
      zxv_throw(zxv_string("Unsupported buffer attribute type"));
    }
    zxv_call2(u_get(geo, "setAttribute"), key,
              zxv_call3(ctor, u_get(value, "array"), u_get(value, "itemSize"),
                        u_get(value, "normalized")));
  }
  zx_value index = u_get(data, "index");
  if (u_is_object(index)) {
    zxv_call1(u_get(geo, "setIndex"), u_get(index, "array"));
  }
  zx_value groups = u_get(data, "groups");
  for (size_t i = 0; i < u_length(groups); i++) {
    zx_value g = u_at(groups, i);
    zxv_method3(geo, "addGroup", u_get(g, "start"), u_get(g, "count"),
                u_get(g, "materialIndex"));
  }
  if (!u_is_undefined(u_get(json, "instanceCount"))) {
    u_set(geo, "instanceCount", u_get(json, "instanceCount"));
  }
  return geo;
}

#include "loader_assets.h"

static zx_value read_node(zx_value api, zx_value json, zx_value resources) {
  zx_value clips = u_at(resources, 4);
  zx_value ctor = zxv_get(u_get(api, "nodes"), u_get(json, "type"));
  if (!u_is_function(ctor)) {
    zxv_throw(zxv_string("Unsupported scene node type"));
  }
  zx_value obj;
  if (u_is(u_get(json, "type"), "Mesh")) {
    zx_value id = u_get(json, "material"), materials = u_at(resources, 2), material;
    if (zxv_is_array(id)) {
      material = zxv_array();
      for (size_t i = 0; i < u_length(id); i++) {
        u_push(material, zxv_get(materials, u_at(id, i)));
      }
    } else {
      material = zxv_get(materials, id);
    }
    obj =
        zxv_call2(ctor, zxv_get(u_at(resources, 1), u_get(json, "geometry")), material);
  } else {
    obj = zxv_call0(ctor);
  }
  const char *names[] = {"name",     "visible",  "uuid", "userData",
                         "position", "rotation", "scale"};
  for (int i = 0; i < 7; i++) {
    zx_value value = u_get(json, names[i]);
    if (u_is_undefined(value)) {
      continue;
    }
    if (i >= 4) {
      zxv_call1(u_get(u_get(obj, names[i]), "fromArray"), value);
    } else {
      u_set(obj, names[i], value);
    }
  }
  zx_value animations = u_get(json, "animations");
  for (size_t i = 0; i < u_length(animations); i++) {
    u_push(u_get(obj, "animations"), zxv_get(clips, u_at(animations, i)));
  }
  zx_value children = u_get(json, "children");
  for (size_t i = 0; i < u_length(children); i++) {
    zxv_call1(u_get(obj, "add"), read_node(api, u_at(children, i), resources));
  }
  return obj;
}

static zx_value parse_animations(zx_value api, zx_value args) {
  zx_value items = u_at(args, 0), clips = zxv_object();
  for (size_t i = 0; i < u_length(items); i++) {
    zx_value clip = clip_from_json(api, u_at(items, i));
    zxv_set(clips, u_get(clip, "uuid"), clip);
  }
  return clips;
}

static zx_value parse_object(zx_value api, zx_value args) {
  return read_node(api, u_at(args, 0), args);
}

static zx_value set_textures(zx_value loader, zx_value args) {
  u_set(loader, "textures", u_at(args, 0));
  return loader;
}

static zx_value create_material(zx_value api, zx_value args) {
  zx_value ctor = zxv_get(u_get(api, "materials"), u_at(args, 0));
  if (!u_is_function(ctor)) {
    zxv_throw(zxv_string("Unknown material type"));
  }
  return zxv_call0(ctor);
}

static zx_value read_material(zx_value api, zx_value data, zx_value textures) {
  zx_value material = create_material(api, zxv_list(u_get(data, "type")));
  zx_value values = zxv_object(), keys = zxv_keys(data);
  for (size_t i = 0; i < u_length(keys); ++i) {
    zx_value key = u_at(keys, i), value = zxv_get(data, key);
    if (u_is(key, "map") ||
        zxv_truth(zxv_method1(key, "endsWith", zxv_string("Map")))) {
      value = zxv_get(textures, value);
    }
    zxv_set(values, key, value);
  }
  zxv_method1(material, "setValues", values);
  return material;
}

static zx_value parse_materials(zx_value api, zx_value args) {
  zx_value items = u_at(args, 0), materials = zxv_object();
  for (size_t i = 0; i < u_length(items); ++i) {
    zx_value item = u_at(items, i), key = u_get(item, "uuid");
    if (u_is_undefined(zxv_get(materials, key))) {
      zxv_set(materials, key, read_material(api, item, u_at(args, 1)));
    }
  }
  return materials;
}

/* The portable API consumes preloaded assets from Cache. A miss is reported
 * to the caller. Frontends supply their own I/O and media providers. */
static zx_value cached_data(zx_value self, zx_value key, int kind) {
  zx_value manager = u_get(self, "manager"),
           url = zxv_call1(u_get(manager, "resolveURL"),
                           zxv_concat(u_get(self, "path"), key));
  const char *prefix = kind == BITMAP_DATA ? "image-bitmap:"
                       : (kind == IMAGE_DATA || kind == MAP_DATA || kind == CUBE_DATA)
                           ? "image:"
                           : "file:";
  zx_value cache = u_get(u_get(self, "_api"), "Cache"),
           item = zxv_call1(u_get(cache, "get"), zxv_concat(zxv_string(prefix), url));
  zxv_call1(u_get(manager, "itemStart"), url);
  if (u_is_undefined(item)) {
    zxv_call1(u_get(manager, "itemError"), url);
  }
  zxv_call1(u_get(manager, "itemEnd"), url);
  return item;
}

static zx_value loader_op(zx_value cap, zx_value args) {
  int kind = u_int(cap, 2), op = u_int(cap, 1);
  zx_value self = u_at(cap, 0), api = u_get(self, "_api"), data = u_at(args, 0);
  if (op < 8) {
    const char *keys[] = {
        "path",          "resourcePath", "crossOrigin",  "withCredentials",
        "requestHeader", "mimeType",     "responseType", "options"};
    u_set(self, keys[op], data);
    return self;
  }
  if (op == 8) {
    if (kind == ANIMATION_DATA) {
      zx_value clips = zxv_array();
      for (size_t i = 0; i < u_length(data); i++) {
        u_push(clips, clip_from_json(api, u_at(data, i)));
      }
      return clips;
    }
    if (kind == GEOMETRY_DATA) {
      return read_geometry(api, data);
    }
    if (kind == MATERIAL_DATA) {
      return read_material(api, data, u_get(self, "textures"));
    }
    if (kind == OBJECT_DATA) {
      zx_value clips = parse_animations(api, zxv_list(u_get(data, "animations")));
      zx_value shapes = zxv_method1(self, "parseShapes", u_get(data, "shapes"));
      zx_value geometries =
          zxv_method2(self, "parseGeometries", u_get(data, "geometries"), shapes);
      zx_value images = zxv_method1(self, "parseImages", u_get(data, "images"));
      zx_value maps =
          zxv_method2(self, "parseTextures", u_get(data, "textures"), images);
      zx_value mats =
          zxv_method2(self, "parseMaterials", u_get(data, "materials"), maps);
      zx_value node = parse_object(
          api, zxv_list(u_get(data, "object"), geometries, mats, maps, clips));
      if (u_is_function(u_at(args, 1))) {
        zxv_call1(u_at(args, 1), node);
      }
      return node;
    }
  }
  zx_value value = zxv_undefined();
  if (kind == CUBE_DATA) {
    zx_value images = zxv_array();
    if (u_length(data) != 6) {
      zxv_throw(zxv_string("CubeTextureLoader requires six images"));
    }
    for (int i = 0; i < 6; i++) {
      zx_value face = cached_data(self, u_at(data, i), kind);
      if (u_is_undefined(face)) {
        break;
      }
      u_push(images, face);
    }
    if (u_length(images) == 6) {
      value = zxv_call1(u_get(u_get(api, "textures"), "CubeTexture"), images);
    }
  } else {
    value = cached_data(self, data, kind);
    if (!u_is_undefined(value)) {
      if (kind == AUDIO_DATA &&
          (!u_is_object(value) || !u_is_function(u_get(value, "getChannelData")))) {
        zxv_throw(zxv_string("AudioLoader requires a decoded audio buffer in Cache"));
      }
      if (kind == MAP_DATA) {
        value = zxv_call1(u_get(u_get(api, "textures"), "Texture"), value);
      }
      if (kind >= ANIMATION_DATA) {
        value = zxv_call1(u_get(self, "parse"), value);
      }
      if (kind == RAW_DATA || kind == COMPRESSED_DATA) {
        zx_value parse = u_get(self, "parse");
        if (!u_is_function(parse)) {
          zxv_throw(zxv_string("Texture loader requires a format parser"));
        }
        zx_value decoded = zxv_call1(parse, value), textures = u_get(api, "textures");
        value = zxv_invoke(
            u_get(textures, kind == RAW_DATA ? "DataTexture" : "CompressedTexture"),
            u_get(decoded, kind == RAW_DATA ? "data" : "mipmaps"),
            u_get(decoded, "width"), u_get(decoded, "height"), u_get(decoded, "format"),
            u_get(decoded, "type"));
      }
    }
  }
  if (u_is_undefined(value)) {
    if (u_is_function(u_at(args, 3))) {
      zxv_call1(u_at(args, 3), data);
      return value;
    }
    zxv_throw(zxv_string("Requested asset is absent from THREE.Cache"));
  }
  if (u_is_function(u_at(args, 1))) {
    zxv_call1(u_at(args, 1), value);
  }
  return value;
}

static zx_value make_loader(zx_value cap, zx_value args) {
  int kind = u_int(cap, 1);
  if (kind == MANAGER) {
    return manager(args);
  }
  zx_value api = u_at(cap, 0), m = u_at(args, 0);
  zx_value obj =
      zxv_record("manager", u_is_undefined(m) ? u_get(api, "DefaultLoadingManager") : m,
                 "_api", api, "path", zxv_string(""), "resourcePath", zxv_string(""),
                 "requestHeader", zxv_object(), "crossOrigin", zxv_string("anonymous"),
                 "withCredentials", zxv_boolean(0));
  u_set(obj, "abort", u_bind(abort_load, obj, kind, 0));
  if (kind == LOADER) {
    u_set(obj, "load", zxv_bind(loader_hook, obj));
    u_set(obj, "parse", zxv_bind(loader_hook, obj));
  }
  if (kind == FILE_DATA || kind == BITMAP_DATA) {
    u_set(obj, "_abortController", new_controller());
  }
  if (kind == FILE_DATA) {
    u_set(obj, "mimeType", zxv_string(""));
    u_set(obj, "responseType", zxv_string(""));
  }
  if (kind == BITMAP_DATA) {
    u_set(obj, "isImageBitmapLoader", zxv_boolean(1));
    u_set(obj, "options", zxv_record("premultiplyAlpha", zxv_string("none")));
  }
  if (kind == MATERIAL_DATA) {
    u_set(obj, "textures", zxv_object());
    u_set(obj, "setTextures", zxv_bind(set_textures, obj));
    u_set(obj, "createMaterialFromType", zxv_bind(create_material, api));
  }
  if (kind == OBJECT_DATA) {
    u_set(obj, "parseGeometries", zxv_bind(parse_geometries, api));
    u_set(obj, "parseImages", zxv_bind(parse_images, obj));
    u_set(obj, "parseTextures", zxv_bind(parse_textures, api));
    u_set(obj, "parseSkeletons", u_bind(parse_parts, api, 1, 0));
    u_set(obj, "parseShapes", u_bind(parse_parts, api, 0, 0));
    u_set(obj, "bindSkeletons", zxv_bind(bind_imports, api));
    u_set(obj, "bindLightTargets", zxv_bind(bind_imports, api));
    u_set(obj, "parseAnimations", zxv_bind(parse_animations, api));
    u_set(obj, "parseMaterials", zxv_bind(parse_materials, api));
    u_set(obj, "parseObject", zxv_bind(parse_object, api));
  }
  const char *names[] = {"setPath",
                         "setResourcePath",
                         "setCrossOrigin",
                         "setWithCredentials",
                         "setRequestHeader",
                         "setMimeType",
                         "setResponseType",
                         "setOptions",
                         "parse",
                         "load"};
  for (int i = 0; i < 10; i++) {
    if (i < 5 || ((i == 5 || i == 6) && kind == FILE_DATA) ||
        (i == 7 && kind == BITMAP_DATA) || (i == 8 && kind >= ANIMATION_DATA) ||
        (i == 9 && kind != LOADER)) {
      u_set(obj, names[i], u_bind(loader_op, obj, i, kind));
    }
  }
  return obj;
}

zx_value three_loaders(zx_value api) {
  zx_value cache = zxv_record("enabled", zxv_boolean(0), "files", zxv_object());
  const char *names[] = {"add", "get", "remove", "clear"};
  for (int i = 0; i < 4; i++) {
    u_set(cache, names[i], u_bind(cache_action, cache, i, 0));
  }
  u_set(api, "Cache", cache);
  u_set(api, "DefaultLoadingManager", manager(zxv_array()));
  u_set(api, "LoaderUtils",
        zxv_record("extractUrlBase", zxv_bind(url_action, zxv_number(0)), "resolveURL",
                   zxv_bind(url_action, zxv_number(1))));
  for (int i = 0; i <= OBJECT_DATA; i++) {
    u_set(api, loader_name(i), u_bind(make_loader, api, i, 0));
  }
  u_set(u_get(api, "Loader"), "DEFAULT_MATERIAL_NAME", zxv_string("__DEFAULT"));
  u_set(u_get(api, "MaterialLoader"), "createMaterialFromType",
        zxv_bind(create_material, api));
  return api;
}
