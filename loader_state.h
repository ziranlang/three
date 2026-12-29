#ifndef THREE_LOADER_STATE_H
#define THREE_LOADER_STATE_H

/* Listeners on an earlier request retain its signal. A second abort of
 * that signal is a no-op, even after the loader has started a new request. */
static zx_value abort_signal(zx_value signal, zx_value args) {
  if (!zxv_truth(u_get(signal, "aborted"))) {
    u_set(signal, "aborted", zxv_boolean(1));
    zx_value reason = u_at(args, 0);
    if (u_is_undefined(reason)) {
      reason = zxv_record("name", zxv_string("AbortError"), "message",
                          zxv_string("This operation was aborted"));
    }
    u_set(signal, "reason", reason);
    zx_value event = zxv_record("type", zxv_string("abort"));
    zxv_method1(signal, "dispatchEvent", event);
    if (u_is_function(u_get(signal, "onabort"))) {
      zxv_method1(signal, "onabort", event);
    }
  }
  return zxv_undefined();
}

static zx_value new_controller(void) {
  zx_value signal =
      attach_events(zxv_record("aborted", zxv_boolean(0), "onabort", zxv_null()));
  return zxv_record("signal", signal, "abort", zxv_bind(abort_signal, signal));
}

static zx_value abort_load(zx_value cap, zx_value args) {
  (void)args;
  zx_value owner = u_at(cap, 0);
  int kind = u_int(cap, 1);
  if (kind == MANAGER || kind == FILE_DATA || kind == BITMAP_DATA) {
    const char *key = kind == MANAGER ? "abortController" : "_abortController";
    zxv_method0(u_get(owner, key), "abort");
    u_set(owner, key, new_controller());
  }
  return owner;
}

static zx_value loader_hook(zx_value self, zx_value args) {
  (void)self;
  (void)args;
  return zxv_undefined();
}

static zx_value bind_import(zx_value cap, zx_value args) {
  zx_value obj = u_at(args, 0), root = u_at(cap, 0), api = u_at(cap, 1),
           skeletons = u_at(cap, 2);
  if (!u_is_undefined(skeletons)) {
    if (zxv_truth(u_get(obj, "isSkinnedMesh"))) {
      zx_value skeleton = zxv_get(skeletons, u_get(obj, "skeleton"));
      if (u_is_object(skeleton)) {
        zxv_method2(obj, "bind", skeleton, u_get(obj, "bindMatrix"));
      }
    }
  } else if (zxv_truth(u_get(obj, "isDirectionalLight")) ||
             zxv_truth(u_get(obj, "isSpotLight"))) {
    zx_value target = zxv_method2(root, "getObjectByProperty", zxv_string("uuid"),
                                  u_get(obj, "target"));
    if (!u_is_object(target)) {
      target = zxv_call0(u_get(u_get(api, "nodes"), "Object3D"));
    }
    u_set(obj, "target", target);
  }
  return zxv_undefined();
}

static zx_value bind_imports(zx_value api, zx_value args) {
  zx_value root = u_at(args, 0);
  zxv_method1(root, "traverse",
              zxv_bind(bind_import, zxv_list(root, api, u_at(args, 1))));
  return zxv_undefined();
}

static zx_value collect_bone(zx_value lookup, zx_value args) {
  zx_value node = u_at(args, 0);
  if (zxv_truth(u_get(node, "isBone"))) {
    zxv_set(lookup, u_get(node, "uuid"), node);
  }
  return zxv_undefined();
}

static zx_value parse_parts(zx_value cap, zx_value args) {
  zx_value api = u_at(cap, 0), list = u_at(args, 0), out = zxv_object(),
           bones = zxv_object();
  int skeleton = u_int(cap, 1);
  if (skeleton && u_length(list)) {
    zxv_method1(u_at(args, 1), "traverse", zxv_bind(collect_bone, bones));
  }
  for (size_t i = 0; i < u_length(list); i++) {
    zx_value item = zxv_call0(u_get(api, skeleton ? "createSkeleton" : "Shape"));
    zxv_method2(item, "fromJSON", u_at(list, i), bones);
    zxv_set(out, u_get(item, "uuid"), item);
  }
  return out;
}
#endif
