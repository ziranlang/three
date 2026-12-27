#ifndef THREE_OBJECT_COPY_H
#define THREE_OBJECT_COPY_H

/* Copy scene children through add() so parent links and events stay in sync.
 * Renderer geometry and material elements are managed by the owning drawable. */
static void copy_transform(zx_value dest, zx_value src, zx_value recursive) {
  const char *direct[] = {"name",
                          "matrixAutoUpdate",
                          "matrixWorldAutoUpdate",
                          "matrixWorldNeedsUpdate",
                          "visible",
                          "castShadow",
                          "receiveShadow",
                          "frustumCulled",
                          "renderOrder"};
  for (size_t i = 0; i < u_count(direct); i++) {
    u_set(dest, direct[i], u_get(src, direct[i]));
  }
  const char *owned[] = {"position", "rotation", "scale",
                         "up",       "matrix",   "matrixWorld"};
  for (size_t i = 0; i < u_count(owned); i++) {
    zxv_method1(u_get(dest, owned[i]), "copy", u_get(src, owned[i]));
  }
  u_set(u_get(dest, "layers"), "mask", u_get(u_get(src, "layers"), "mask"));
  u_set(dest, "animations", zxv_method0(u_get(src, "animations"), "slice"));
  u_set(
      dest, "userData",
      u_get(zxv_json_parse_safe(zxv_json_stringify(u_get(src, "userData"))), "value"));
  if (u_is_undefined(recursive) || zxv_truth(recursive)) {
    zx_value children = u_get(src, "children");
    size_t count = u_length(children);
    for (size_t i = 0; i < count; i++) {
      zx_value child = u_at(children, i);
      if (zxv_truth(u_get(child, "isObject3D"))) {
        zxv_method1(dest, "add", zxv_method0(child, "clone"));
      }
    }
  }
}

static zx_value transform_copy(zx_value dest, zx_value args) {
  copy_transform(dest, u_at(args, 0), u_at(args, 1));
  return dest;
}

static zx_value transform_clone(zx_value obj, zx_value args);
static void bind_mesh(zx_value obj);

static void bind_copy(zx_value obj) {
  u_set(obj, "copy", zxv_bind(transform_copy, obj));
  u_set(obj, "clone", zxv_bind(transform_clone, obj));
}
#endif
