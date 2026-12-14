#include "uniforms.h"
#include "vectors.h"

enum {
  MAT_BASE,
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
  const char *names[] = {
      "Material",           "MeshPhongMaterial",    "MeshPhysicalMaterial",
      "MeshDepthMaterial",  "MeshDistanceMaterial", "MeshMatcapMaterial",
      "MeshNormalMaterial", "MeshToonMaterial",     "LineBasicMaterial",
      "LineDashedMaterial", "PointsMaterial",       "ShadowMaterial",
      "SpriteMaterial",     "ShaderMaterial",       "RawShaderMaterial"};
  return names[kind];
}

static zx_value make_material(zx_value context, zx_value args);

/* Only actual ShaderMaterial providers have a render tag. The other material
 * classes store and copy their own parameters without selecting a different
 * shading model when a renderer lacks that material. */
static void apply_values(zx_value self, zx_value options, int copying) {
  if (!u_is_object(options)) {
    return;
  }
  zx_value keys = zxv_keys(options);
  for (size_t i = 0; i < u_length(keys); i++) {
    zx_value key = u_at(keys, i), val = zxv_get(options, key),
             current = zxv_get(self, key);
    if (u_is_function(val) || u_is_undefined(val) || u_is(key, "_listeners") ||
        u_is(key, "children") || u_is(key, "tag") || u_is(key, "props") ||
        u_is(key, "type")) {
      continue;
    }
    if (u_is_object(current) && zxv_truth(u_get(current, "isColor"))) {
      zxv_call1(u_get(current, "set"), val);
      continue;
    }
    if (copying) {
      if (u_is(key, "uniforms")) {
        val = copy_uniforms(zxv_boolean(0), zxv_list(val));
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
  attach_events(obj);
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
  u_number(obj, "alphaTest", 0);
  if (kind != MAT_BASE && kind != DEPTH && kind != DISTANCE && kind != NORMAL &&
      kind < SHADER) {
    u_set(obj, "color",
          color(manager, zxv_list(zxv_number(kind == SHADOW ? 0 : 0xffffff))));
    u_set(obj, "fog", zxv_boolean(1));
  }
  if (kind >= PHONG && kind <= TOON) {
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
  if (kind == PHONG || kind == TOON || kind == PHYSICAL) {
    u_set(obj, "emissive", color(manager, zxv_list(zxv_number(0))));
    u_number(obj, "emissiveIntensity", 1);
    u_number(obj, "aoMapIntensity", 1);
    u_number(obj, "lightMapIntensity", 1);
  }
  if (kind == PHONG) {
    u_number(obj, "shininess", 30);
    u_set(obj, "specular", color(manager, zxv_list(zxv_number(0x111111))));
  }
  if (kind == PHYSICAL) {
    u_set(obj, "isMeshStandardMaterial", zxv_boolean(1));
    u_number(obj, "roughness", 1);
    u_number(obj, "metalness", 0);
    u_number(obj, "ior", 1.5);
    u_number(obj, "clearcoat", 0);
    u_number(obj, "clearcoatRoughness", 0);
    u_number(obj, "transmission", 0);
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
    u_set(obj, "map", zxv_null());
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
  register_uniforms(api, manager);
  for (int i = 0; i <= RAW_SHADER; i++) {
    u_set(api, material_type(i), u_bind(make_material, manager, i, 0));
  }
  return api;
}
