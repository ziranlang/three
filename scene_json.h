#ifndef THREE_SCENE_JSON_H
#define THREE_SCENE_JSON_H

static zx_value scene_record(zx_value obj);

static zx_value shadow_record(zx_value shadow) {
  zx_value camera = scene_record(u_get(shadow, "camera"));
  zxv_delete_property(camera, zxv_string("matrix"));
  zx_value out = zxv_record("camera", camera), size = u_get(shadow, "mapSize");
  const char *fields[] = {"intensity", "bias", "normalBias", "radius"};
  const double defaults[] = {1, 0, 0, 1};
  for (size_t i = 0; i < u_count(fields); i++) {
    if (u_num(shadow, fields[i]) != defaults[i]) {
      u_set(out, fields[i], u_get(shadow, fields[i]));
    }
  }
  if (u_num(size, "x") != 512 || u_num(size, "y") != 512) {
    u_set(out, "mapSize", zxv_method0(size, "toArray"));
  }
  return out;
}

static void light_record(zx_value out, zx_value obj) {
  u_set(out, "color", zxv_method0(u_get(obj, "color"), "getHex"));
  const char *keys[] = {"intensity", "distance", "angle", "decay",
                        "penumbra",  "width",    "height"};
  copy_present(out, obj, keys, u_count(keys));
  if (u_is_object(u_get(obj, "groundColor"))) {
    u_set(out, "groundColor", zxv_method0(u_get(obj, "groundColor"), "getHex"));
  }
  if (u_is_object(u_get(obj, "target"))) {
    u_set(out, "target", u_get(u_get(obj, "target"), "uuid"));
  }
  if (u_is_object(u_get(obj, "shadow"))) {
    u_set(out, "shadow", shadow_record(u_get(obj, "shadow")));
  }
  if (u_is_object(u_get(obj, "sh"))) {
    u_set(out, "sh", zxv_method0(u_get(obj, "sh"), "toArray"));
  }
}

static void environment_record(zx_value out, zx_value obj) {
  zx_value bg = u_get(obj, "background"), fog = u_get(obj, "fog");
  if (u_is_object(bg) && zxv_truth(u_get(bg, "isColor"))) {
    u_set(out, "background", zxv_method0(bg, "getHex"));
  }
  if (u_is_object(fog)) {
    u_set(out, "fog", zxv_method0(fog, "toJSON"));
  }
  if (u_num(obj, "backgroundBlurriness") > 0) {
    u_set(out, "backgroundBlurriness", u_get(obj, "backgroundBlurriness"));
  }
  const char *intensities[] = {"backgroundIntensity", "environmentIntensity"};
  const char *rotations[] = {"backgroundRotation", "environmentRotation"};
  for (int i = 0; i < 2; i++) {
    if (u_num(obj, intensities[i]) != 1) {
      u_set(out, intensities[i], u_get(obj, intensities[i]));
    }
    u_set(out, rotations[i], zxv_method0(u_get(obj, rotations[i]), "toArray"));
  }
}

static zx_value scene_record(zx_value obj) {
  zx_value out = zxv_record("uuid", u_get(obj, "uuid"), "type", u_get(obj, "type"),
                            "layers", u_get(u_get(obj, "layers"), "mask"), "matrix",
                            zxv_method0(u_get(obj, "matrix"), "toArray"), "up",
                            zxv_method0(u_get(obj, "up"), "toArray"));
  const char *fields[] = {"name",    "castShadow",    "receiveShadow",   "renderOrder",
                          "visible", "frustumCulled", "matrixAutoUpdate"};
  for (size_t i = 0; i < u_count(fields); i++) {
    zx_value v = u_get(obj, fields[i]);
    if (zxv_truth(v) != (i >= 4)) {
      u_set(out, fields[i], v);
    }
  }
  if (u_length(zxv_keys(u_get(obj, "userData")))) {
    u_set(out, "userData", u_get(obj, "userData"));
  }
  if (zxv_truth(u_get(obj, "isCamera"))) {
    const char *keys[] = {"zoom", "left", "right", "top",    "bottom",    "near",
                          "far",  "fov",  "focus", "aspect", "filmGauge", "filmOffset"};
    copy_present(out, obj, keys, u_count(keys));
    if (u_is_object(u_get(obj, "view"))) {
      u_set(out, "view", three_shallow_copy(u_get(obj, "view")));
    }
  }
  if (zxv_truth(u_get(obj, "isLight"))) {
    light_record(out, obj);
  }
  if (zxv_truth(u_get(obj, "isScene"))) {
    environment_record(out, obj);
  }
  if (zxv_truth(u_get(obj, "isLOD"))) {
    zx_value levels = u_get(obj, "levels"), refs = zxv_array();
    if (!zxv_truth(u_get(obj, "autoUpdate"))) {
      u_set(out, "autoUpdate", zxv_boolean(0));
    }
    for (size_t i = 0; i < u_length(levels); i++) {
      zx_value entry = three_shallow_copy(u_at(levels, i));
      u_set(entry, "object", u_get(u_get(entry, "object"), "uuid"));
      u_push(refs, entry);
    }
    u_set(out, "levels", refs);
  }
  // Renderer attributes and materials are also element children. Only actual
  // scene objects belong to the hierarchy, and parent links must stay out.
  zx_value children = u_get(obj, "children"), records = zxv_array();
  for (size_t i = 0; i < u_length(children); i++) {
    zx_value child = u_at(children, i);
    if (zxv_truth(u_get(child, "isObject3D"))) {
      u_push(records, scene_record(child));
    }
  }
  if (u_length(records)) {
    u_set(out, "children", records);
  }
  return out;
}

static zx_value scene_json(zx_value obj, zx_value args) {
  zx_value out = zxv_record("object", scene_record(obj)), meta = u_at(args, 0);
  if (u_is_undefined(meta) || zxv_is_string(meta)) {
    u_set(out, "metadata",
          zxv_record("version", zxv_number(4.7), "type", zxv_string("Object"),
                     "generator", zxv_string("Object3D.toJSON")));
  }
  return out;
}
#endif
