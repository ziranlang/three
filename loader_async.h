#ifndef THREE_LOADER_ASYNC_H
#define THREE_LOADER_ASYNC_H

/* Preserve the public callback protocol, including custom Loader subclasses. */
static zx_value finish_request(zx_value cap, zx_value args) {
  zxv_awaitable_settle(u_at(cap, 0), u_at(args, 0), u_int(cap, 1));
  return zxv_undefined();
}

static zx_value invoke_loader(zx_value cap, zx_value args) {
  (void)args;
  zx_value self = u_at(cap, 0), input = u_at(cap, 1), p = u_at(cap, 2);
  int op = u_int(cap, 3);
  if (op) {
    return zxv_call1(u_get(self, op == 1 ? "parse" : "parseImages"), u_at(input, 0));
  }
  return zxv_call_this(u_get(self, "load"), self,
                       zxv_list(u_at(input, 0), u_bind(finish_request, p, 0, 0),
                                u_at(input, 1), u_bind(finish_request, p, 1, 0)));
}

static zx_value request_async(zx_value cap, zx_value args) {
  zx_value p = zxv_awaitable_new();
  zx_value result = zxv_protect(
      zxv_bind(invoke_loader, zxv_list(u_at(cap, 0), args, p, u_at(cap, 1))));
  int failed = !zxv_truth(u_at(result, 0));
  if (failed || u_int(cap, 1)) {
    zxv_awaitable_settle(p, u_at(result, 1), failed);
  }
  return p;
}

static void texture_payload(zx_value texture, zx_value data, int raw) {
  zx_value image = u_get(texture, "image"), mips = u_get(data, "mipmaps");
  const char *size[] = {"width", "height", "data"};
  import_fields(image, data, size, u_count(size));
  if (raw) {
    u_number(texture, "magFilter", 1006);
    u_number(texture, "minFilter", 1006);
    const char *props[] = {"image",     "wrapS",      "wrapT",          "magFilter",
                           "minFilter", "anisotropy", "colorSpace",     "flipY",
                           "format",    "type",       "generateMipmaps"};
    import_fields(texture, data, props, u_count(props));
    if (!u_is_undefined(mips)) {
      u_number(texture, "minFilter", 1008);
    }
  } else {
    u_set(texture, "format", u_get(data, "format"));
  }
  if (!raw && zxv_truth(u_get(data, "isCubemap"))) {
    int count = (int)u_num(data, "mipmapCount");
    if (count <= 0 || u_length(mips) != (size_t)count * 6) {
      zxv_throw(zxv_error(zxv_string("Invalid cubemap mip levels")));
    }
    zx_value faces = zxv_array();
    for (int i = 0; i < 6; i++) {
      zx_value face = zxv_record("mipmaps",
                                 zxv_method2(mips, "slice", zxv_number(i * count),
                                             zxv_number((i + 1) * count)),
                                 "format", u_get(data, "format"));
      import_fields(face, data, size, 2);
      u_push(faces, face);
    }
    u_set(texture, "image", faces);
  } else if (!u_is_undefined(mips)) {
    u_set(texture, "mipmaps", mips);
  }
  if (u_num(data, "mipmapCount") == 1) {
    u_number(texture, "minFilter", 1006);
  }
  u_set(texture, "needsUpdate", zxv_boolean(1));
}

static zx_value report_load_error(zx_value cap, zx_value args) {
  zx_value request = u_at(cap, 1), callback = u_at(request, 3);
  if (u_is_function(callback)) {
    zxv_call1(callback, u_at(args, 0));
  }
  zxv_method1(u_get(u_at(cap, 0), "manager"), "itemError", u_at(request, 0));
  return zxv_undefined();
}

static zx_value decode_asset(zx_value cap, zx_value args) {
  (void)args;
  zx_value self = u_at(cap, 0), request = u_at(cap, 1), value = u_at(cap, 3),
           texture = u_at(cap, 4), done = u_at(request, 1);
  int kind = u_int(cap, 2);
  if (kind == AUDIO_DATA) {
    if (!u_is_function(u_get(value, "getChannelData"))) {
      zx_value host =
          zxv_method0(u_get(u_get(self, "_api"), "AudioContext"), "getContext");
      zx_value job = zxv_method2(host, "decodeAudioData",
                                 zxv_method1(value, "slice", zxv_number(0)), done);
      if (u_is_function(u_get(job, "catch"))) {
        zxv_method1(job, "catch", zxv_bind(report_load_error, cap));
      }
      return zxv_undefined();
    }
  } else if (kind == RAW_DATA || kind == COMPRESSED_DATA) {
    if (!u_is_function(u_get(self, "parse"))) {
      zxv_throw(zxv_error(zxv_string("Texture loader requires a format parser")));
    }
    zx_value parsed = kind == RAW_DATA
                          ? zxv_method1(self, "parse", value)
                          : zxv_method2(self, "parse", value, zxv_boolean(1));
    texture_payload(texture, parsed, kind == RAW_DATA);
    if (kind == RAW_DATA && u_is_function(done)) {
      return zxv_call2(done, texture, parsed);
    }
    value = texture;
  } else {
    if (zxv_is_string(value)) {
      zx_value parsed = zxv_json_parse_safe(value);
      if (!zxv_truth(u_get(parsed, "ok"))) {
        zxv_throw(zxv_error(zxv_string("Invalid asset JSON")));
      }
      value = u_get(parsed, "value");
    }
    if (kind == OBJECT_DATA) {
      zx_value type = u_get(u_get(value, "metadata"), "type");
      if (!zxv_is_string(type) || u_is(zxv_method0(type, "toLowerCase"), "geometry")) {
        zxv_throw(zxv_error(zxv_string("Invalid object metadata")));
      }
    }
    value = zxv_method1(self, "parse", value);
  }
  if (u_is_function(done)) {
    zxv_call1(done, value);
  }
  return zxv_undefined();
}

static zx_value deliver_asset(zx_value cap, zx_value args) {
  (void)args;
  zx_value result = zxv_protect(zxv_bind(decode_asset, cap));
  if (!zxv_truth(u_at(result, 0))) {
    report_load_error(cap, zxv_list(u_at(result, 1)));
  }
  zxv_method1(u_get(u_at(cap, 0), "manager"), "itemEnd", u_at(cap, 5));
  return zxv_undefined();
}

static zx_value request_asset(zx_value self, zx_value args, int kind) {
  zx_value key = u_at(args, 0), api = u_get(self, "_api"),
           manager = u_get(self, "manager"), path = u_get(self, "path");
  if (kind == OBJECT_DATA && !u_length(u_get(self, "resourcePath"))) {
    u_set(self, "resourcePath",
          u_length(path) ? path : url_action(zxv_number(0), zxv_list(key)));
  }
  zx_value url = zxv_method1(manager, "resolveURL", zxv_concat(path, key));
  zx_value item =
      zxv_method1(u_get(api, "Cache"), "get", zxv_concat(zxv_string("file:"), url));
  zx_value texture = zxv_undefined();
  if (kind == RAW_DATA || kind == COMPRESSED_DATA) {
    texture = zxv_call0(u_get(u_get(api, "textures"),
                              kind == RAW_DATA ? "DataTexture" : "CompressedTexture"));
  }
  zxv_method1(manager, "itemStart", url);
  if (u_is_undefined(item)) {
    zxv_method1(manager, "itemError", url);
    zxv_method1(manager, "itemEnd", url);
    zx_value error =
        zxv_error(zxv_string("Requested asset is absent from THREE.Cache"));
    if (!u_is_function(u_at(args, 3))) {
      zxv_throw(error);
    }
    zxv_job_enqueue(u_at(args, 3), zxv_list(error));
  } else {
    zx_value state = zxv_list(self, args, zxv_number(kind), item, texture, url);
    zxv_job_enqueue(zxv_bind(deliver_asset, state), zxv_array());
  }
  return texture;
}
#endif
