#ifndef THREE_LOADER_ASSETS_H
#define THREE_LOADER_ASSETS_H

static void import_fields(zx_value dest, zx_value src, const char **names, size_t n) {
  for (size_t i = 0; i < n; i++) {
    zx_value value = u_get(src, names[i]);
    if (!u_is_undefined(value)) {
      u_set(dest, names[i], value);
    }
  }
}

static zx_value parse_geometries(zx_value api, zx_value args) {
  zx_value list = u_at(args, 0), out = zxv_object();
  for (size_t i = 0; i < u_length(list); i++) {
    zx_value json = u_at(list, i), type = u_get(json, "type"), geo;
    if (u_is(type, "BufferGeometry") || u_is(type, "InstancedBufferGeometry")) {
      geo = read_geometry(api, json);
    } else {
      zx_value ctor = zxv_get(u_get(api, "solids"), type);
      if (!u_is_function(ctor)) {
        ctor = zxv_get(u_get(api, "contours"), type);
      }
      if (!u_is_function(u_get(ctor, "fromJSON"))) {
        zxv_throw(zxv_string("Unsupported scene geometry"));
      }
      geo = zxv_method2(ctor, "fromJSON", json, u_at(args, 1));
    }
    const char *fields[] = {"uuid", "name", "userData"};
    import_fields(geo, json, fields, u_count(fields));
    zxv_set(out, u_get(json, "uuid"), geo);
  }
  return out;
}

static zx_value import_pixels(zx_value self, zx_value image, int face) {
  zx_value api = u_get(self, "_api");
  if (zxv_is_string(image)) {
    zx_value url =
        url_action(zxv_number(1), zxv_list(image, u_get(self, "resourcePath")));
    zx_value loader = zxv_call1(u_get(api, "ImageLoader"), u_get(self, "manager"));
    return zxv_method1(loader, "load", url);
  }
  if (!u_is_object(image) || !zxv_truth(u_get(image, "data"))) {
    return zxv_null();
  }
  zx_value type = u_get(image, "type"), width = u_get(image, "width"),
           height = u_get(image, "height");
  zx_value ctor =
      zxv_get(u_get(api, "attributes"),
              zxv_concat(zxv_method2(type, "slice", zxv_number(0), zxv_number(-5)),
                         zxv_string("BufferAttribute")));
  if (!u_is_function(ctor)) {
    zxv_throw(zxv_string("Invalid image component type"));
  }
  zx_value data = u_get(zxv_call2(ctor, u_get(image, "data"), zxv_number(1)), "array");
  if (face) {
    return zxv_call3(u_get(u_get(api, "textures"), "DataTexture"), data, width, height);
  }
  return zxv_record("data", data, "width", width, "height", height);
}

static zx_value parse_images(zx_value self, zx_value args) {
  zx_value list = u_at(args, 0), out = zxv_object(),
           textures = u_get(u_get(self, "_api"), "textures");
  int external = 0;
  for (size_t i = 0; i < u_length(list); i++) {
    zx_value entry = u_at(list, i), url = u_get(entry, "url"), image;
    if (zxv_is_array(url)) {
      image = zxv_array();
      for (size_t j = 0; j < u_length(url); j++) {
        zx_value face = u_at(url, j);
        external |= zxv_is_string(face);
        zx_value decoded = import_pixels(self, face, 1);
        if (!u_is_null(decoded)) {
          u_push(image, decoded);
        }
      }
    } else {
      external |= zxv_is_string(url);
      image = import_pixels(self, url, 0);
    }
    zxv_set(out, u_get(entry, "uuid"), zxv_call1(u_get(textures, "Source"), image));
  }
  if (external && u_is_function(u_at(args, 1))) {
    zxv_call0(u_at(args, 1));
  }
  return out;
}

static zx_value parse_textures(zx_value api, zx_value args) {
  zx_value list = u_at(args, 0), out = zxv_object(), textures = u_get(api, "textures");
  for (size_t i = 0; i < u_length(list); i++) {
    zx_value entry = u_at(list, i),
             source = zxv_get(u_at(args, 1), u_get(entry, "image")),
             image = u_get(source, "data");
    int cube = zxv_is_array(image);
    const char *kind = cube ? "CubeTexture"
                       : u_is_object(image) && zxv_truth(u_get(image, "data"))
                           ? "DataTexture"
                           : "Texture";
    zx_value map = zxv_call0(u_get(textures, kind));
    if (cube ? u_length(image) == 6 : zxv_truth(image)) {
      u_set(map, "needsUpdate", zxv_boolean(1));
    }
    u_set(map, "source", source);
    const char *fields[] = {"uuid",
                            "name",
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
                            "unpackAlignment",
                            "compareFunction",
                            "userData"};
    import_fields(map, entry, fields, u_count(fields));
    const char *vectors[] = {"offset", "repeat", "center"};
    for (size_t j = 0; j < u_count(vectors); j++) {
      zx_value v = u_get(entry, vectors[j]);
      if (zxv_is_array(v)) {
        zxv_method1(u_get(map, vectors[j]), "fromArray", v);
      }
    }
    zx_value wrap = u_get(entry, "wrap");
    if (zxv_is_array(wrap)) {
      u_set(map, "wrapS", u_at(wrap, 0));
      u_set(map, "wrapT", u_at(wrap, 1));
    }
    zxv_set(out, u_get(entry, "uuid"), map);
  }
  return out;
}
#endif
