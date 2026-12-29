#ifndef THREE_LIGHTING_H
#define THREE_LIGHTING_H

static zx_value shadow_dispose(zx_value shadow, zx_value args) {
  (void)args;
  const char *keys[] = {"map", "mapPass"};
  for (size_t i = 0; i < u_count(keys); i++) {
    zx_value target = u_get(shadow, keys[i]);
    if (u_is_object(target)) {
      zxv_method0(target, "dispose");
    }
  }
  return zxv_undefined();
}

static zx_value make_shadow(int directional, int spot) {
  zx_value api = u_get(object_class(), "_views");
  zx_value camera =
      directional ? zxv_call(u_get(api, "OrthographicCamera"),
                             zxv_list(zxv_number(-5), zxv_number(5), zxv_number(5),
                                      zxv_number(-5), zxv_number(.5), zxv_number(500)))
                  : zxv_call(u_get(api, "PerspectiveCamera"),
                             zxv_list(zxv_number(spot ? 50 : 90), zxv_number(1),
                                      zxv_number(.5), zxv_number(500)));
  zx_value shadow =
      zxv_record("camera", camera, "map", zxv_null(), "mapPass", zxv_null(), "mapSize",
                 zxv_call2(u_get(api, "Vector2"), zxv_number(512), zxv_number(512)));
  u_set(shadow,
        directional ? "isDirectionalLightShadow"
        : spot      ? "isSpotLightShadow"
                    : "isPointLightShadow",
        zxv_boolean(1));
  u_number(shadow, "intensity", 1);
  u_number(shadow, "bias", 0);
  u_number(shadow, "normalBias", 0);
  u_number(shadow, "radius", 1);
  u_number(shadow, "blurSamples", 8);
  u_number(shadow, "mapType", 1009);
  u_set(shadow, "autoUpdate", zxv_boolean(1));
  u_set(shadow, "needsUpdate", zxv_boolean(0));
  if (spot) {
    u_number(shadow, "focus", 1);
    u_number(shadow, "aspect", 1);
  }
  u_set(shadow, "dispose", zxv_bind(shadow_dispose, shadow));
  return shadow;
}

static zx_value light_dispose(zx_value light, zx_value args) {
  (void)args;
  if (u_is_object(u_get(light, "shadow"))) {
    zxv_method0(u_get(light, "shadow"), "dispose");
  }
  return zxv_undefined();
}

static void copy_present(zx_value dst, zx_value src, const char **keys, size_t count) {
  for (size_t i = 0; i < count; i++) {
    zx_value value = u_get(src, keys[i]);
    if (!u_is_undefined(value)) {
      u_set(dst, keys[i], value);
    }
  }
}

static zx_value light_copy(zx_value dst, zx_value args) {
  zx_value src = u_at(args, 0);
  copy_transform(dst, src, u_at(args, 1));
  const char *keys[] = {"intensity", "distance", "angle", "penumbra",
                        "decay",     "width",    "height"};
  copy_present(dst, src, keys, u_count(keys));
  const char *owned[] = {"color", "groundColor", "sh"};
  for (size_t i = 0; i < u_count(owned); i++) {
    if (u_is_object(u_get(dst, owned[i]))) {
      zxv_method1(u_get(dst, owned[i]), "copy", u_get(src, owned[i]));
    }
  }
  if (u_is_object(u_get(src, "target"))) {
    u_set(dst, "target", zxv_method0(u_get(src, "target"), "clone"));
  }
  zx_value old = u_get(src, "shadow");
  if (u_is_object(old)) {
    // A copied light owns its camera and settings, never the source's render targets.
    zx_value shadow = make_shadow(zxv_truth(u_get(src, "isDirectionalLight")),
                                  zxv_truth(u_get(src, "isSpotLight")));
    const char *settings[] = {"intensity",   "bias",       "radius",      "autoUpdate",
                              "needsUpdate", "normalBias", "blurSamples", "focus"};
    copy_present(shadow, old, settings, u_count(settings));
    zxv_method1(u_get(shadow, "mapSize"), "copy", u_get(old, "mapSize"));
    u_set(shadow, "camera", zxv_method0(u_get(old, "camera"), "clone"));
    u_set(dst, "shadow", shadow);
  }
  return dst;
}

static zx_value light_field(zx_value cap, zx_value args) {
  (void)args;
  zx_value value = zxv_get(u_at(cap, 0), u_at(cap, 1));
  if (!u_is_object(value)) {
    return value;
  }
  return zxv_concat(zxv_string("#"), zxv_method0(value, "getHexString"));
}

static void bind_light_color(zx_value node, const char *name, zx_value input) {
  zx_value ctor = u_get(u_get(object_class(), "_views"), "Color");
  u_set(node, name,
        zxv_call1(ctor, u_is_undefined(input) ? zxv_number(0xffffff) : input));
  u_attr(node, name, zxv_bind(light_field, zxv_list(node, zxv_string(name))));
}
#endif
