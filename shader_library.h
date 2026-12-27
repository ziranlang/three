/* Built-in program definitions and defaults from Three.js r180
 * UniformsLib.js and ShaderLib.js (MIT, see THREE-LICENSE). */
#ifndef THREE_SHADER_LIBRARY_H
#define THREE_SHADER_LIBRARY_H
#include "shader_chunks.h"
#include "vectors.h"

static void shader_slot(zx_value slots, const char *name, zx_value value) {
  u_set(slots, name, zxv_record("value", value));
}

static void light_array(zx_value slots, const char *name, zx_value fields) {
  u_set(slots, name, zxv_record("value", zxv_array(), "properties", fields));
}

static zx_value shader_groups(zx_value manager) {
  zx_value lib = zxv_object(), group;

  group = zxv_object();
  shader_slot(group, "diffuse", color(manager, zxv_array()));
  shader_slot(group, "opacity", zxv_number(1.0));
  shader_slot(group, "map", zxv_null());
  shader_slot(group, "mapTransform", matrix(3, zxv_array()));
  shader_slot(group, "alphaMap", zxv_null());
  shader_slot(group, "alphaMapTransform", matrix(3, zxv_array()));
  shader_slot(group, "alphaTest", zxv_number(0));
  u_set(lib, "common", group);

  group = zxv_object();
  shader_slot(group, "specularMap", zxv_null());
  shader_slot(group, "specularMapTransform", matrix(3, zxv_array()));
  u_set(lib, "specularmap", group);

  group = zxv_object();
  shader_slot(group, "envMap", zxv_null());
  shader_slot(group, "envMapRotation", matrix(3, zxv_array()));
  shader_slot(group, "flipEnvMap", zxv_number(-1));
  shader_slot(group, "reflectivity", zxv_number(1.0));
  shader_slot(group, "ior", zxv_number(1.5));
  shader_slot(group, "refractionRatio", zxv_number(0.98));
  u_set(lib, "envmap", group);

  group = zxv_object();
  shader_slot(group, "aoMap", zxv_null());
  shader_slot(group, "aoMapIntensity", zxv_number(1));
  shader_slot(group, "aoMapTransform", matrix(3, zxv_array()));
  u_set(lib, "aomap", group);

  group = zxv_object();
  shader_slot(group, "lightMap", zxv_null());
  shader_slot(group, "lightMapIntensity", zxv_number(1));
  shader_slot(group, "lightMapTransform", matrix(3, zxv_array()));
  u_set(lib, "lightmap", group);

  group = zxv_object();
  shader_slot(group, "bumpMap", zxv_null());
  shader_slot(group, "bumpMapTransform", matrix(3, zxv_array()));
  shader_slot(group, "bumpScale", zxv_number(1));
  u_set(lib, "bumpmap", group);

  group = zxv_object();
  shader_slot(group, "normalMap", zxv_null());
  shader_slot(group, "normalMapTransform", matrix(3, zxv_array()));
  shader_slot(group, "normalScale", vec2(1, 1));
  u_set(lib, "normalmap", group);

  group = zxv_object();
  shader_slot(group, "displacementMap", zxv_null());
  shader_slot(group, "displacementMapTransform", matrix(3, zxv_array()));
  shader_slot(group, "displacementScale", zxv_number(1));
  shader_slot(group, "displacementBias", zxv_number(0));
  u_set(lib, "displacementmap", group);

  group = zxv_object();
  shader_slot(group, "emissiveMap", zxv_null());
  shader_slot(group, "emissiveMapTransform", matrix(3, zxv_array()));
  u_set(lib, "emissivemap", group);

  group = zxv_object();
  shader_slot(group, "metalnessMap", zxv_null());
  shader_slot(group, "metalnessMapTransform", matrix(3, zxv_array()));
  u_set(lib, "metalnessmap", group);

  group = zxv_object();
  shader_slot(group, "roughnessMap", zxv_null());
  shader_slot(group, "roughnessMapTransform", matrix(3, zxv_array()));
  u_set(lib, "roughnessmap", group);

  group = zxv_object();
  shader_slot(group, "gradientMap", zxv_null());
  u_set(lib, "gradientmap", group);

  group = zxv_object();
  shader_slot(group, "fogDensity", zxv_number(0.00025));
  shader_slot(group, "fogNear", zxv_number(1));
  shader_slot(group, "fogFar", zxv_number(2000));
  shader_slot(group, "fogColor", color(manager, zxv_array()));
  u_set(lib, "fog", group);

  group = zxv_object();
  shader_slot(group, "ambientLightColor", zxv_array());
  shader_slot(group, "lightProbe", zxv_array());
  light_array(group, "directionalLights",
              zxv_record("direction", zxv_object(), "color", zxv_object()));
  light_array(group, "directionalLightShadows",
              zxv_record("shadowIntensity", zxv_number(1), "shadowBias", zxv_object(),
                         "shadowNormalBias", zxv_object(), "shadowRadius", zxv_object(),
                         "shadowMapSize", zxv_object()));
  shader_slot(group, "directionalShadowMap", zxv_array());
  shader_slot(group, "directionalShadowMatrix", zxv_array());
  light_array(group, "spotLights",
              zxv_record("color", zxv_object(), "position", zxv_object(), "direction",
                         zxv_object(), "distance", zxv_object(), "coneCos",
                         zxv_object(), "penumbraCos", zxv_object(), "decay",
                         zxv_object()));
  light_array(group, "spotLightShadows",
              zxv_record("shadowIntensity", zxv_number(1), "shadowBias", zxv_object(),
                         "shadowNormalBias", zxv_object(), "shadowRadius", zxv_object(),
                         "shadowMapSize", zxv_object()));
  shader_slot(group, "spotLightMap", zxv_array());
  shader_slot(group, "spotShadowMap", zxv_array());
  shader_slot(group, "spotLightMatrix", zxv_array());
  light_array(group, "pointLights",
              zxv_record("color", zxv_object(), "position", zxv_object(), "decay",
                         zxv_object(), "distance", zxv_object()));
  light_array(group, "pointLightShadows",
              zxv_record("shadowIntensity", zxv_number(1), "shadowBias", zxv_object(),
                         "shadowNormalBias", zxv_object(), "shadowRadius", zxv_object(),
                         "shadowMapSize", zxv_object(), "shadowCameraNear",
                         zxv_object(), "shadowCameraFar", zxv_object()));
  shader_slot(group, "pointShadowMap", zxv_array());
  shader_slot(group, "pointShadowMatrix", zxv_array());
  light_array(group, "hemisphereLights",
              zxv_record("direction", zxv_object(), "skyColor", zxv_object(),
                         "groundColor", zxv_object()));
  light_array(group, "rectAreaLights",
              zxv_record("color", zxv_object(), "position", zxv_object(), "width",
                         zxv_object(), "height", zxv_object()));
  shader_slot(group, "ltc_1", zxv_null());
  shader_slot(group, "ltc_2", zxv_null());
  u_set(lib, "lights", group);

  group = zxv_object();
  shader_slot(group, "diffuse", color(manager, zxv_array()));
  shader_slot(group, "opacity", zxv_number(1.0));
  shader_slot(group, "size", zxv_number(1.0));
  shader_slot(group, "scale", zxv_number(1.0));
  shader_slot(group, "map", zxv_null());
  shader_slot(group, "alphaMap", zxv_null());
  shader_slot(group, "alphaMapTransform", matrix(3, zxv_array()));
  shader_slot(group, "alphaTest", zxv_number(0));
  shader_slot(group, "uvTransform", matrix(3, zxv_array()));
  u_set(lib, "points", group);

  group = zxv_object();
  shader_slot(group, "diffuse", color(manager, zxv_array()));
  shader_slot(group, "opacity", zxv_number(1.0));
  shader_slot(group, "center", vec2(0.5, 0.5));
  shader_slot(group, "rotation", zxv_number(0.0));
  shader_slot(group, "map", zxv_null());
  shader_slot(group, "mapTransform", matrix(3, zxv_array()));
  shader_slot(group, "alphaMap", zxv_null());
  shader_slot(group, "alphaMapTransform", matrix(3, zxv_array()));
  shader_slot(group, "alphaTest", zxv_number(0));
  u_set(lib, "sprite", group);
  return lib;
}

/* Every shader owns its mutable parameters. Use the same cloning rules as
 * UniformsUtils.merge, including the separate light arrays. */
static zx_value shader_merge(zx_value groups) {
  return copy_uniforms(zxv_boolean(1), zxv_list(groups));
}

static void shader_program(zx_value programs, const char *name, zx_value slots,
                           zx_value vertex, zx_value fragment) {
  u_set(programs, name,
        zxv_record("uniforms", slots, "vertexShader", vertex, "fragmentShader",
                   fragment));
}

static void register_shaders(zx_value api, zx_value manager) {
  zx_value lib = shader_groups(manager), programs = zxv_object(),
           chunks = shader_chunks(), group;

  group = shader_merge(zxv_list(u_get(lib, "common"), u_get(lib, "specularmap"),
                                u_get(lib, "envmap"), u_get(lib, "aomap"),
                                u_get(lib, "lightmap"), u_get(lib, "fog")));
  shader_program(programs, "basic", group, u_get(chunks, "meshbasic_vert"),
                 u_get(chunks, "meshbasic_frag"));

  group = shader_merge(
      zxv_list(u_get(lib, "common"), u_get(lib, "specularmap"), u_get(lib, "envmap"),
               u_get(lib, "aomap"), u_get(lib, "lightmap"), u_get(lib, "emissivemap"),
               u_get(lib, "bumpmap"), u_get(lib, "normalmap"),
               u_get(lib, "displacementmap"), u_get(lib, "fog"), u_get(lib, "lights")));
  shader_slot(group, "emissive", color(manager, zxv_list(zxv_number(0x000000))));
  shader_program(programs, "lambert", group, u_get(chunks, "meshlambert_vert"),
                 u_get(chunks, "meshlambert_frag"));

  group = shader_merge(
      zxv_list(u_get(lib, "common"), u_get(lib, "specularmap"), u_get(lib, "envmap"),
               u_get(lib, "aomap"), u_get(lib, "lightmap"), u_get(lib, "emissivemap"),
               u_get(lib, "bumpmap"), u_get(lib, "normalmap"),
               u_get(lib, "displacementmap"), u_get(lib, "fog"), u_get(lib, "lights")));
  shader_slot(group, "emissive", color(manager, zxv_list(zxv_number(0x000000))));
  shader_slot(group, "specular", color(manager, zxv_list(zxv_number(0x111111))));
  shader_slot(group, "shininess", zxv_number(30));
  shader_program(programs, "phong", group, u_get(chunks, "meshphong_vert"),
                 u_get(chunks, "meshphong_frag"));

  group = shader_merge(zxv_list(u_get(lib, "common"), u_get(lib, "envmap"),
                                u_get(lib, "aomap"), u_get(lib, "lightmap"),
                                u_get(lib, "emissivemap"), u_get(lib, "bumpmap"),
                                u_get(lib, "normalmap"), u_get(lib, "displacementmap"),
                                u_get(lib, "roughnessmap"), u_get(lib, "metalnessmap"),
                                u_get(lib, "fog"), u_get(lib, "lights")));
  shader_slot(group, "emissive", color(manager, zxv_list(zxv_number(0x000000))));
  shader_slot(group, "roughness", zxv_number(1.0));
  shader_slot(group, "metalness", zxv_number(0.0));
  shader_slot(group, "envMapIntensity", zxv_number(1));
  shader_program(programs, "standard", group, u_get(chunks, "meshphysical_vert"),
                 u_get(chunks, "meshphysical_frag"));

  group = shader_merge(
      zxv_list(u_get(lib, "common"), u_get(lib, "aomap"), u_get(lib, "lightmap"),
               u_get(lib, "emissivemap"), u_get(lib, "bumpmap"),
               u_get(lib, "normalmap"), u_get(lib, "displacementmap"),
               u_get(lib, "gradientmap"), u_get(lib, "fog"), u_get(lib, "lights")));
  shader_slot(group, "emissive", color(manager, zxv_list(zxv_number(0x000000))));
  shader_program(programs, "toon", group, u_get(chunks, "meshtoon_vert"),
                 u_get(chunks, "meshtoon_frag"));

  group = shader_merge(zxv_list(u_get(lib, "common"), u_get(lib, "bumpmap"),
                                u_get(lib, "normalmap"), u_get(lib, "displacementmap"),
                                u_get(lib, "fog")));
  shader_slot(group, "matcap", zxv_null());
  shader_program(programs, "matcap", group, u_get(chunks, "meshmatcap_vert"),
                 u_get(chunks, "meshmatcap_frag"));

  group = shader_merge(zxv_list(u_get(lib, "points"), u_get(lib, "fog")));
  shader_program(programs, "points", group, u_get(chunks, "points_vert"),
                 u_get(chunks, "points_frag"));

  group = shader_merge(zxv_list(u_get(lib, "common"), u_get(lib, "fog")));
  shader_slot(group, "scale", zxv_number(1));
  shader_slot(group, "dashSize", zxv_number(1));
  shader_slot(group, "totalSize", zxv_number(2));
  shader_program(programs, "dashed", group, u_get(chunks, "linedashed_vert"),
                 u_get(chunks, "linedashed_frag"));

  group = shader_merge(zxv_list(u_get(lib, "common"), u_get(lib, "displacementmap")));
  shader_program(programs, "depth", group, u_get(chunks, "depth_vert"),
                 u_get(chunks, "depth_frag"));

  group =
      shader_merge(zxv_list(u_get(lib, "common"), u_get(lib, "bumpmap"),
                            u_get(lib, "normalmap"), u_get(lib, "displacementmap")));
  shader_slot(group, "opacity", zxv_number(1.0));
  shader_program(programs, "normal", group, u_get(chunks, "meshnormal_vert"),
                 u_get(chunks, "meshnormal_frag"));

  group = shader_merge(zxv_list(u_get(lib, "sprite"), u_get(lib, "fog")));
  shader_program(programs, "sprite", group, u_get(chunks, "sprite_vert"),
                 u_get(chunks, "sprite_frag"));

  group = zxv_object();
  shader_slot(group, "uvTransform", matrix(3, zxv_array()));
  shader_slot(group, "t2D", zxv_null());
  shader_slot(group, "backgroundIntensity", zxv_number(1));
  shader_program(programs, "background", group, u_get(chunks, "background_vert"),
                 u_get(chunks, "background_frag"));

  group = zxv_object();
  shader_slot(group, "envMap", zxv_null());
  shader_slot(group, "flipEnvMap", zxv_number(-1));
  shader_slot(group, "backgroundBlurriness", zxv_number(0));
  shader_slot(group, "backgroundIntensity", zxv_number(1));
  shader_slot(group, "backgroundRotation", matrix(3, zxv_array()));
  shader_program(programs, "backgroundCube", group,
                 u_get(chunks, "backgroundCube_vert"),
                 u_get(chunks, "backgroundCube_frag"));

  group = zxv_object();
  shader_slot(group, "tCube", zxv_null());
  shader_slot(group, "tFlip", zxv_number(-1));
  shader_slot(group, "opacity", zxv_number(1.0));
  shader_program(programs, "cube", group, u_get(chunks, "cube_vert"),
                 u_get(chunks, "cube_frag"));

  group = zxv_object();
  shader_slot(group, "tEquirect", zxv_null());
  shader_program(programs, "equirect", group, u_get(chunks, "equirect_vert"),
                 u_get(chunks, "equirect_frag"));

  group = shader_merge(zxv_list(u_get(lib, "common"), u_get(lib, "displacementmap")));
  shader_slot(group, "referencePosition", vec3(0, 0, 0));
  shader_slot(group, "nearDistance", zxv_number(1));
  shader_slot(group, "farDistance", zxv_number(1000));
  shader_program(programs, "distanceRGBA", group, u_get(chunks, "distanceRGBA_vert"),
                 u_get(chunks, "distanceRGBA_frag"));

  group = shader_merge(zxv_list(u_get(lib, "lights"), u_get(lib, "fog")));
  shader_slot(group, "color", color(manager, zxv_list(zxv_number(0x00000))));
  shader_slot(group, "opacity", zxv_number(1.0));
  shader_program(programs, "shadow", group, u_get(chunks, "shadow_vert"),
                 u_get(chunks, "shadow_frag"));

  group = shader_merge(zxv_list(u_get(u_get(programs, "standard"), "uniforms")));
  shader_slot(group, "clearcoat", zxv_number(0));
  shader_slot(group, "clearcoatMap", zxv_null());
  shader_slot(group, "clearcoatMapTransform", matrix(3, zxv_array()));
  shader_slot(group, "clearcoatNormalMap", zxv_null());
  shader_slot(group, "clearcoatNormalMapTransform", matrix(3, zxv_array()));
  shader_slot(group, "clearcoatNormalScale", vec2(1, 1));
  shader_slot(group, "clearcoatRoughness", zxv_number(0));
  shader_slot(group, "clearcoatRoughnessMap", zxv_null());
  shader_slot(group, "clearcoatRoughnessMapTransform", matrix(3, zxv_array()));
  shader_slot(group, "dispersion", zxv_number(0));
  shader_slot(group, "iridescence", zxv_number(0));
  shader_slot(group, "iridescenceMap", zxv_null());
  shader_slot(group, "iridescenceMapTransform", matrix(3, zxv_array()));
  shader_slot(group, "iridescenceIOR", zxv_number(1.3));
  shader_slot(group, "iridescenceThicknessMinimum", zxv_number(100));
  shader_slot(group, "iridescenceThicknessMaximum", zxv_number(400));
  shader_slot(group, "iridescenceThicknessMap", zxv_null());
  shader_slot(group, "iridescenceThicknessMapTransform", matrix(3, zxv_array()));
  shader_slot(group, "sheen", zxv_number(0));
  shader_slot(group, "sheenColor", color(manager, zxv_list(zxv_number(0x000000))));
  shader_slot(group, "sheenColorMap", zxv_null());
  shader_slot(group, "sheenColorMapTransform", matrix(3, zxv_array()));
  shader_slot(group, "sheenRoughness", zxv_number(1));
  shader_slot(group, "sheenRoughnessMap", zxv_null());
  shader_slot(group, "sheenRoughnessMapTransform", matrix(3, zxv_array()));
  shader_slot(group, "transmission", zxv_number(0));
  shader_slot(group, "transmissionMap", zxv_null());
  shader_slot(group, "transmissionMapTransform", matrix(3, zxv_array()));
  shader_slot(group, "transmissionSamplerSize", vec2(0, 0));
  shader_slot(group, "transmissionSamplerMap", zxv_null());
  shader_slot(group, "thickness", zxv_number(0));
  shader_slot(group, "thicknessMap", zxv_null());
  shader_slot(group, "thicknessMapTransform", matrix(3, zxv_array()));
  shader_slot(group, "attenuationDistance", zxv_number(0));
  shader_slot(group, "attenuationColor",
              color(manager, zxv_list(zxv_number(0x000000))));
  shader_slot(group, "specularColor", color(manager, zxv_array()));
  shader_slot(group, "specularColorMap", zxv_null());
  shader_slot(group, "specularColorMapTransform", matrix(3, zxv_array()));
  shader_slot(group, "specularIntensity", zxv_number(1));
  shader_slot(group, "specularIntensityMap", zxv_null());
  shader_slot(group, "specularIntensityMapTransform", matrix(3, zxv_array()));
  shader_slot(group, "anisotropyVector", vec2(0, 0));
  shader_slot(group, "anisotropyMap", zxv_null());
  shader_slot(group, "anisotropyMapTransform", matrix(3, zxv_array()));
  shader_program(programs, "physical", group, u_get(chunks, "meshphysical_vert"),
                 u_get(chunks, "meshphysical_frag"));

  u_set(api, "UniformsLib", lib);
  u_set(api, "ShaderChunk", chunks);
  u_set(api, "ShaderLib", programs);
}
#endif
