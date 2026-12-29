#ifndef THREE_MATERIAL_JSON_H
#define THREE_MATERIAL_JSON_H

static zx_value material_hook(zx_value self, zx_value args) {
  (void)self;
  (void)args;
  return zxv_undefined();
}

static zx_value uniform_record(zx_value value, zx_value meta) {
  const char *flags[] = {"isTexture", "isColor",   "isVector2", "isVector3",
                         "isVector4", "isMatrix3", "isMatrix4"};
  const char *tags[] = {"t", "c", "v2", "v3", "v4", "m3", "m4"};
  if (u_is_object(value)) {
    for (size_t i = 0; i < u_count(flags); i++) {
      if (!zxv_truth(u_get(value, flags[i]))) {
        continue;
      }
      zx_value encoded = i == 0   ? u_get(zxv_method1(value, "toJSON", meta), "uuid")
                         : i == 1 ? zxv_method0(value, "getHex")
                                  : zxv_method0(value, "toArray");
      return zxv_record("type", zxv_string(tags[i]), "value", encoded);
    }
  }
  return zxv_record("value", value);
}

static void shader_record(zx_value out, zx_value obj, zx_value meta) {
  const char *keys[] = {"vertexShader", "fragmentShader", "glslVersion", "lights",
                        "clipping"};
  for (size_t i = 0; i < u_count(keys); i++) {
    u_set(out, keys[i], u_get(obj, keys[i]));
  }
  zx_value uniforms = u_get(obj, "uniforms"), names = zxv_keys(uniforms),
           encoded = zxv_object();
  for (size_t i = 0; i < u_length(names); i++) {
    zx_value key = u_at(names, i);
    zxv_set(encoded, key, uniform_record(u_get(zxv_get(uniforms, key), "value"), meta));
  }
  u_set(out, "uniforms", encoded);
  if (u_length(zxv_keys(u_get(obj, "defines")))) {
    u_set(out, "defines", u_get(obj, "defines"));
  }
  zx_value extensions = u_get(obj, "extensions"), enabled = zxv_object();
  names = zxv_keys(extensions);
  for (size_t i = 0; i < u_length(names); i++) {
    zx_value key = u_at(names, i);
    if (zxv_truth(zxv_get(extensions, key))) {
      zxv_set(enabled, key, zxv_boolean(1));
    }
  }
  if (u_length(zxv_keys(enabled))) {
    u_set(out, "extensions", enabled);
  }
}

static zx_value material_json(zx_value obj, zx_value args) {
  zx_value meta = u_at(args, 0);
  int root = u_is_undefined(meta) || zxv_is_string(meta);
  if (root) {
    meta = zxv_record("textures", zxv_object(), "images", zxv_object());
  }
  zx_value header =
      zxv_record("version", zxv_number(4.7), "type", zxv_string("Material"),
                 "generator", zxv_string("Material.toJSON"));
  zx_value out = zxv_record("metadata", header, "uuid", u_get(obj, "uuid"), "type",
                            u_get(obj, "type"));
  if (zxv_truth(u_get(obj, "name"))) {
    u_set(out, "name", u_get(obj, "name"));
  }
  if (u_length(zxv_keys(u_get(obj, "userData")))) {
    u_set(out, "userData", u_get(obj, "userData"));
  }
  const char *colors[] = {"color",      "blendColor",       "specular",     "emissive",
                          "sheenColor", "attenuationColor", "specularColor"};
  for (size_t i = 0; i < u_count(colors); i++) {
    zx_value color = u_get(obj, colors[i]);
    if (u_is_object(color)) {
      u_set(out, colors[i], zxv_method0(color, "getHex"));
    }
  }
  const char *on[] = {"vertexColors",    "transparent",        "stencilWrite",
                      "polygonOffset",   "dithering",          "alphaHash",
                      "alphaToCoverage", "premultipliedAlpha", "forceSinglePass",
                      "wireframe",       "flatShading"};
  const char *off[] = {"depthTest", "depthWrite", "colorWrite",
                       "visible",   "toneMapped", "fog"};
  for (size_t i = 0; i < u_count(on); i++) {
    if (zxv_truth(u_get(obj, on[i]))) {
      u_set(out, on[i], zxv_boolean(1));
    }
  }
  for (size_t i = 0; i < u_count(off); i++) {
    if (zxv_equal(u_get(obj, off[i]), zxv_boolean(0))) {
      u_set(out, off[i], zxv_boolean(0));
    }
  }
  const char *numbers[] = {"side",
                           "blending",
                           "blendSrc",
                           "blendDst",
                           "blendEquation",
                           "depthFunc",
                           "stencilWriteMask",
                           "stencilFunc",
                           "stencilRef",
                           "stencilFuncMask",
                           "stencilFail",
                           "stencilZFail",
                           "stencilZPass",
                           "blendAlpha",
                           "rotation",
                           "polygonOffsetFactor",
                           "polygonOffsetUnits",
                           "linewidth",
                           "emissiveIntensity"};
  const int defaults[] = {0,    1,    204,  205, 100, 3, 255, 519, 0, 255,
                          7680, 7680, 7680, 0,   0,   0, 0,   1,   1};
  for (size_t i = 0; i < u_count(numbers); i++) {
    zx_value v = u_get(obj, numbers[i]);
    if (zxv_is_number(v) && zxv_as_number(v) != defaults[i]) {
      u_set(out, numbers[i], v);
    }
  }
  if (u_num(obj, "opacity") < 1) {
    u_set(out, "opacity", u_get(obj, "opacity"));
  }
  if (u_num(obj, "alphaTest") > 0) {
    u_set(out, "alphaTest", u_get(obj, "alphaTest"));
  }
  if (u_num(obj, "wireframeLinewidth") > 1) {
    u_set(out, "wireframeLinewidth", u_get(obj, "wireframeLinewidth"));
  }
  const char *direct[] = {"roughness",
                          "metalness",
                          "shininess",
                          "size",
                          "sizeAttenuation",
                          "dashSize",
                          "gapSize",
                          "scale",
                          "reflectivity",
                          "refractionRatio",
                          "shadowSide",
                          "blendSrcAlpha",
                          "blendDstAlpha",
                          "blendEquationAlpha",
                          "ior",
                          "transmission",
                          "thickness",
                          "clearcoat",
                          "clearcoatRoughness",
                          "specularIntensity",
                          "sheen",
                          "sheenRoughness",
                          "dispersion",
                          "anisotropy",
                          "anisotropyRotation"};
  for (size_t i = 0; i < u_count(direct); i++) {
    zx_value v = u_get(obj, direct[i]);
    if (!u_is_undefined(v) && !u_is_null(v)) {
      u_set(out, direct[i], v);
    }
  }
  if (u_is_object(u_get(obj, "envMapRotation"))) {
    u_set(out, "envMapRotation", zxv_method0(u_get(obj, "envMapRotation"), "toArray"));
  }
  zx_value keys = zxv_keys(obj);
  for (size_t i = 0; i < u_length(keys); i++) {
    zx_value key = u_at(keys, i), value = zxv_get(obj, key);
    if (u_is_object(value) && zxv_truth(u_get(value, "isTexture"))) {
      zxv_set(out, key, u_get(zxv_method1(value, "toJSON", meta), "uuid"));
    }
  }
  if (zxv_truth(u_get(obj, "isShaderMaterial"))) {
    shader_record(out, obj, meta);
  }
  if (root) {
    const char *tables[] = {"textures", "images"};
    for (int i = 0; i < 2; i++) {
      zx_value records = u_get(meta, tables[i]), ids = zxv_keys(records),
               items = zxv_array();
      for (size_t j = 0; j < u_length(ids); j++) {
        zx_value item = zxv_get(records, u_at(ids, j));
        zxv_delete_property(item, zxv_string("metadata"));
        u_push(items, item);
      }
      if (u_length(items)) {
        u_set(out, tables[i], items);
      }
    }
  }
  return out;
}
#endif
