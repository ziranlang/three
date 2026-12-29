#include "uniforms.h"
#include "vectors.h"
#include "material_json.h"

enum {
  MAT_BASE,
  BASIC,
  LAMBERT,
  STANDARD,
  PHONG,
  PHYSICAL,
  DEPTH,
  DISTANCE,
  MATCAP,
  NORMAL,
  TOON,
  LINE_BASIC,
  LINE_DASHED,
  POINTS_MAT,
  SHADOW,
  SPRITE_MAT,
  SHADER,
  RAW_SHADER
};

enum { SET_VALUES, MAT_COPY, MAT_CLONE, MAT_DISPOSE };

static const char *material_type(int kind) {
  const char *names[] = {"Material",
                         "MeshBasicMaterial",
                         "MeshLambertMaterial",
                         "MeshStandardMaterial",
                         "MeshPhongMaterial",
                         "MeshPhysicalMaterial",
                         "MeshDepthMaterial",
                         "MeshDistanceMaterial",
                         "MeshMatcapMaterial",
                         "MeshNormalMaterial",
                         "MeshToonMaterial",
                         "LineBasicMaterial",
                         "LineDashedMaterial",
                         "PointsMaterial",
                         "ShadowMaterial",
                         "SpriteMaterial",
                         "ShaderMaterial",
                         "RawShaderMaterial"};
  return names[kind];
}

static zx_value program_key(zx_value obj, zx_value args) {
  (void)args;
  return zxv_method0(u_get(obj, "onBeforeCompile"), "toString");
}

static zx_value make_material(zx_value context, zx_value args);

static unsigned next_material_id;

/* A change in strength only requires a new program when it enables or
 * disables the feature. Keep the numeric value in its accessor closure. */
static const char *program_features[] = {"alphaTest",   "anisotropy", "clearcoat",
                                         "iridescence", "dispersion", "sheen",
                                         "transmission"};

static zx_value change_feature(zx_value state, zx_value args) {
  zx_value material = u_at(state, 0), current = u_at(state, 1);
  if (!u_length(args)) {
    return current;
  }
  zx_value next = u_at(args, 0);
  if ((u_value_number(current) > 0) != (u_value_number(next) > 0)) {
    u_number(material, "version", u_num(material, "version") + 1);
  }
  zxv_set(state, zxv_number(1), next);
  return zxv_undefined();
}

static zx_value mark_material(zx_value self, zx_value args) {
  if (zxv_equal(u_at(args, 0), zxv_boolean(1))) {
    u_number(self, "version", u_num(self, "version") + 1);
  }
  return zxv_undefined();
}

static zx_value physical_reflectivity(zx_value self, zx_value args) {
  if (u_length(args)) {
    double scale = .4 * u_at_number(args, 0);
    u_number(self, "ior", (1 + scale) / (1 - scale));
    return zxv_undefined();
  }
  double ior = u_num(self, "ior");
  double reflection = 2.5 * (ior - 1) / (ior + 1);
  return zxv_number(reflection < 0 ? 0 : reflection > 1 ? 1 : reflection);
}

static void material_defaults(zx_value obj, zx_value manager, int kind) {
  zxv_define_property(obj, zxv_string("id"),
                      zxv_record("value", zxv_number(next_material_id++)));
  u_set(obj, "uuid", three_uuid());
  u_number(obj, "version", 0);
  zxv_define_property(obj, zxv_string("needsUpdate"),
                      zxv_record("set", zxv_bind(mark_material, obj)));
  size_t count = kind == PHYSICAL ? u_count(program_features) : 1;
  for (size_t i = 0; i < count; i++) {
    zx_value access = zxv_bind(change_feature, zxv_list(obj, zxv_number(0)));
    zxv_define_property(obj, zxv_string(program_features[i]),
                        zxv_record("get", access, "set", access));
  }
  const char *disabled[] = {"alphaHash",          "alphaToCoverage", "clipIntersection",
                            "clipShadows",        "dithering",       "polygonOffset",
                            "premultipliedAlpha", "stencilWrite"};
  for (size_t i = 0; i < u_count(disabled); i++) {
    u_set(obj, disabled[i], zxv_boolean(0));
  }
  const char *unset[] = {"blendDstAlpha", "blendSrcAlpha", "blendEquationAlpha",
                         "precision",     "shadowSide",    "clippingPlanes"};
  for (size_t i = 0; i < u_count(unset); i++) {
    u_set(obj, unset[i], zxv_null());
  }
  u_set(obj, "userData", zxv_object());
  u_set(obj, "allowOverride", zxv_boolean(1));
  u_set(obj, "colorWrite", zxv_boolean(1));
  u_set(obj, "forceSinglePass", zxv_boolean(kind >= SHADER));
  u_set(obj, "blendColor", color(manager, zxv_list(zxv_number(0))));
  u_number(obj, "blendAlpha", 0);
  u_number(obj, "blendEquation", 100);
  u_number(obj, "blendSrc", 204);
  u_number(obj, "blendDst", 205);
  u_number(obj, "depthFunc", 3);
  u_number(obj, "stencilWriteMask", 255);
  u_number(obj, "stencilFuncMask", 255);
  u_number(obj, "stencilFunc", 519);
  u_number(obj, "stencilRef", 0);
  u_number(obj, "stencilFail", 7680);
  u_number(obj, "stencilZFail", 7680);
  u_number(obj, "stencilZPass", 7680);
  u_number(obj, "polygonOffsetFactor", 0);
  u_number(obj, "polygonOffsetUnits", 0);
}

static void material_maps(zx_value obj, int kind) {
  if ((kind >= BASIC && kind <= TOON && kind != NORMAL) || kind == LINE_BASIC ||
      kind == LINE_DASHED || kind == POINTS_MAT || kind == SPRITE_MAT) {
    u_set(obj, "map", zxv_null());
    if (kind != LINE_BASIC && kind != LINE_DASHED) {
      u_set(obj, "alphaMap", zxv_null());
    }
  }
  if (kind >= LAMBERT && kind <= TOON) {
    u_set(obj, "displacementMap", zxv_null());
    if (kind != DEPTH && kind != DISTANCE) {
      u_set(obj, "bumpMap", zxv_null());
      u_set(obj, "normalMap", zxv_null());
      u_number(obj, "normalMapType", 0);
    }
  }
  if ((kind >= LAMBERT && kind <= PHYSICAL) || kind == TOON) {
    u_set(obj, "emissiveMap", zxv_null());
    u_set(obj, "aoMap", zxv_null());
    u_set(obj, "lightMap", zxv_null());
    u_set(obj, "wireframeLinecap", zxv_string("round"));
    u_set(obj, "wireframeLinejoin", zxv_string("round"));
  }
  if (kind == BASIC) {
    u_set(obj, "aoMap", zxv_null());
    u_set(obj, "lightMap", zxv_null());
    u_number(obj, "aoMapIntensity", 1);
    u_number(obj, "lightMapIntensity", 1);
    u_set(obj, "wireframe", zxv_boolean(0));
    u_number(obj, "wireframeLinewidth", 1);
    u_set(obj, "wireframeLinecap", zxv_string("round"));
    u_set(obj, "wireframeLinejoin", zxv_string("round"));
  }
  if (kind >= BASIC && kind <= PHYSICAL) {
    u_set(obj, "envMap", zxv_null());
  }
  if (kind == BASIC || kind == LAMBERT || kind == PHONG) {
    u_set(obj, "specularMap", zxv_null());
    u_number(obj, "combine", 0);
    u_number(obj, "reflectivity", 1);
    u_number(obj, "refractionRatio", .98);
  }
  if (kind == MATCAP || kind == TOON) {
    u_set(obj, kind == MATCAP ? "matcap" : "gradientMap", zxv_null());
    u_set(obj, "defines",
          kind == MATCAP ? zxv_record("MATCAP", zxv_string(""))
                         : zxv_record("TOON", zxv_string("")));
  }
}

static void physical_defaults(zx_value obj, zx_value manager) {
  const char *maps[] = {
      "anisotropyMap",         "clearcoatMap",      "clearcoatNormalMap",
      "clearcoatRoughnessMap", "iridescenceMap",    "iridescenceThicknessMap",
      "sheenColorMap",         "sheenRoughnessMap", "specularColorMap",
      "specularIntensityMap",  "thicknessMap",      "transmissionMap",
      "metalnessMap",          "roughnessMap"};
  for (size_t i = 0; i < u_count(maps); i++) {
    u_set(obj, maps[i], zxv_null());
  }
  u_set(obj, "defines",
        zxv_record("STANDARD", zxv_string(""), "PHYSICAL", zxv_string("")));
  zx_value access = zxv_bind(physical_reflectivity, obj);
  zxv_define_property(obj, zxv_string("reflectivity"),
                      zxv_record("get", access, "set", access));
  u_number(obj, "anisotropyRotation", 0);
  u_number(obj, "iridescenceIOR", 1.3);
  u_set(obj, "iridescenceThicknessRange", zxv_list(zxv_number(100), zxv_number(400)));
  u_number(obj, "sheenRoughness", 1);
  u_number(obj, "attenuationDistance", INFINITY);
  u_set(obj, "sheenColor", color(manager, zxv_list(zxv_number(0))));
  u_set(obj, "attenuationColor", color(manager, zxv_list(zxv_number(0xffffff))));
  u_set(obj, "specularColor", color(manager, zxv_list(zxv_number(0xffffff))));
}

/* Mesh materials keep their native Fiber element tag. Only properties that
 * scene3d consumes belong in props. The other maps stay on the material. */
static int mesh_element(zx_value obj) {
  return zxv_truth(u_get(obj, "isMeshBasicMaterial")) ||
         zxv_truth(u_get(obj, "isMeshLambertMaterial")) ||
         (zxv_truth(u_get(obj, "isMeshStandardMaterial")) &&
          !zxv_truth(u_get(obj, "isMeshPhysicalMaterial")));
}

static zx_value surface_value(zx_value captured, zx_value args) {
  (void)args;
  zx_value material = u_at(captured, 0), key = u_at(captured, 1),
           value = zxv_get(material, key);
  if (u_is(key, "color") || u_is(key, "emissive")) {
    return zxv_concat(zxv_string("#"), zxv_method0(value, "getHexString"));
  }
  if (u_is(key, "map") && u_is_function(value)) {
    return zxv_call0(value);
  }
  return value;
}

static void render_surface(zx_value obj) {
  const char *keys[] = {
      "color",     "opacity",  "transparent", "depthTest",         "depthWrite",
      "side",      "blending", "toneMapped",  "vertexColors",      "fog",
      "alphaTest", "map",      "emissive",    "emissiveIntensity", "roughness",
      "metalness"};
  zx_value props = u_get(obj, "props");
  for (size_t i = 0; i < u_count(keys); i++) {
    zx_value key = zxv_string(keys[i]);
    if (u_is_undefined(zxv_get(obj, key))) {
      continue;
    }
    /* Scene traversal enumerates element data slots and calls bound values
     * on each frame. Accessor properties are not element slots. */
    zxv_set(props, key, zxv_bind(surface_value, zxv_list(obj, key)));
  }
}

static void apply_values(zx_value self, zx_value options, int copying) {
  if (!u_is_object(options)) {
    return;
  }
  if (copying) {
    size_t count = zxv_truth(u_get(self, "isMeshPhysicalMaterial"))
                       ? u_count(program_features)
                       : 1;
    for (size_t i = 0; i < count; i++) {
      u_set(self, program_features[i], u_get(options, program_features[i]));
    }
    if (zxv_truth(u_get(self, "isShaderMaterial"))) {
      u_attr(self, "alphaTest", u_get(self, "alphaTest"));
    }
  }
  zx_value keys = zxv_keys(options);
  for (size_t i = 0; i < u_length(keys); i++) {
    zx_value key = u_at(keys, i), val = zxv_get(options, key),
             current = zxv_get(self, key);
    if (copying &&
        (u_is(key, "uuid") || u_is(key, "id") || u_is(key, "version") ||
         u_is(key, "allowOverride") || u_is(key, "uniformsNeedUpdate") ||
         u_is(key, "defaultAttributeValues") || u_is(key, "index0AttributeName") ||
         (u_is(key, "linewidth") && zxv_truth(u_get(self, "isShaderMaterial"))))) {
      continue;
    }
    if ((!copying && u_is_undefined(current)) ||
        (u_is_function(val) && !(u_is(key, "map") && mesh_element(self))) ||
        u_is_undefined(val) || u_is(key, "_listeners") || u_is(key, "children") ||
        u_is(key, "tag") || u_is(key, "props") || u_is(key, "type")) {
      continue;
    }
    if (u_is_object(current) && zxv_truth(u_get(current, "isColor"))) {
      zxv_call1(u_get(current, "set"), val);
      continue;
    }
    if (copying) {
      if (u_is(key, "envMapRotation") ||
          (u_is(key, "normalScale") && mesh_element(self))) {
        zxv_method1(current, "copy", val);
        continue;
      }
      if (u_is(key, "defines") && zxv_truth(u_get(self, "isMeshStandardMaterial")) &&
          mesh_element(self)) {
        u_set(self, "defines", zxv_record("STANDARD", zxv_string("")));
        continue;
      }
      if (u_is(key, "uniforms")) {
        val = copy_uniforms(zxv_boolean(0), zxv_list(val));
      } else if (u_is(key, "userData")) {
        val = u_get(zxv_json_parse_safe(zxv_json_stringify(val)), "value");
      } else if (u_is(key, "extensions") || u_is(key, "defines")) {
        zx_value fields = zxv_keys(val), copy = zxv_object();
        for (size_t j = 0; j < u_length(fields); j++) {
          zx_value field = u_at(fields, j);
          zxv_set(copy, field, zxv_get(val, field));
        }
        val = copy;
      } else if ((u_is(key, "clippingPlanes") || u_is(key, "uniformsGroups")) &&
                 zxv_is_array(val)) {
        zx_value copy = zxv_array();
        for (size_t j = 0; j < u_length(val); j++) {
          u_push(copy, clone_value(u_at(val, j)));
        }
        val = copy;
      } else if (zxv_is_array(val)) {
        val = zxv_method0(val, "slice");
      } else if (u_is_object(val) && !zxv_truth(u_get(val, "isTexture"))) {
        val = clone_value(val);
      }
    }
    zxv_set(self, key, val);
    if (zxv_truth(u_get(self, "isShaderMaterial"))) {
      const char *rendered[] = {"vertexShader", "fragmentShader", "uniforms",
                                "transparent",  "opacity",        "depthTest",
                                "depthWrite",   "side",           "blending",
                                "toneMapped",   "vertexColors",   "fog",
                                "alphaTest"};
      for (size_t j = 0; j < u_count(rendered); j++) {
        if (u_is(key, rendered[j])) {
          zxv_set(u_get(self, "props"), key, val);
        }
      }
    }
  }
}

static zx_value material_action(zx_value captured, zx_value args) {
  zx_value obj = u_at(captured, 0), context = u_at(captured, 1);
  int op = u_int(captured, 2);
  if (op == MAT_DISPOSE) {
    zxv_call1(u_get(obj, "dispatchEvent"), zxv_record("type", zxv_string("dispose")));
    return zxv_undefined();
  }
  if (op == MAT_CLONE) {
    zx_value copy = make_material(context, zxv_array());
    apply_values(copy, obj, 1);
    return copy;
  }
  apply_values(obj, u_at(args, 0), op == MAT_COPY);
  return op == MAT_COPY ? obj : zxv_undefined();
}

static zx_value make_material(zx_value context, zx_value args) {
  int kind = u_int(context, 1);
  zx_value manager = u_at(context, 0), type = zxv_string(material_type(kind));
  zx_value obj = kind >= SHADER
                     ? u_element(zxv_string(kind == SHADER ? "shaderMaterial"
                                                           : "rawShaderMaterial"),
                                 zxv_object(), zxv_array())
                     : zxv_object();
  int surface = kind >= BASIC && kind <= STANDARD;
  zx_value elements = u_get(u_at(context, 2), "elements");
  if (surface) {
    obj = zxv_call1(zxv_get(elements, type), zxv_object());
    u_set(obj, "envMapRotation", zxv_call0(u_get(elements, "Euler")));
  }
  if (kind == PHONG || kind == PHYSICAL) {
    u_set(obj, "envMapRotation", zxv_call0(u_get(elements, "Euler")));
  }
  attach_events(obj);
  u_set(obj, "customProgramCacheKey", zxv_bind(program_key, obj));
  u_set(obj, "onBeforeCompile", zxv_bind(material_hook, obj));
  u_set(obj, "onBeforeRender", zxv_bind(material_hook, obj));
  u_set(obj, "toJSON", zxv_bind(material_json, obj));
  u_set(obj, "type", type);
  u_set(obj, "name", zxv_string(""));
  u_set(obj, "isMaterial", zxv_boolean(1));
  zxv_set(obj, zxv_concat(zxv_string("is"), type), zxv_boolean(1));
  u_set(obj, "visible", zxv_boolean(1));
  u_number(obj, "opacity", 1);
  u_number(obj, "side", 0);
  u_number(obj, "blending", 1);
  u_set(obj, "transparent", zxv_boolean(kind == SPRITE_MAT || kind == SHADOW));
  u_set(obj, "depthTest", zxv_boolean(1));
  u_set(obj, "depthWrite", zxv_boolean(1));
  u_set(obj, "toneMapped", zxv_boolean(1));
  u_set(obj, "vertexColors", zxv_boolean(0));
  material_defaults(obj, manager, kind);
  material_maps(obj, kind);
  if (kind != MAT_BASE && kind != DEPTH && kind != DISTANCE && kind != NORMAL &&
      kind < SHADER) {
    u_set(obj, "color",
          color(manager, zxv_list(zxv_number(kind == SHADOW ? 0 : 0xffffff))));
    u_set(obj, "fog", zxv_boolean(1));
  }
  if (kind >= LAMBERT && kind <= TOON) {
    u_number(obj, "displacementScale", 1);
    u_number(obj, "displacementBias", 0);
    if (kind != DISTANCE) {
      u_set(obj, "wireframe", zxv_boolean(0));
      u_number(obj, "wireframeLinewidth", 1);
    }
    if (kind != DEPTH && kind != DISTANCE) {
      u_set(obj, "normalScale", vec2(1, 1));
      u_number(obj, "bumpScale", 1);
      u_set(obj, "flatShading", zxv_boolean(0));
    }
  }
  if ((kind >= LAMBERT && kind <= PHYSICAL) || kind == TOON) {
    u_set(obj, "emissive", color(manager, zxv_list(zxv_number(0))));
    u_number(obj, "emissiveIntensity", 1);
    u_number(obj, "aoMapIntensity", 1);
    u_number(obj, "lightMapIntensity", 1);
  }
  if (kind == PHONG) {
    u_number(obj, "shininess", 30);
    u_set(obj, "specular", color(manager, zxv_list(zxv_number(0x111111))));
  }
  if (kind == STANDARD) {
    u_set(obj, "defines", zxv_record("STANDARD", zxv_string("")));
    u_set(obj, "metalnessMap", zxv_null());
    u_set(obj, "roughnessMap", zxv_null());
  }
  if (kind == STANDARD || kind == PHYSICAL) {
    u_number(obj, "envMapIntensity", 1);
    u_set(obj, "isMeshStandardMaterial", zxv_boolean(1));
    u_number(obj, "roughness", 1);
    u_number(obj, "metalness", 0);
  }
  if (kind == PHYSICAL) {
    u_number(obj, "ior", 1.5);
    physical_defaults(obj, manager);
    u_number(obj, "clearcoatRoughness", 0);
    u_number(obj, "thickness", 0);
    u_number(obj, "specularIntensity", 1);
    u_set(obj, "clearcoatNormalScale", vec2(1, 1));
  }
  if (kind == DEPTH) {
    u_number(obj, "depthPacking", 3200);
  }
  if (kind == LINE_BASIC || kind == LINE_DASHED) {
    u_set(obj, "isLineBasicMaterial", zxv_boolean(1));
    u_number(obj, "linewidth", 1);
    u_set(obj, "linecap", zxv_string("round"));
    u_set(obj, "linejoin", zxv_string("round"));
    if (kind == LINE_DASHED) {
      u_number(obj, "scale", 1);
      u_number(obj, "dashSize", 3);
      u_number(obj, "gapSize", 1);
    }
  }
  if (kind == POINTS_MAT || kind == SPRITE_MAT) {
    u_set(obj, "sizeAttenuation", zxv_boolean(1));
  }
  if (kind == POINTS_MAT) {
    u_number(obj, "size", 1);
  }
  if (kind == SPRITE_MAT) {
    u_number(obj, "rotation", 0);
  }
  if (kind >= SHADER) {
    u_set(obj, "isShaderMaterial", zxv_boolean(1));
    u_set(obj, "uniforms", zxv_object());
    u_set(obj, "uniformsGroups", zxv_array());
    u_number(obj, "linewidth", 1);
    u_number(obj, "wireframeLinewidth", 1);
    u_set(obj, "clipping", zxv_boolean(0));
    u_set(obj, "uniformsNeedUpdate", zxv_boolean(0));
    u_set(obj, "glslVersion", zxv_null());
    u_set(obj, "index0AttributeName", zxv_undefined());
    u_set(obj, "extensions",
          zxv_record("clipCullDistance", zxv_boolean(0), "multiDraw", zxv_boolean(0)));
    zx_value zero = zxv_number(0), one = zxv_number(1);
    u_set(obj, "defaultAttributeValues",
          zxv_record("color", zxv_list(one, one, one), "uv", zxv_list(zero, zero),
                     "uv1", zxv_list(zero, zero)));
    u_set(obj, "defines", zxv_object());
    u_set(obj, "fog", zxv_boolean(0));
    u_set(obj, "lights", zxv_boolean(0));
    u_set(obj, "wireframe", zxv_boolean(0));
    u_set(obj, "vertexShader",
          zxv_string("void main(){ gl_Position = projectionMatrix * modelViewMatrix * "
                     "vec4(position, 1.0); }"));
    u_set(obj, "fragmentShader",
          zxv_string("void main(){ gl_FragColor = vec4(1.0, 0.0, 0.0, 1.0); }"));
    u_attr(obj, "vertexShader", u_get(obj, "vertexShader"));
    u_attr(obj, "fragmentShader", u_get(obj, "fragmentShader"));
    u_attr(obj, "uniforms", u_get(obj, "uniforms"));
  }
  const char *methods[] = {"setValues", "copy", "clone", "dispose"};
  for (int i = 0; i <= MAT_DISPOSE; i++) {
    u_set(obj, methods[i],
          zxv_bind(material_action, zxv_list(obj, context, zxv_number(i))));
  }
  apply_values(obj, u_at(args, 0), 0);
  if (surface) {
    render_surface(obj);
  }
  return obj;
}

static zx_value make_fog(zx_value captured, zx_value args);

static zx_value fog_copy(zx_value captured, zx_value args) {
  (void)args;
  zx_value obj = u_at(captured, 0), context = u_at(captured, 1);
  return make_fog(context, zxv_list(u_get(obj, "color"),
                                    u_get(obj, u_int(context, 1) ? "density" : "near"),
                                    u_get(obj, "far")));
}

static zx_value fog_json(zx_value obj, zx_value args) {
  (void)args;
  zx_value rgb = zxv_method0(u_get(obj, "color"), "getHex");
  if (zxv_truth(u_get(obj, "isFogExp2"))) {
    return zxv_record("type", zxv_string("FogExp2"), "name", u_get(obj, "name"),
                      "color", rgb, "density", u_get(obj, "density"));
  }
  return zxv_record("type", zxv_string("Fog"), "name", u_get(obj, "name"), "color", rgb,
                    "near", u_get(obj, "near"), "far", u_get(obj, "far"));
}

static zx_value fog_args(zx_value obj, zx_value args) {
  (void)args;
  zx_value rgb = zxv_call0(u_get(u_get(obj, "color"), "getHexString"));
  return zxv_list(zxv_concat(zxv_string("#"), rgb), u_get(obj, "near"),
                  u_get(obj, "far"));
}

static zx_value make_fog(zx_value captured, zx_value args) {
  int exponential = u_int(captured, 1);
  zx_value obj = exponential ? zxv_object()
                             : u_element(zxv_string("fog"), zxv_object(), zxv_array());
  u_set(obj, "name", zxv_string(""));
  u_set(obj, "color", color(u_at(captured, 0), zxv_list(u_at(args, 0))));
  u_set(obj, "clone", zxv_bind(fog_copy, zxv_list(obj, captured)));
  u_set(obj, "toJSON", zxv_bind(fog_json, obj));
  if (exponential) {
    u_set(obj, "isFogExp2", zxv_boolean(1));
    u_set(obj, "density", three_option(u_at(args, 1), .00025));
  } else {
    u_set(obj, "isFog", zxv_boolean(1));
    u_set(obj, "near", three_option(u_at(args, 1), 1));
    u_set(obj, "far", three_option(u_at(args, 2), 1000));
    u_attr(obj, "attach", zxv_string("fog"));
    u_attr(obj, "args", zxv_bind(fog_args, obj));
  }
  return obj;
}

zx_value three_materials(void) {
  zx_value manager = color_manager();
  zx_value api = zxv_record(
      "ColorManagement", manager, "Color", zxv_bind(color, manager), "Fog",
      u_bind(make_fog, manager, 0, 0), "FogExp2", u_bind(make_fog, manager, 1, 0));
  u_set(u_get(api, "Color"), "NAMES", u_get(manager, "names"));
  register_uniforms(api, manager);
  for (int i = 0; i <= RAW_SHADER; i++) {
    u_set(api, material_type(i),
          zxv_bind(make_material, zxv_list(manager, zxv_number(i), api)));
  }
  return api;
}
