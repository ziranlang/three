#include "renderer.h"
#include "model.h"

#include <GLES3/gl3.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define MAX_LIGHTS 16
#define CACHE_FRAMES 120
/* Linking takes longer than a frame, a linked program a few kilobytes. */
#define KEPT_SHADERS 64
#define STRIP_BYTES (512 * 1024)

/* ZIRAN_THREE_TIMING=1 prints what a draw still had to build: shader
 * preparation, texture uploads and the decode work feeding them. One line per
 * draw that did new work, then the counters reset. */
static uint64_t timing_now(void) {
  struct timespec time;
  if (clock_gettime(CLOCK_MONOTONIC, &time)) {
    return 0;
  }
  return (uint64_t)time.tv_sec * UINT64_C(1000000000) + (uint64_t)time.tv_nsec;
}

static int three_timing(void) {
  static int timing = -1;
  if (timing < 0) {
    const char *value = getenv("ZIRAN_THREE_TIMING");
    timing = value && !strcmp(value, "1");
  }
  return timing;
}

enum {
  AttributePosition,
  AttributeNormal,
  AttributeUv,
  AttributeColor,
  AttributeSkinJoints,
  AttributeSkinWeights,
  AttributeLineDistance,
  AttributeBlinkPosition,
  AttributeBlinkNormal,
  GeometryBufferCount,
};

typedef struct GeometryBuffer {
  uint64_t key;
  GLuint array, buffers[GeometryBufferCount + 1];
  int skin_resource, blink_resource;
  GLsizei count;
  GLenum index_type;
  int has_normal, has_uv, has_color;
  unsigned last_used;
  struct GeometryBuffer *next;
} GeometryBuffer;

typedef struct SkinPalette {
  int resource;
  float revision;
  GLuint texture;
  unsigned last_used;
  struct SkinPalette *next;
} SkinPalette;

typedef struct Texture {
  const unsigned char *bytes;
  const void *picture; /* held until nobody else wants it */
  int resource, srgb;
  GLuint name;
  unsigned char *pixels; /* until the texture is complete */
  int width, height, rows;
  unsigned last_used;
  struct Texture *next;
} Texture;

typedef struct {
  GLint model, view, projection, model_view, normal, camera, orthographic, viewport;
} MatrixUniforms;

typedef struct {
  char name[64];
  GLint location;
  GLenum type;
} UniformBinding;

typedef struct ShaderProgram {
  UniformBinding bindings[32];
  size_t binding_count;
  uint64_t key;
  GLuint program;
  MatrixUniforms matrices;
  GLint tone_mapping, output_srgb;
  int scene_ready;
  unsigned last_used;
  struct ShaderProgram *next;
} ShaderProgram;

/* Effective values, not material pointers. A single material may be tinted,
 * faded or paired with different model primitives in the same scene. */
typedef struct {
  float opacity, emissive[3], roughness, metalness, alpha_test, blink, model_opacity;
  float point_size, point_scale, dash[3];
  int standard_material, model_alpha, vertex_colors, tone_mapped, point_map, use_fog;
} MaterialValues;

typedef struct {
  int side, clockwise, depth_test, depth_write, blending, transparent;
} DrawState;

typedef struct {
  GLuint program;
  MatrixUniforms matrices;
  int scene_ready;
  float world[16];
  MaterialValues values;
  int mapped;
  GLint diffuse, opacity, emissive, roughness, metalness, alpha_test;
  GLint has_map, map, vertex_colors, tone_mapped, output_srgb, use_fog, fog_color,
      fog_near, fog_far, view_direction;
  GLint ambient_light, light_count, light_kind, light_color, light_ground,
      light_position, light_direction, light_params;
  GLint skin_palette, model_alpha, model_opacity, blink, standard_material;
  GLint point_size, point_scale, point_map, dash;
} StandardProgram;

/* Rigid Lambert and standard materials share a lighting loop. glTF meshes
 * with a joint palette only need unlit and Lambert shading. */
enum {
  RigidBasic,
  RigidLit,
  RigidLitSolid,
  SkinnedBasic,
  SkinnedBasicMap,
  SkinnedLambert,
  StandardProgramCount
};

struct ThreeRenderer {
  ThreeImageDecoder decode;
  ThreePictures pictures;
  StandardProgram standard[StandardProgramCount];
  GLuint active_program, active_array;
  DrawState state;
  int state_valid;
  int coverage;
  GeometryBuffer *geometries;
  Texture *textures;
  ShaderProgram *shaders;
  unsigned frame;
  int viewport[4];
  SkinPalette *palettes;
  float (*joint_rows)[3][4];
  size_t joint_capacity;
  uint64_t shader_ns, upload_ns, decode_ns;
};

typedef struct {
  const Scene3dDraw *draw;
  float depth;
  size_t order;
  float fade_group;
} Item;

typedef struct {
  const AppImage *vertices, *palette, *map, *blink_vertices;
  const float *node_matrix, *color;
  float revision, alpha_cutoff, blink, fade_group;
  int unlit, alpha, vertex_colors;
} ModelMaterial;

static _Noreturn void fail(const char *message) {
  fprintf(stderr, "three: %s\n", message);
  exit(1);
}

static const char *const color_functions =
    "vec3 RRTAndODTFit(vec3 v) {\n"
    "  vec3 a = v * (v + 0.0245786) - 0.000090537;\n"
    "  vec3 b = v * (0.983729 * v + 0.4329510) + 0.238081;\n"
    "  return a / b;\n"
    "}\n"
    "vec3 ACESFilmicToneMapping(vec3 color) {\n"
    "  const mat3 inputMatrix = mat3(vec3(0.59719, 0.07600, 0.02840),\n"
    "                                vec3(0.35458, 0.90834, 0.13383),\n"
    "                                vec3(0.04823, 0.01566, 0.83777));\n"
    "  const mat3 outputMatrix = mat3(vec3(1.60475, -0.10208, -0.00327),\n"
    "                                 vec3(-0.53108, 1.10813, -0.07276),\n"
    "                                 vec3(-0.07367, -0.00605, 1.07602));\n"
    "  color *= 1.0 / 0.6;\n"
    "  color = inputMatrix * color;\n"
    "  color = RRTAndODTFit(color);\n"
    "  color = outputMatrix * color;\n"
    "  return clamp(color, 0.0, 1.0);\n"
    "}\n"
    "vec4 sRGBTransferOETF(vec4 value) {\n"
    "  return vec4(mix(pow(value.rgb, vec3(0.41666)) * 1.055 - vec3(0.055),\n"
    "                  value.rgb * 12.92,\n"
    "                  vec3(lessThanEqual(value.rgb, vec3(0.0031308)))), value.a);\n"
    "}\n";

static const char *const standard_vertex =
    "precision highp float;\n"
    "uniform mat4 modelMatrix;\n"
    "uniform mat4 viewMatrix;\n"
    "uniform mat4 projectionMatrix;\n"
    "uniform mat3 normalMatrix;\n"
    "in vec3 position;\n"
    "in vec3 normal;\n"
    "in vec2 uv;\n"
    "in vec3 color;\n"
    "#ifdef USE_SKINNING\n"
    "layout(location = 4) in highp uvec4 skinJoints;\n"
    "layout(location = 5) in vec4 skinWeights;\n"
    "uniform highp sampler2D skinPalette;\n"
    "#endif\n"
    "layout(location = 7) in vec3 blinkPosition;\n"
    "layout(location = 8) in vec3 blinkNormal;\n"
    "uniform float blink;\n"
    "layout(location = 6) in float lineDistance;\n"
    "out float vLineDistance;\n"
    "uniform float pointSize;\n"
    "uniform float pointScale;\n"
    "out vec3 vWorldPosition;\n"
    "out vec3 vNormal;\n"
    "out vec2 vUv;\n"
    "out vec3 vColor;\n"
    "out float vFogDepth;\n"
    "#ifdef USE_SKINNING\n"
    "mat3x4 jointRows(uint joint) {\n"
    "  int row = int(joint);\n"
    "  return mat3x4(texelFetch(skinPalette, ivec2(0, row), 0),\n"
    "                texelFetch(skinPalette, ivec2(1, row), 0),\n"
    "                texelFetch(skinPalette, ivec2(2, row), 0));\n"
    "}\n"
    "#endif\n"
    "void main() {\n"
    "  vec4 local = vec4(position, 1.0);\n"
    "  vec3 localNormal = normal;\n"
    "  if (blink > 0.0) {\n"
    "    local.xyz += blink * blinkPosition;\n"
    "    localNormal += blink * blinkNormal;\n"
    "  }\n"
    "#ifdef USE_SKINNING\n"
    /* Keep influence order. A zero in one slot does not end the list. */
    "  mat3x4 skin = jointRows(skinJoints.x) * skinWeights.x;\n"
    "  if (skinWeights.y != 0.0) skin += jointRows(skinJoints.y) * skinWeights.y;\n"
    "  if (skinWeights.z != 0.0) skin += jointRows(skinJoints.z) * skinWeights.z;\n"
    "  if (skinWeights.w != 0.0) skin += jointRows(skinJoints.w) * skinWeights.w;\n"
    /* The implicit affine row blends to the sum of the normalized weights. */
    "  float w = skinWeights.x + skinWeights.y + skinWeights.z + skinWeights.w;\n"
    "  local = vec4(local * skin, w);\n"
    "  mat3 linear = transpose(mat3(skin));\n"
    "  localNormal = abs(determinant(linear)) > 1e-10\n"
    "      ? transpose(inverse(linear)) * localNormal : linear * localNormal;\n"
    "#endif\n"
    "  vec4 world = modelMatrix * local;\n"
    "  vWorldPosition = world.xyz;\n"
    "  vNormal = normalMatrix * localNormal;\n"
    "  vLineDistance = lineDistance;\n"
    "  vUv = uv;\n"
    "  vColor = color;\n"
    "  vec4 viewPosition = viewMatrix * world;\n"
    "  vFogDepth = -viewPosition.z;\n"
    "  gl_Position = projectionMatrix * viewPosition;\n"
    "  gl_PointSize = pointScale > 0.0\n"
    "      ? pointSize * pointScale / max(-viewPosition.z, 1e-6) : pointSize;\n"
    "}\n";

static const char *const standard_fragment_head =
    "#version 300 es\n"
    "precision highp float;\n"
    "#define PI 3.141592653589793\n"
    "#define RECIPROCAL_PI 0.3183098861837907\n"
    "#define MAX_LIGHTS 16\n"
    "uniform vec3 diffuse;\n"
    "uniform float opacity;\n"
    "uniform vec3 emissive;\n"
    "uniform float roughness;\n"
    "uniform float metalness;\n"
    "uniform float alphaTest;\n"
    "uniform float modelOpacity;\n"
    "uniform int modelAlpha;\n"
    "uniform bool pointMap;\n"
    "uniform vec3 dash;\n"
    "in float vLineDistance;\n"
    "uniform bool hasMap;\n"
    "uniform sampler2D map;\n"
    "uniform bool useVertexColors;\n"
    "uniform bool toneMapped;\n"
    "uniform bool outputSRGB;\n"
    "uniform bool useFog;\n"
    "uniform vec3 fogColor;\n"
    "uniform float fogNear;\n"
    "uniform float fogFar;\n"
    "uniform vec3 cameraPosition;\n"
    "uniform bool isOrthographic;\n"
    "uniform vec3 viewDirection;\n"
    "uniform vec3 ambientLight;\n"
    "uniform int lightCount;\n"
    "uniform int lightKind[MAX_LIGHTS];\n"
    "uniform vec3 lightColor[MAX_LIGHTS];\n"
    "uniform vec3 lightGround[MAX_LIGHTS];\n"
    "uniform vec3 lightPosition[MAX_LIGHTS];\n"
    "uniform vec3 lightDirection[MAX_LIGHTS];\n"
    "uniform vec4 lightParams[MAX_LIGHTS];\n"
    "in vec3 vWorldPosition;\n"
    "in vec3 vNormal;\n"
    "in vec2 vUv;\n"
    "in vec3 vColor;\n"
    "in float vFogDepth;\n"
    "out vec4 fragColor;\n";

static const char *const standard_fragment_body =
    "float pow2(float x) { return x * x; }\n"
    "float pow4(float x) { float y = x * x; return y * y; }\n"
    "vec3 lambert(vec3 color) { return RECIPROCAL_PI * color; }\n"
    "vec3 schlick(vec3 f0, float f90, float dotVH) {\n"
    "  float fresnel = exp2((-5.55473 * dotVH - 6.98316) * dotVH);\n"
    "  return f0 * (1.0 - fresnel) + f90 * fresnel;\n"
    "}\n"
    "float smithCorrelated(float alpha, float dotNL, float dotNV) {\n"
    "  float a2 = pow2(alpha);\n"
    "  float gv = dotNL * sqrt(a2 + (1.0 - a2) * pow2(dotNV));\n"
    "  float gl = dotNV * sqrt(a2 + (1.0 - a2) * pow2(dotNL));\n"
    "  return 0.5 / max(gv + gl, 1e-6);\n"
    "}\n"
    "float ggx(float alpha, float dotNH) {\n"
    "  float a2 = pow2(alpha);\n"
    "  float denominator = pow2(dotNH) * (a2 - 1.0) + 1.0;\n"
    "  return RECIPROCAL_PI * a2 / pow2(denominator);\n"
    "}\n"
    "vec3 specularGGX(vec3 lightDir, vec3 viewDir, vec3 normal, vec3 f0, float rough) "
    "{\n"
    "  float alpha = pow2(rough);\n"
    "  vec3 halfDir = normalize(lightDir + viewDir);\n"
    "  float dotNL = clamp(dot(normal, lightDir), 0.0, 1.0);\n"
    "  float dotNV = clamp(dot(normal, viewDir), 0.0, 1.0);\n"
    "  float dotNH = clamp(dot(normal, halfDir), 0.0, 1.0);\n"
    "  float dotVH = clamp(dot(viewDir, halfDir), 0.0, 1.0);\n"
    "  return schlick(f0, 1.0, dotVH) * (smithCorrelated(alpha, dotNL, dotNV) *\n"
    "                                    ggx(alpha, dotNH));\n"
    "}\n"
    "float distanceAttenuation(float distance, float cutoff, float decay) {\n"
    "  float falloff = 1.0 / max(pow(distance, decay), 0.01);\n"
    "  if (cutoff > 0.0) {\n"
    "    falloff *= pow2(clamp(1.0 - pow4(distance / cutoff), 0.0, 1.0));\n"
    "  }\n"
    "  return falloff;\n"
    "}\n"
    "void main() {\n"
    "  vec4 diffuseColor = vec4(diffuse, opacity);\n"
    "#ifdef UV_MAP_ONLY\n"
    "  diffuseColor *= texture(map, vUv);\n"
    "#else\n"
    "#ifndef SOLID_COLOR\n"
    "  if (dash.z > 0.0 && mod(vLineDistance * dash.x, dash.z) > dash.y) discard;\n"
    "  if (hasMap) {\n"
    "    vec2 coord = pointMap ? vec2(gl_PointCoord.x, 1.0 - gl_PointCoord.y) : vUv;\n"
    "    if (alphaTest < 0.0) {\n"
    /* Test each point before averaging. Averaged alpha would close small gaps. */
    "      vec2 dx = dFdx(coord) * 0.25, dy = dFdy(coord) * 0.25;\n"
    "      vec4 sum = vec4(0.0);\n"
    "      for (int i = 0; i < 4; i++) {\n"
    "        vec2 at = coord + ((i & 1) == 0 ? dx : -dx) + (i < 2 ? dy : -dy);\n"
    "        vec4 texel = texture(map, at, -1.0);\n"
    "        if (texel.a * opacity >= -alphaTest) sum += vec4(texel.rgb, 1.0);\n"
    "      }\n"
    "      if (sum.a == 0.0) discard;\n"
    "      diffuseColor = vec4(diffuseColor.rgb * sum.rgb / sum.a, sum.a * 0.25);\n"
    "    } else {\n"
    "      diffuseColor *= texture(map, coord);\n"
    "    }\n"
    "  }\n"
    "#endif\n"
    "  if (useVertexColors) {\n"
    "    diffuseColor.rgb *= vColor;\n"
    "  }\n"
    "#endif\n"
    "#ifndef SOLID_COLOR\n"
    "  if (alphaTest > 0.0 && diffuseColor.a < alphaTest) {\n"
    "    discard;\n"
    "  } else if (alphaTest < 0.0 && !hasMap) {\n"
    "    if (diffuseColor.a < -alphaTest) discard;\n"
    "    diffuseColor.a = 1.0;\n"
    "  }\n"
    "#endif\n"
    "  if (modelAlpha == 1 || modelAlpha == 2) {\n"
    "    diffuseColor.a = 1.0;\n"
    "  }\n"
    "  diffuseColor.a *= modelOpacity;\n"
    "  vec3 outgoing = diffuseColor.rgb;\n"
    "  if (lit) {\n"
    "    vec3 normal = normalize(vNormal) * (gl_FrontFacing ? 1.0 : -1.0);\n"
    "    vec3 viewDir = isOrthographic ? viewDirection\n"
    "                                  : normalize(cameraPosition - vWorldPosition);\n"
    "    vec3 albedo = diffuseColor.rgb;\n"
    "    vec3 f0 = vec3(0.04);\n"
    "    float rough = 1.0;\n"
    "    if (standardMaterial) {\n"
    "      albedo = diffuseColor.rgb * (1.0 - metalness);\n"
    "      f0 = mix(vec3(0.04), diffuseColor.rgb, metalness);\n"
    "      vec3 dxy = max(abs(dFdx(vNormal)), abs(dFdy(vNormal)));\n"
    "      float geometryRoughness = max(max(dxy.x, dxy.y), dxy.z);\n"
    "      rough = min(max(roughness, 0.0525) + geometryRoughness, 1.0);\n"
    "    }\n"
    "    vec3 direct = vec3(0.0);\n"
    "    vec3 specular = vec3(0.0);\n"
    "    vec3 irradiance = vec3(0.0);\n"
    "    for (int i = 0; i < lightCount; i++) {\n"
    "      int kind = lightKind[i];\n"
    "      if (kind == 4) {\n"
    "        float weight = 0.5 * dot(normal, lightDirection[i]) + 0.5;\n"
    "        irradiance += mix(lightGround[i], lightColor[i], weight);\n"
    "        continue;\n"
    "      }\n"
    "      vec3 lightDir = lightDirection[i];\n"
    "      vec3 color = lightColor[i];\n"
    "      if (kind != 1) {\n"
    "        vec3 toLight = lightPosition[i] - vWorldPosition;\n"
    "        float distance = length(toLight);\n"
    "        lightDir = toLight / max(distance, 1e-6);\n"
    "        color *= distanceAttenuation(distance, lightParams[i].x, "
    "lightParams[i].y);\n"
    "        if (kind == 3) {\n"
    "          float angleCos = dot(lightDir, lightDirection[i]);\n"
    "          color *= angleCos > lightParams[i].z\n"
    "                       ? smoothstep(lightParams[i].z, lightParams[i].w, "
    "angleCos)\n"
    "                       : 0.0;\n"
    "        }\n"
    "      }\n"
    "      vec3 light = clamp(dot(normal, lightDir), 0.0, 1.0) * color;\n"
    "      direct += light * lambert(albedo);\n"
    "      if (standardMaterial) {\n"
    "        specular += light * specularGGX(lightDir, viewDir, normal, f0, rough);\n"
    "      }\n"
    "    }\n"
    "    irradiance += ambientLight;\n"
    "    outgoing = direct + irradiance * lambert(albedo) + specular + emissive;\n"
    "  }\n"
    "  vec4 color = vec4(outgoing, diffuseColor.a);\n"
    "#ifndef UV_MAP_ONLY\n"
    "  if (toneMapped) {\n"
    "    color.rgb = ACESFilmicToneMapping(color.rgb);\n"
    "  }\n"
    "#endif\n"
    "  if (outputSRGB) {\n"
    "    color = sRGBTransferOETF(color);\n"
    "  }\n"
    "#ifndef UV_MAP_ONLY\n"
    "  if (useFog) {\n"
    "    color.rgb = mix(color.rgb, fogColor, smoothstep(fogNear, fogFar, "
    "vFogDepth));\n"
    "  }\n"
    "#endif\n"
    "  fragColor = color;\n"
    "}\n";

static const char *const shader_vertex_prefix = "#version 300 es\n"
                                                "#define attribute in\n"
                                                "#define varying out\n"
                                                "#define texture2D texture\n"
                                                "precision highp float;\n"
                                                "precision highp int;\n"
                                                "precision highp sampler2D;\n"
                                                "uniform mat4 modelMatrix;\n"
                                                "uniform mat4 modelViewMatrix;\n"
                                                "uniform mat4 projectionMatrix;\n"
                                                "uniform mat4 viewMatrix;\n"
                                                "uniform mat3 normalMatrix;\n"
                                                "uniform vec3 cameraPosition;\n"
                                                "uniform bool isOrthographic;\n"
                                                "attribute vec3 position;\n"
                                                "attribute vec3 normal;\n"
                                                "attribute vec2 uv;\n"
                                                "attribute vec3 color;\n";

static const char *const shader_fragment_prefix =
    "#version 300 es\n"
    "#define varying in\n"
    "layout(location = 0) out highp vec4 pc_fragColor;\n"
    "#define gl_FragColor pc_fragColor\n"
    "#define gl_FragDepthEXT gl_FragDepth\n"
    "#define texture2D texture\n"
    "#define textureCube texture\n"
    "#define texture2DProj textureProj\n"
    "#define texture2DLodEXT textureLod\n"
    "#define texture2DProjLodEXT textureProjLod\n"
    "#define textureCubeLodEXT textureLod\n"
    "#define texture2DGradEXT textureGrad\n"
    "#define texture2DProjGradEXT textureProjGrad\n"
    "#define textureCubeGradEXT textureGrad\n"
    "precision highp float;\n"
    "precision highp int;\n"
    "precision highp sampler2D;\n"
    "uniform mat4 viewMatrix;\n"
    "uniform vec3 cameraPosition;\n"
    "uniform bool isOrthographic;\n"
    "uniform bool threeToneMapping;\n"
    "uniform bool threeOutputSRGB;\n";

static const char *const shader_fragment_functions =
    "vec3 toneMapping(vec3 color) {\n"
    "  return threeToneMapping ? ACESFilmicToneMapping(color) : color;\n"
    "}\n"
    "vec4 linearToOutputTexel(vec4 value) {\n"
    "  return threeOutputSRGB ? sRGBTransferOETF(value) : value;\n"
    "}\n";

/* GLES guarantees four subpixel bits. Use that grid on every driver so
 * silhouettes do not depend on a host's additional raster precision. The
 * wrapper also covers application vertex shaders and leaves scene/pick data
 * unchanged. */
static const char *const vertex_main =
    "\n#undef main\n"
    "uniform highp vec2 ziranThreeViewport;\n"
    "void main() {\n"
    "  ziranThreeVertexMain();\n"
    "  if (gl_Position.w != 0.0) {\n"
    "    highp vec2 p = (gl_Position.xy / gl_Position.w * 0.5 + 0.5) * "
    "ziranThreeViewport;\n"
    "    p = floor(p * 16.0 + 0.5) / 16.0;\n"
    "    gl_Position.xy = (p / ziranThreeViewport * 2.0 - 1.0) * gl_Position.w;\n"
    "  }\n"
    "}\n";

/* Keep #version first, including in RawShaderMaterial sources. */
static const char *version_source(const char *source) {
  const char *p = source;
  for (;;) {
    p += strspn(p, " \t\r\n");
    if (!strncmp(p, "//", 2)) {
      p = strchr(p, '\n');
      if (!p) {
        return source;
      }
    } else if (!strncmp(p, "/*", 2)) {
      p = strstr(p + 2, "*/");
      if (!p) {
        return source;
      }
      p += 2;
    } else {
      break;
    }
  }
  return !strncmp(p, "#version", 8) ? p : source;
}

static GLuint compile(GLenum type, const char *const *parts, GLsizei count) {
  GLuint shader = glCreateShader(type);
  /* WebGL requires #version on the first line, even when comments precede it. */
  const char *first = version_source(parts[0]);
  const char **source = malloc((size_t)(count + 3) * sizeof *source);
  if (!source) {
    fail("cannot allocate the shared shader source");
  }
  if (type == GL_VERTEX_SHADER) {
    const char *end = first;
    if (!strncmp(first, "#version", 8)) {
      end = strchr(first, '\n');
      end = end ? end + 1 : first + strlen(first);
    }
    size_t length = (size_t)(end - first);
    char *version = malloc(length + 1);
    if (!version) {
      fail("cannot allocate the shared vertex shader wrapper");
    }
    memcpy(version, first, length);
    version[length] = 0;
    source[0] = version;
    source[1] = "\n#define main ziranThreeVertexMain\n";
    source[2] = end;
    for (GLsizei i = 1; i < count; i++) {
      source[i + 2] = parts[i];
    }
    source[count + 2] = vertex_main;
    glShaderSource(shader, count + 3, source, NULL);
    free(version);
  } else {
    source[0] = first;
    for (GLsizei i = 1; i < count; i++) {
      source[i] = parts[i];
    }
    glShaderSource(shader, count, source, NULL);
  }
  free(source);
  glCompileShader(shader);
  GLint ok = 0;
  glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
  if (!ok) {
    char log[4096];
    glGetShaderInfoLog(shader, sizeof log, NULL, log);
    fprintf(stderr, "three: %s shader failed to compile:\n%s\n",
            type == GL_VERTEX_SHADER ? "vertex" : "fragment", log);
    exit(1);
  }
  return shader;
}

static GLuint link(GLuint vertex, GLuint fragment) {
  GLuint program = glCreateProgram();
  glAttachShader(program, vertex);
  glAttachShader(program, fragment);
  glBindAttribLocation(program, AttributePosition, "position");
  glBindAttribLocation(program, AttributeNormal, "normal");
  glBindAttribLocation(program, AttributeUv, "uv");
  glBindAttribLocation(program, AttributeColor, "color");
  glLinkProgram(program);
  glDeleteShader(vertex);
  glDeleteShader(fragment);
  GLint ok = 0;
  glGetProgramiv(program, GL_LINK_STATUS, &ok);
  if (!ok) {
    char log[4096];
    glGetProgramInfoLog(program, sizeof log, NULL, log);
    fprintf(stderr, "three: shader program failed to link:\n%s\n", log);
    exit(1);
  }
  return program;
}

static void matrix_uniforms(MatrixUniforms *m, GLuint program) {
  m->model = glGetUniformLocation(program, "modelMatrix");
  m->view = glGetUniformLocation(program, "viewMatrix");
  m->projection = glGetUniformLocation(program, "projectionMatrix");
  m->model_view = glGetUniformLocation(program, "modelViewMatrix");
  m->normal = glGetUniformLocation(program, "normalMatrix");
  m->camera = glGetUniformLocation(program, "cameraPosition");
  m->orthographic = glGetUniformLocation(program, "isOrthographic");
  m->viewport = glGetUniformLocation(program, "ziranThreeViewport");
}

/* Keep joint texture fetches and the inverse normal transform out of rigid
 * vertex shaders. The linker also removes unused lighting for unlit draws. */
static void create_standard(StandardProgram *p, int kind) {
  int skinned =
      kind == SkinnedBasicMap || kind == SkinnedBasic || kind == SkinnedLambert;
  int lit = kind != RigidBasic && kind != SkinnedBasic && kind != SkinnedBasicMap;
  const char *vertex[] = {"#version 300 es\n", skinned ? "#define USE_SKINNING\n" : "",
                          standard_vertex};
  const char *fragment[] = {standard_fragment_head,
                            lit ? "const bool lit = true;\n"
                                : "const bool lit = false;\n",
                            lit && !skinned ? "uniform bool standardMaterial;\n"
                                            : "const bool standardMaterial = false;\n",
                            kind == RigidLitSolid     ? "#define SOLID_COLOR\n"
                            : kind == SkinnedBasicMap ? "#define UV_MAP_ONLY\n"
                                                      : "",
                            color_functions,
                            standard_fragment_body};
  p->program = link(compile(GL_VERTEX_SHADER, vertex, 3),
                    compile(GL_FRAGMENT_SHADER, fragment, 6));
  GLuint program = p->program;
  matrix_uniforms(&p->matrices, program);
  p->diffuse = glGetUniformLocation(program, "diffuse");
  p->opacity = glGetUniformLocation(program, "opacity");
  p->emissive = glGetUniformLocation(program, "emissive");
  p->roughness = glGetUniformLocation(program, "roughness");
  p->metalness = glGetUniformLocation(program, "metalness");
  p->alpha_test = glGetUniformLocation(program, "alphaTest");
  p->blink = glGetUniformLocation(program, "blink");
  p->model_opacity = glGetUniformLocation(program, "modelOpacity");
  p->model_alpha = glGetUniformLocation(program, "modelAlpha");
  p->standard_material = glGetUniformLocation(program, "standardMaterial");
  p->skin_palette = glGetUniformLocation(program, "skinPalette");
  p->point_size = glGetUniformLocation(program, "pointSize");
  p->point_scale = glGetUniformLocation(program, "pointScale");
  p->point_map = glGetUniformLocation(program, "pointMap");
  p->dash = glGetUniformLocation(program, "dash");
  p->has_map = glGetUniformLocation(program, "hasMap");
  p->map = glGetUniformLocation(program, "map");
  p->vertex_colors = glGetUniformLocation(program, "useVertexColors");
  p->tone_mapped = glGetUniformLocation(program, "toneMapped");
  p->output_srgb = glGetUniformLocation(program, "outputSRGB");
  p->use_fog = glGetUniformLocation(program, "useFog");
  p->fog_color = glGetUniformLocation(program, "fogColor");
  p->fog_near = glGetUniformLocation(program, "fogNear");
  p->fog_far = glGetUniformLocation(program, "fogFar");
  p->view_direction = glGetUniformLocation(program, "viewDirection");
  p->ambient_light = glGetUniformLocation(program, "ambientLight");
  p->light_count = glGetUniformLocation(program, "lightCount");
  p->light_kind = glGetUniformLocation(program, "lightKind");
  p->light_color = glGetUniformLocation(program, "lightColor");
  p->light_ground = glGetUniformLocation(program, "lightGround");
  p->light_position = glGetUniformLocation(program, "lightPosition");
  p->light_direction = glGetUniformLocation(program, "lightDirection");
  p->light_params = glGetUniformLocation(program, "lightParams");
}

ThreeRenderer *three_renderer_create(ThreeImageDecoder decode) {
  ThreeRenderer *renderer = calloc(1, sizeof *renderer);
  if (!renderer) {
    fail("out of memory");
  }
  renderer->decode = decode;
  return renderer;
}

static uint64_t hash_text(uint64_t hash, const char *text) {
  for (const unsigned char *p = (const unsigned char *)text; *p; p++) {
    hash ^= *p;
    hash *= 1099511628211ull;
  }
  return hash * 1099511628211ull;
}

/*
 * three.js shader chunks that applications commonly include at the end of a
 * ShaderMaterial fragment shader. Other includes fail with their name.
 */
static char *expand_includes(const char *source) {
  static const struct {
    const char *name, *code;
  } chunks[] = {
      {"tonemapping_fragment", "gl_FragColor.rgb = toneMapping(gl_FragColor.rgb);"},
      {"colorspace_fragment", "gl_FragColor = linearToOutputTexel(gl_FragColor);"},
      {"encodings_fragment", "gl_FragColor = linearToOutputTexel(gl_FragColor);"},
  };

  size_t capacity = strlen(source) * 2 + 256, length = 0;
  char *out = malloc(capacity);
  if (!out) {
    fail("out of memory");
  }
  const char *p = source;
  while (*p) {
    const char *include = strstr(p, "#include");
    if (!include) {
      include = p + strlen(p);
    }
    size_t plain = (size_t)(include - p);
    if (length + plain + 128 > capacity) {
      capacity = (length + plain + 128) * 2;
      out = realloc(out, capacity);
      if (!out) {
        fail("out of memory");
      }
    }
    memcpy(out + length, p, plain);
    length += plain;
    if (!*include) {
      break;
    }
    const char *open = strchr(include, '<'), *close = open ? strchr(open, '>') : NULL;
    if (!open || !close) {
      fail("shader #include needs <chunk_name>");
    }
    char name[64];
    size_t name_length = (size_t)(close - open - 1);
    if (name_length >= sizeof name) {
      fail("shader #include name is too long");
    }
    memcpy(name, open + 1, name_length);
    name[name_length] = 0;
    const char *code = NULL;
    for (size_t i = 0; i < sizeof chunks / sizeof *chunks; i++) {
      if (!strcmp(name, chunks[i].name)) {
        code = chunks[i].code;
      }
    }
    if (!code) {
      fprintf(stderr, "three: unsupported shader chunk #include <%s>\n", name);
      exit(1);
    }
    size_t code_length = strlen(code);
    if (length + code_length + 1 > capacity) {
      capacity = (length + code_length + 1) * 2;
      out = realloc(out, capacity);
      if (!out) {
        fail("out of memory");
      }
    }
    memcpy(out + length, code, code_length);
    length += code_length;
    p = close + 1;
  }
  out[length] = 0;
  return out;
}

static ShaderProgram *shader_program(ThreeRenderer *r, const Scene3dMaterial *m) {
  int raw = m->kind == Scene3dMaterialRawShader;
  uint64_t key =
      hash_text(hash_text(14695981039346656037ull + (uint64_t)raw, m->vertex_shader),
                m->fragment_shader);
  for (ShaderProgram *p = r->shaders; p; p = p->next) {
    if (p->key == key) {
      if (p->last_used != r->frame) {
        p->scene_ready = 0;
      }
      p->last_used = r->frame;
      return p;
    }
  }

  uint64_t shader_started = three_timing() ? timing_now() : 0;
  char *vertex_source = expand_includes(m->vertex_shader);
  char *fragment_source = expand_includes(m->fragment_shader);
  GLuint vertex, fragment;
  if (raw) {
    const char *v[] = {vertex_source}, *f[] = {fragment_source};
    vertex = compile(GL_VERTEX_SHADER, v, 1);
    fragment = compile(GL_FRAGMENT_SHADER, f, 1);
  } else {
    const char *v[] = {shader_vertex_prefix, vertex_source};
    const char *f[] = {shader_fragment_prefix, color_functions,
                       shader_fragment_functions, fragment_source};
    vertex = compile(GL_VERTEX_SHADER, v, 2);
    fragment = compile(GL_FRAGMENT_SHADER, f, 4);
  }
  free(vertex_source);
  free(fragment_source);

  ShaderProgram *p = calloc(1, sizeof *p);
  if (!p) {
    fail("out of memory");
  }
  p->key = key;
  p->program = link(vertex, fragment);
  matrix_uniforms(&p->matrices, p->program);
  p->tone_mapping = glGetUniformLocation(p->program, "threeToneMapping");
  p->output_srgb = glGetUniformLocation(p->program, "threeOutputSRGB");
  p->last_used = r->frame;
  p->next = r->shaders;
  r->shaders = p;
  if (shader_started) {
    r->shader_ns += timing_now() - shader_started;
  }
  return p;
}

static void upload_attribute(GLuint buffer, GLuint location, const float *data,
                             size_t count, int size) {
  glBindBuffer(GL_ARRAY_BUFFER, buffer);
  glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(count * size * sizeof *data), data,
               GL_STATIC_DRAW);
  glEnableVertexAttribArray(location);
  glVertexAttribPointer(location, size, GL_FLOAT, GL_FALSE, 0, NULL);
}

static const unsigned char *model_buffer(const AppImage *source, const char *mime,
                                         size_t *size) {
  AppImage image = *source;
  if (!app_load_image(&image) || !image.mime || strcmp(image.mime, mime)) {
    fail("invalid glTF skin buffer");
  }
  *size = image.length;
  return image.bytes;
}

static GeometryBuffer *geometry_buffer(ThreeRenderer *r, const Scene3dGeometry *g,
                                       const AppImage *skin, const AppImage *blink) {
  int blink_resource = blink ? blink->resource : 0;
  int skin_resource = skin ? skin->resource : 0;
  for (GeometryBuffer *b = r->geometries; b; b = b->next) {
    if (b->key == g->key && b->skin_resource == skin_resource &&
        b->blink_resource == blink_resource) {
      b->last_used = r->frame;
      return b;
    }
  }
  GeometryBuffer *b = calloc(1, sizeof *b);
  if (!b) {
    fail("out of memory");
  }
  b->key = g->key;
  b->skin_resource = skin_resource;
  b->blink_resource = blink_resource;
  glGenVertexArrays(1, &b->array);
  glGenBuffers(GeometryBufferCount + 1, b->buffers);
  glBindVertexArray(b->array);

  upload_attribute(b->buffers[0], AttributePosition, g->positions, g->vertex_count, 3);
  if (g->normals) {
    upload_attribute(b->buffers[1], AttributeNormal, g->normals, g->vertex_count, 3);
    b->has_normal = 1;
  }
  if (g->uvs) {
    upload_attribute(b->buffers[2], AttributeUv, g->uvs, g->vertex_count, 2);
    b->has_uv = 1;
  }
  if (g->colors) {
    upload_attribute(b->buffers[3], AttributeColor, g->colors, g->vertex_count, 3);
    b->has_color = 1;
  }
  if (g->line_distances) {
    upload_attribute(b->buffers[AttributeLineDistance], AttributeLineDistance,
                     g->line_distances, g->vertex_count, 1);
  }
  if (skin) {
    size_t size;
    const unsigned char *data = model_buffer(skin, THREE_MODEL_VERTICES, &size);
    if (size % sizeof(ThreeSkinVertex) ||
        size / sizeof(ThreeSkinVertex) != g->vertex_count) {
      fail("glTF skin attributes do not match the mesh");
    }
    glBindBuffer(GL_ARRAY_BUFFER, b->buffers[AttributeSkinJoints]);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)size, data, GL_STATIC_DRAW);
    glEnableVertexAttribArray(AttributeSkinJoints);
    glVertexAttribIPointer(AttributeSkinJoints, 4, GL_UNSIGNED_SHORT,
                           sizeof(ThreeSkinVertex), NULL);
    glEnableVertexAttribArray(AttributeSkinWeights);
    glVertexAttribPointer(AttributeSkinWeights, 4, GL_FLOAT, GL_FALSE,
                          sizeof(ThreeSkinVertex),
                          (const void *)offsetof(ThreeSkinVertex, weights));
  }
  if (blink) {
    size_t size;
    const unsigned char *data = model_buffer(blink, THREE_MODEL_BLINK, &size);
    if (size != g->vertex_count * sizeof(ThreeBlinkVertex)) {
      fail("VRM blink attributes do not match the mesh");
    }
    glBindBuffer(GL_ARRAY_BUFFER, b->buffers[AttributeBlinkPosition]);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)size, data, GL_STATIC_DRAW);
    glEnableVertexAttribArray(AttributeBlinkPosition);
    glVertexAttribPointer(AttributeBlinkPosition, 3, GL_FLOAT, GL_FALSE,
                          sizeof(ThreeBlinkVertex), NULL);
    glEnableVertexAttribArray(AttributeBlinkNormal);
    glVertexAttribPointer(AttributeBlinkNormal, 3, GL_FLOAT, GL_FALSE,
                          sizeof(ThreeBlinkVertex),
                          (const void *)offsetof(ThreeBlinkVertex, normal));
  }
  if (g->index_count) {
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, b->buffers[GeometryBufferCount]);
    /* GLES reserves 0xffff for fixed-index primitive restart. Keep larger
     * meshes in their original format and narrow small meshes only once. */
    if (g->vertex_count <= UINT16_MAX) {
      uint16_t *indices = malloc(g->index_count * sizeof *indices);
      if (!indices) {
        fail("out of memory");
      }
      for (size_t i = 0; i < g->index_count; i++) {
        indices[i] = (uint16_t)g->indices[i];
      }
      glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                   (GLsizeiptr)(g->index_count * sizeof *indices), indices,
                   GL_STATIC_DRAW);
      free(indices);
      b->index_type = GL_UNSIGNED_SHORT;
    } else {
      glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                   (GLsizeiptr)(g->index_count * sizeof *g->indices), g->indices,
                   GL_STATIC_DRAW);
      b->index_type = GL_UNSIGNED_INT;
    }
    b->count = (GLsizei)g->index_count;
  } else {
    b->count = (GLsizei)g->vertex_count;
  }
  glBindVertexArray(0);
  r->active_array = 0;

  b->last_used = r->frame;
  b->next = r->geometries;
  r->geometries = b;
  return b;
}

/* The texture of a picture, which may lack parts yet, or NULL without a picture. */
static Texture *begin_texture(ThreeRenderer *r, const AppImage *source, int srgb) {
  AppImage image = *source;
  if (!app_load_image(&image)) {
    return NULL;
  }
  int dynamic = image.resource < 0;
  for (Texture *t = r->textures; t; t = t->next) {
    if (t->srgb == srgb &&
        (dynamic ? t->resource == image.resource : t->bytes == image.bytes)) {
      t->last_used = r->frame;
      return t;
    }
  }

  int width = 0, height = 0;
  uint64_t decode_started = three_timing() ? timing_now() : 0;
  unsigned char *rgba = r->decode(&image, &width, &height);
  if (decode_started) {
    r->decode_ns += timing_now() - decode_started;
  }
  app_image_result(&image, rgba != NULL);
  if (!rgba) {
    if (dynamic) {
      return NULL;
    }
    fail("cannot decode a texture image");
  }
  Texture *t = calloc(1, sizeof *t);
  if (!t) {
    fail("out of memory");
  }
  t->bytes = image.bytes;
  t->resource = image.resource;
  t->srgb = srgb;
  t->picture = dynamic && r->pictures.gone ? image.bytes : NULL;
  t->pixels = rgba;
  t->width = width;
  t->height = height;
  t->last_used = r->frame;
  t->next = r->textures;
  r->textures = t;
  return t;
}

/* Turns rows FROM to END over in place. GL counts them from the bottom. */
static void turn_over(unsigned char *rgba, size_t row, int from, int end) {
  unsigned char line[1024];
  for (int y = from, other = end - 1; y < other; y++, other--) {
    unsigned char *top = rgba + (size_t)y * row, *bottom = rgba + (size_t)other * row;
    for (size_t x = 0; x < row; x += sizeof line) {
      size_t part = row - x < sizeof line ? row - x : sizeof line;
      memcpy(line, top + x, part);
      memcpy(top + x, bottom + x, part);
      memcpy(bottom + x, line, part);
    }
  }
}

/* Uploads one strip of rows, or makes the smaller sizes once all rows are there. */
static void step_texture(ThreeRenderer *r, Texture *t) {
  uint64_t upload_started = three_timing() ? timing_now() : 0;
  size_t row = (size_t)t->width * 4;
  if (!t->name) {
    glGenTextures(1, &t->name);
    glBindTexture(GL_TEXTURE_2D, t->name);
    glTexImage2D(GL_TEXTURE_2D, 0, t->srgb ? GL_SRGB8_ALPHA8 : GL_RGBA8, t->width,
                 t->height, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  }
  glBindTexture(GL_TEXTURE_2D, t->name);
  if (t->rows == t->height) {
    glGenerateMipmap(GL_TEXTURE_2D);
    free(t->pixels);
    t->pixels = NULL;
    if (upload_started) {
      r->upload_ns += timing_now() - upload_started;
    }
    return;
  }
  int count = row < STRIP_BYTES ? (int)(STRIP_BYTES / row) : 1;
  if (count > t->height - t->rows) {
    count = t->height - t->rows;
  }
  int end = t->height - t->rows;
  turn_over(t->pixels, row, end - count, end);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  glTexSubImage2D(GL_TEXTURE_2D, 0, 0, t->rows, t->width, count, GL_RGBA,
                  GL_UNSIGNED_BYTE, t->pixels + (size_t)(end - count) * row);
  t->rows += count;
  if (upload_started) {
    r->upload_ns += timing_now() - upload_started;
  }
}

static GLuint texture(ThreeRenderer *r, const AppImage *source, int srgb) {
  Texture *t = begin_texture(r, source, srgb);
  while (t && t->pixels) {
    step_texture(r, t);
  }
  return t ? t->name : 0;
}

static ModelMaterial model_material(const Scene3dMaterial *material) {
  ModelMaterial model = {0};
  if (material->kind != Scene3dMaterialShader ||
      strcmp(material->vertex_shader, THREE_MODEL_MATERIAL)) {
    return model;
  }
  for (size_t index = 0; index < material->uniform_count; index++) {
    const Scene3dUniform *u = &material->uniforms[index];
    if (u->type == Scene3dUniformTexture) {
      if (!strcmp(u->name, "blinkAttributes")) {
        model.blink_vertices = &u->image;
      } else if (!strcmp(u->name, "jointAttributes")) {
        model.vertices = &u->image;
      } else if (!strcmp(u->name, "jointPalette")) {
        model.palette = &u->image;
      } else if (!strcmp(u->name, "baseTexture")) {
        model.map = &u->image;
      }
    } else if (u->count == 16 && !strcmp(u->name, "nodeMatrix")) {
      model.node_matrix = u->values;
    } else if (u->count == 4 && !strcmp(u->name, "baseColor")) {
      model.color = u->values;
    } else if (u->count == 1) {
      if (!strcmp(u->name, "blink")) {
        model.blink = u->values[0];
      } else if (!strcmp(u->name, "fadeGroup")) {
        model.fade_group = u->values[0];
      } else if (!strcmp(u->name, "poseRevision")) {
        model.revision = u->values[0];
      } else if (!strcmp(u->name, "unlit")) {
        model.unlit = u->values[0] != 0;
      } else if (!strcmp(u->name, "vertexColors")) {
        model.vertex_colors = u->values[0] != 0;
      } else if (!strcmp(u->name, "alphaCutoff")) {
        model.alpha_cutoff = u->values[0];
      } else if (!strcmp(u->name, "alphaMode")) {
        for (int mode = 1; mode <= 3; mode++) {
          if (u->values[0] == (float)mode) {
            model.alpha = mode;
          }
        }
      }
    }
  }
  if (!model.color || !model.alpha || (!!model.vertices != !!model.palette) ||
      (!model.node_matrix && !model.palette)) {
    fail("invalid glTF model material");
  }
  return model;
}

static void use_skin_palette(ThreeRenderer *r, const ModelMaterial *model) {
  glActiveTexture(GL_TEXTURE1);
  /* Meshes revisit the same skin across opaque, cutout and blended draws.
   * Keep each palette resident so switching skins never rewrites a texture
   * that earlier draws in this frame may still be sampling. */
  SkinPalette *p = r->palettes;
  while (p && p->resource != model->palette->resource) {
    p = p->next;
  }
  int fresh = !p;
  if (fresh) {
    p = calloc(1, sizeof *p);
    if (!p) {
      fail("out of memory");
    }
    p->resource = model->palette->resource;
    p->next = r->palettes;
    r->palettes = p;
    glGenTextures(1, &p->texture);
  }
  p->last_used = r->frame;
  glBindTexture(GL_TEXTURE_2D, p->texture);
  if (fresh) {
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  }
  if (fresh || model->revision != p->revision) {
    size_t size;
    const unsigned char *data =
        model_buffer(model->palette, THREE_MODEL_PALETTE, &size);
    size_t row = sizeof(float[16]);
    if (!size || size % row || size / row > 1024) {
      fail("invalid glTF joint palette size");
    }
    size_t count = size / row;
    if (count > r->joint_capacity) {
      r->joint_rows = realloc(r->joint_rows, count * sizeof *r->joint_rows);
      if (!r->joint_rows) {
        fail("out of memory");
      }
      r->joint_capacity = count;
    }
    /* glTF joint transforms are affine. Pack their three rows once per pose
     * so each vertex fetches translation alongside the linear transform. */
    for (size_t i = 0; i < count; i++) {
      float matrix[16];
      memcpy(matrix, data + i * row, row);
      for (int j = 0; j < 3; j++) {
        for (int k = 0; k < 4; k++) {
          r->joint_rows[i][j][k] = matrix[4 * k + j];
        }
      }
    }
    if (fresh) {
      glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, 3, (GLsizei)count, 0, GL_RGBA,
                   GL_FLOAT, r->joint_rows);
    } else {
      glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 3, (GLsizei)count, GL_RGBA, GL_FLOAT,
                      r->joint_rows);
    }
    p->revision = model->revision;
  }
}

static void prune(ThreeRenderer *r, int closing) {
  for (SkinPalette **at = &r->palettes; *at;) {
    SkinPalette *p = *at;
    if (closing || r->frame - p->last_used > CACHE_FRAMES) {
      *at = p->next;
      glDeleteTextures(1, &p->texture);
      free(p);
    } else {
      at = &p->next;
    }
  }
  for (GeometryBuffer **at = &r->geometries; *at;) {
    GeometryBuffer *b = *at;
    if (r->frame - b->last_used > CACHE_FRAMES) {
      *at = b->next;
      glDeleteBuffers(GeometryBufferCount + 1, b->buffers);
      glDeleteVertexArrays(1, &b->array);
      free(b);
    } else {
      at = &b->next;
    }
  }
  for (Texture **at = &r->textures; *at;) {
    Texture *t = *at;
    int old = r->frame - t->last_used > CACHE_FRAMES;
    if (t->picture ? closing || !r->pictures.wanted(t->picture) : old) {
      *at = t->next;
      if (t->picture) {
        r->pictures.gone(t->picture);
      }
      glDeleteTextures(1, &t->name);
      free(t->pixels);
      free(t);
    } else {
      at = &t->next;
    }
  }
  /* New programs come first, so those beyond the limit are the oldest. */
  int shaders = 0;
  for (ShaderProgram **at = &r->shaders; *at;) {
    ShaderProgram *p = *at;
    if (closing ||
        (++shaders > KEPT_SHADERS && r->frame - p->last_used > CACHE_FRAMES)) {
      *at = p->next;
      glDeleteProgram(p->program);
      free(p);
    } else {
      at = &p->next;
    }
  }
}

static void multiply(float out[16], const float a[16], const float b[16]) {
  float result[16];
  for (int column = 0; column < 4; column++) {
    for (int row = 0; row < 4; row++) {
      float sum = 0;
      for (int k = 0; k < 4; k++) {
        sum += a[k * 4 + row] * b[column * 4 + k];
      }
      result[column * 4 + row] = sum;
    }
  }
  memcpy(out, result, sizeof result);
}

/* Inverse transpose of the upper 3x3, as three.js Matrix3.getNormalMatrix. */
static void normal_matrix(float out[9], const float m[16]) {
  float a = m[0], b = m[1], c = m[2];
  float d = m[4], e = m[5], f = m[6];
  float g = m[8], h = m[9], i = m[10];
  float co0 = e * i - f * h, co1 = f * g - d * i, co2 = d * h - e * g;
  float determinant = a * co0 + b * co1 + c * co2;
  if (determinant == 0) {
    memset(out, 0, 9 * sizeof *out);
    return;
  }
  float inverse = 1 / determinant;
  out[0] = co0 * inverse;
  out[1] = (c * h - b * i) * inverse;
  out[2] = (b * f - c * e) * inverse;
  out[3] = co1 * inverse;
  out[4] = (a * i - c * g) * inverse;
  out[5] = (c * d - a * f) * inverse;
  out[6] = co2 * inverse;
  out[7] = (b * g - a * h) * inverse;
  out[8] = (a * e - b * d) * inverse;

  float transposed[9] = {out[0], out[3], out[6], out[1], out[4],
                         out[7], out[2], out[5], out[8]};
  memcpy(out, transposed, sizeof transposed);
}

static float determinant3(const float m[16]) {
  return m[0] * (m[5] * m[10] - m[6] * m[9]) - m[4] * (m[1] * m[10] - m[2] * m[9]) +
         m[8] * (m[1] * m[6] - m[2] * m[5]);
}

static int compare_opaque(const void *left, const void *right) {
  const Item *a = left, *b = right;
  if (a->draw->render_order != b->draw->render_order) {
    return a->draw->render_order < b->draw->render_order ? -1 : 1;
  }
  if (a->depth != b->depth) {
    return a->depth < b->depth ? -1 : 1;
  }
  return a->order < b->order ? -1 : a->order > b->order;
}

static int compare_transparent(const void *left, const void *right) {
  const Item *a = left, *b = right;
  if (a->draw->render_order != b->draw->render_order) {
    return a->draw->render_order < b->draw->render_order ? -1 : 1;
  }
  if (a->depth != b->depth) {
    return a->depth > b->depth ? -1 : 1;
  }
  return a->order < b->order ? -1 : a->order > b->order;
}

/* Alpha becomes a sample mask only where the canvas has samples to mask.
 * Blended materials already fade their own edges. */
static int covers(const Scene3d *scene, const Scene3dMaterial *m) {
  return scene->multisample && m->alpha_to_coverage && !m->transparent;
}

/* Covered samples of a solid material are opaque. Over a solid background the
 * mask must not leave its fraction in the canvas's own alpha. */
static void set_coverage(ThreeRenderer *r, const Scene3d *scene, int coverage) {
  if (r->coverage == coverage) {
    return;
  }
  r->coverage = coverage;
  if (coverage) {
    glEnable(GL_SAMPLE_ALPHA_TO_COVERAGE);
  } else {
    glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);
  }
  if (scene->has_background) {
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, coverage ? GL_FALSE : GL_TRUE);
  }
}

static void apply_state(ThreeRenderer *r, const Scene3dMaterial *m,
                        const float world[16]) {
  DrawState next = {m->side,     determinant3(world) < 0, m->depth_test, m->depth_write,
                    m->blending, m->transparent};
  if (r->state_valid && !memcmp(&r->state, &next, sizeof next)) {
    return;
  }
  r->state = next;
  r->state_valid = 1;
  if (m->side == Scene3dDoubleSide) {
    glDisable(GL_CULL_FACE);
  } else {
    glEnable(GL_CULL_FACE);
    glCullFace(m->side == Scene3dBackSide ? GL_FRONT : GL_BACK);
  }
  glFrontFace(next.clockwise ? GL_CW : GL_CCW);

  if (m->depth_test) {
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
  } else {
    glDisable(GL_DEPTH_TEST);
  }
  glDepthMask(m->depth_write ? GL_TRUE : GL_FALSE);

  if (m->blending == Scene3dNoBlending ||
      (m->blending == Scene3dNormalBlending && !m->transparent)) {
    glDisable(GL_BLEND);
  } else if (m->blending == Scene3dAdditiveBlending) {
    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
  } else {
    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE,
                        GL_ONE_MINUS_SRC_ALPHA);
  }
}

static void use_program(ThreeRenderer *r, GLuint program) {
  if (r->active_program != program) {
    glUseProgram(program);
    r->active_program = program;
  }
}

static void set_camera(const ThreeRenderer *r, const MatrixUniforms *u,
                       const Scene3d *scene) {
  glUniform2f(u->viewport, r->viewport[2], r->viewport[3]);
  glUniformMatrix4fv(u->view, 1, GL_FALSE, scene->view);
  glUniformMatrix4fv(u->projection, 1, GL_FALSE, scene->projection);
  glUniform3fv(u->camera, 1, scene->camera_position);
  glUniform1i(u->orthographic, scene->orthographic);
}

static void set_object_matrices(const MatrixUniforms *u, const Scene3d *scene,
                                const float world[16], int view_space_normals) {
  float model_view[16], normal[9];
  multiply(model_view, scene->view, world);
  normal_matrix(normal, view_space_normals ? model_view : world);
  glUniformMatrix4fv(u->model, 1, GL_FALSE, world);
  glUniformMatrix4fv(u->model_view, 1, GL_FALSE, model_view);
  glUniformMatrix3fv(u->normal, 1, GL_FALSE, normal);
}

static void set_lights(const StandardProgram *p, const Scene3d *scene) {
  int kinds[MAX_LIGHTS];
  float colors[MAX_LIGHTS * 3], grounds[MAX_LIGHTS * 3], positions[MAX_LIGHTS * 3],
      directions[MAX_LIGHTS * 3], params[MAX_LIGHTS * 4];
  int count = 0;
  float ambient[3] = {0, 0, 0};

  for (size_t i = 0; i < scene->light_count; i++) {
    const Scene3dLight *light = &scene->lights[i];
    if (light->kind == Scene3dLightAmbient) {
      for (int c = 0; c < 3; c++) {
        ambient[c] += light->color[c] * light->intensity;
      }
      continue;
    }
    if (count == MAX_LIGHTS - 1) {
      fail("a scene supports at most 15 non-ambient lights");
    }
    kinds[count] = light->kind;
    for (int c = 0; c < 3; c++) {
      colors[count * 3 + c] = light->color[c] * light->intensity;
      grounds[count * 3 + c] = light->ground[c] * light->intensity;
      positions[count * 3 + c] = light->position[c];
      directions[count * 3 + c] = light->direction[c];
    }
    params[count * 4] = light->distance;
    params[count * 4 + 1] = light->decay;
    params[count * 4 + 2] = light->cone_cos;
    params[count * 4 + 3] = light->penumbra_cos;
    count++;
  }
  /* Ambient was the last entry in the light loop. Add it after hemisphere
   * lights as before, including an explicit zero when the scene has none. */
  glUniform3fv(p->ambient_light, 1, ambient);
  glUniform1i(p->light_count, count);
  if (count) {
    glUniform1iv(p->light_kind, count, kinds);
    glUniform3fv(p->light_color, count, colors);
    glUniform3fv(p->light_ground, count, grounds);
    glUniform3fv(p->light_position, count, positions);
    glUniform3fv(p->light_direction, count, directions);
    glUniform4fv(p->light_params, count, params);
  }
}

/* Uniform values belong to a linked program and survive program switches.
 * Upload scene state on first use, including when only transparent items draw. */
static void set_standard_scene(const ThreeRenderer *r, const Scene3d *scene,
                               const StandardProgram *p) {
  set_camera(r, &p->matrices, scene);
  if (p->light_count >= 0) {
    set_lights(p, scene);
  }
  glUniform1i(p->output_srgb, scene->output_srgb);
  glUniform1i(p->map, 0);
  glUniform1i(p->skin_palette, 1);
  glUniform3fv(p->view_direction, 1, scene->camera_world + 8);
  if (scene->has_fog) {
    float color[4] = {scene->fog_color[0], scene->fog_color[1], scene->fog_color[2], 1};
    if (scene->output_srgb) {
      for (int i = 0; i < 3; i++) {
        float c = color[i];
        color[i] = c <= 0.0031308f ? c * 12.92f : powf(c, 0.41666f) * 1.055f - 0.055f;
      }
    }
    glUniform3fv(p->fog_color, 1, color);
    glUniform1f(p->fog_near, scene->fog_near);
    glUniform1f(p->fog_far, scene->fog_far);
  }
}

typedef struct {
  const AppImage *map_image;
  float alpha_test, dash_period;
  int lit, use_fog, tone_mapped, kind;
} StandardDraw;

static StandardDraw standard_draw(const Scene3d *scene, const Scene3dDraw *d,
                                  const ModelMaterial *model) {
  const Scene3dMaterial *m = d->material;
  const AppImage *map_image = model->color ? model->map : m->has_map ? &m->map : NULL;
  float alpha_test = model->alpha == 2 ? model->alpha_cutoff : m->alpha_test;
  /* The sign turns the same threshold into sample coverage. */
  if (covers(scene, m) && model->alpha != 2) {
    alpha_test = -alpha_test;
  }
  float dash_period = m->dash_size + m->gap_size;
  int lit = model->color ? !model->unlit
                         : m->kind == Scene3dMaterialLambert ||
                               m->kind == Scene3dMaterialStandard;
  int use_fog = m->fog && scene->has_fog;
  int tone_mapped = m->tone_mapped && scene->tone_mapping;
  int kind;
  if (model->palette) {
    /* A textured unlit mesh can interpolate just its UVs. Keep the shared
     * texture, alpha and output calculations in the fragment shader. */
    if (lit) {
      kind = SkinnedLambert;
    } else if (map_image && !model->vertex_colors && dash_period <= 0 &&
               d->primitive != Scene3dPointList && !use_fog && !tone_mapped) {
      kind = SkinnedBasicMap;
    } else {
      kind = SkinnedBasic;
    }
  } else if (!lit) {
    kind = RigidBasic;
  } else {
    /* Only omit the sampler and discard paths when neither can run. */
    kind = !map_image && alpha_test == 0 && dash_period <= 0 ? RigidLitSolid : RigidLit;
  }
  return (StandardDraw){map_image, alpha_test,  dash_period, lit,
                        use_fog,   tone_mapped, kind};
}

struct ThreePrograms {
  StandardProgram standard[StandardProgramCount];
};

unsigned three_renderer_missing_programs(const ThreeRenderer *r, const Scene3d *scene) {
  unsigned mask = 0;
  for (size_t i = 0; i < scene->draw_count; i++) {
    const Scene3dDraw *draw = &scene->draws[i];
    const Scene3dMaterial *m = draw->material;
    ModelMaterial model = model_material(m);
    if (!model.color &&
        (m->kind == Scene3dMaterialShader || m->kind == Scene3dMaterialRawShader)) {
      continue;
    }
    int kind = standard_draw(scene, draw, &model).kind;
    if (!r->standard[kind].program) {
      mask |= 1u << kind;
    }
  }
  return mask;
}

ThreePrograms *three_programs_compile(unsigned mask) {
  ThreePrograms *programs = calloc(1, sizeof *programs);
  if (!programs) {
    fail("cannot allocate the 3D programs");
  }
  for (int i = 0; i < StandardProgramCount; i++) {
    if (mask & (1u << i)) {
      create_standard(&programs->standard[i], i);
    }
  }
  return programs;
}

void three_renderer_take_programs(ThreeRenderer *r, ThreePrograms *programs) {
  for (int i = 0; i < StandardProgramCount; i++) {
    StandardProgram *p = &programs->standard[i];
    if (p->program) {
      if (r->standard[i].program) {
        glDeleteProgram(p->program);
      } else {
        r->standard[i] = *p;
      }
    }
  }
  free(programs);
}

static void draw_standard(ThreeRenderer *r, const Scene3d *scene, const Scene3dDraw *d,
                          const ModelMaterial *model, const float world[16]) {
  const Scene3dMaterial *m = d->material;
  StandardDraw params = standard_draw(scene, d, model);
  StandardProgram *p = &r->standard[params.kind];
  if (!p->program) {
    uint64_t shader_started = three_timing() ? timing_now() : 0;
    create_standard(p, params.kind);
    if (shader_started) {
      r->shader_ns += timing_now() - shader_started;
    }
  }
  use_program(r, p->program);
  int first = !p->scene_ready;
  if (first || memcmp(p->world, world, sizeof p->world)) {
    set_object_matrices(&p->matrices, scene, world, 0);
    memcpy(p->world, world, sizeof p->world);
  }
  if (!p->scene_ready) {
    set_standard_scene(r, scene, p);
    p->scene_ready = 1;
  }

  const float *color = model->color;
  float tinted[3];
  if (!color) {
    for (int i = 0; i < 3; i++) {
      tinted[i] = m->color[i] * d->tint[i];
    }
    color = tinted;
  }
  glUniform3fv(p->diffuse, 1, color);
  /* A run of meshes often changes only diffuse color and transform. Uniforms
   * belong to the linked program, so switching programs preserves this cache. */
  MaterialValues v = {.opacity = model->color ? model->color[3] : m->opacity,
                      .alpha_test = params.alpha_test,
                      .blink = model->blink,
                      .model_opacity = model->fade_group ? m->opacity : 1,
                      .model_alpha = model->alpha};
  if (params.lit) {
    for (int i = 0; i < 3; i++) {
      v.emissive[i] = m->emissive[i] * m->emissive_intensity;
    }
    v.roughness = m->roughness;
    v.metalness = m->metalness;
    v.standard_material = m->kind == Scene3dMaterialStandard;
  }
  if (params.kind != SkinnedBasicMap) {
    v.vertex_colors = model->color ? model->vertex_colors : m->vertex_colors;
    v.tone_mapped = params.tone_mapped;
    /* Perspective attenuation uses half the drawing height as reference. */
    float sampling = scene->height > 0 ? r->viewport[3] / (float)scene->height : 1;
    int attenuate = m->size_attenuation && !scene->orthographic;
    v.point_size = attenuate ? m->size : m->size * sampling;
    v.point_scale = attenuate ? r->viewport[3] * .5f : 0;
    v.point_map = d->primitive == Scene3dPointList;
    v.dash[0] = m->dash_scale;
    v.dash[1] = m->dash_size;
    v.dash[2] = params.dash_period;
    v.use_fog = params.use_fog;
  }
  if (first || memcmp(&p->values, &v, sizeof v)) {
    p->values = v;
    glUniform1f(p->opacity, v.opacity);
    if (params.lit) {
      glUniform3fv(p->emissive, 1, v.emissive);
      glUniform1f(p->roughness, v.roughness);
      glUniform1f(p->metalness, v.metalness);
      if (!model->palette) {
        glUniform1i(p->standard_material, v.standard_material);
      }
    }
    glUniform1f(p->alpha_test, v.alpha_test);
    glUniform1f(p->blink, v.blink);
    glUniform1f(p->model_opacity, v.model_opacity);
    glUniform1i(p->model_alpha, v.model_alpha);
    if (params.kind != SkinnedBasicMap) {
      glUniform1i(p->vertex_colors, v.vertex_colors);
      glUniform1i(p->tone_mapped, v.tone_mapped);
      glUniform1f(p->point_size, v.point_size);
      glUniform1f(p->point_scale, v.point_scale);
      glUniform1i(p->point_map, v.point_map);
      glUniform3fv(p->dash, 1, v.dash);
      glUniform1i(p->use_fog, v.use_fog);
    }
  }

  if (model->palette) {
    use_skin_palette(r, model);
  }
  glActiveTexture(GL_TEXTURE0);
  GLuint map = params.map_image ? texture(r, params.map_image, scene->output_srgb) : 0;
  if (model->map && !map) {
    fail("cannot decode glTF base texture");
  }
  glBindTexture(GL_TEXTURE_2D, map);
  if (p->has_map >= 0 && (first || p->mapped != (map != 0))) {
    p->mapped = map != 0;
    glUniform1i(p->has_map, p->mapped);
  }
}

/* Reflection is fixed for the lifetime of a linked program. Cache by exact
 * name, since materials can change order or address individual array elements. */
static UniformBinding uniform_binding(ShaderProgram *s, const char *name) {
  for (size_t i = 0; i < s->binding_count; i++) {
    if (!strcmp(s->bindings[i].name, name)) {
      return s->bindings[i];
    }
  }
  UniformBinding binding = {.location = glGetUniformLocation(s->program, name)};
  if (binding.location >= 0) {
    GLuint index = GL_INVALID_INDEX;
    glGetUniformIndices(s->program, 1, &name, &index);
    if (index != GL_INVALID_INDEX) {
      GLint size;
      char ignored[8];
      glGetActiveUniform(s->program, index, sizeof ignored, NULL, &size, &binding.type,
                         ignored);
    }
  }
  if (s->binding_count < sizeof s->bindings / sizeof *s->bindings &&
      strlen(name) < sizeof binding.name) {
    strcpy(binding.name, name);
    s->bindings[s->binding_count++] = binding;
  }
  return binding;
}

static void set_shader_uniforms(ThreeRenderer *r, ShaderProgram *s,
                                const Scene3dMaterial *m) {
  int unit = 0;
  for (size_t i = 0; i < m->uniform_count; i++) {
    const Scene3dUniform *u = &m->uniforms[i];
    UniformBinding binding = uniform_binding(s, u->name);
    GLint location = binding.location;
    if (location < 0) {
      continue;
    }
    /* Shader materials may override built-ins. Restore the scene defaults
     * before the next draw using this program, even across material switches. */
    const MatrixUniforms *matrices = &s->matrices;
    if (location == matrices->viewport || location == matrices->view ||
        location == matrices->projection || location == matrices->camera ||
        location == matrices->orthographic || location == s->output_srgb) {
      s->scene_ready = 0;
    }
    if (u->type == Scene3dUniformTexture) {
      /* Uploading a new texture binds it on the active unit. */
      glActiveTexture(GL_TEXTURE0 + unit);
      GLuint name = texture(r, &u->image, 0);
      glBindTexture(GL_TEXTURE_2D, name);
      glUniform1i(location, unit++);
      continue;
    }

    GLenum type = binding.type;
    if (!type) {
      continue;
    }
    int expected = type == GL_FLOAT_VEC2   ? 2
                   : type == GL_FLOAT_VEC3 ? 3
                   : type == GL_FLOAT_VEC4 ? 4
                   : type == GL_FLOAT_MAT3 ? 9
                   : type == GL_FLOAT_MAT4 ? 16
                                           : 1;
    if (expected != u->count) {
      fprintf(stderr, "three: uniform %s needs %d numbers, got %d\n", u->name, expected,
              u->count);
      exit(1);
    }
    switch (type) {
    case GL_FLOAT:
      glUniform1f(location, u->values[0]);
      break;
    case GL_INT:
    case GL_BOOL:
      glUniform1i(location, (GLint)u->values[0]);
      break;
    case GL_FLOAT_VEC2:
      glUniform2fv(location, 1, u->values);
      break;
    case GL_FLOAT_VEC3:
      glUniform3fv(location, 1, u->values);
      break;
    case GL_FLOAT_VEC4:
      glUniform4fv(location, 1, u->values);
      break;
    case GL_FLOAT_MAT3:
      glUniformMatrix3fv(location, 1, GL_FALSE, u->values);
      break;
    case GL_FLOAT_MAT4:
      glUniformMatrix4fv(location, 1, GL_FALSE, u->values);
      break;
    default:
      fprintf(stderr, "three: uniform %s has an unsupported GLSL type\n", u->name);
      exit(1);
    }
  }
}

static GLenum draw_mode(int primitive) {
  switch (primitive) {
  case Scene3dLineList:
    return GL_LINES;
  case Scene3dLineStrip:
    return GL_LINE_STRIP;
  case Scene3dLineRing:
    return GL_LINE_LOOP;
  case Scene3dPointList:
    return GL_POINTS;
  default:
    return GL_TRIANGLES;
  }
}

/* Width in canvas pixels, limited to what the driver can rasterize. */
static void set_line_width(const ThreeRenderer *r, const Scene3d *scene, float width) {
  GLfloat range[2] = {1, 1};
  glGetFloatv(GL_ALIASED_LINE_WIDTH_RANGE, range);
  float sampling = scene->height > 0 ? r->viewport[3] / (float)scene->height : 1;
  float samples = width * sampling;
  glLineWidth(samples < range[0] ? range[0] : samples > range[1] ? range[1] : samples);
}

static void draw_item(ThreeRenderer *r, const Scene3d *scene, const Scene3dDraw *d) {
  const Scene3dMaterial *m = d->material;
  ModelMaterial model = model_material(m);
  GeometryBuffer *g =
      geometry_buffer(r, d->geometry, model.vertices, model.blink_vertices);
  float transformed[16];
  const float *world = d->world;
  if (model.node_matrix) {
    multiply(transformed, d->world, model.node_matrix);
    world = transformed;
  }
  apply_state(r, m, world);

  if (!model.color &&
      (m->kind == Scene3dMaterialShader || m->kind == Scene3dMaterialRawShader)) {
    ShaderProgram *s = shader_program(r, m);
    use_program(r, s->program);
    if (!s->scene_ready) {
      set_camera(r, &s->matrices, scene);
      glUniform1i(s->output_srgb, scene->output_srgb);
      s->scene_ready = 1;
    }
    set_object_matrices(&s->matrices, scene, d->world, 1);
    glUniform1i(s->tone_mapping, m->tone_mapped && scene->tone_mapping);
    set_shader_uniforms(r, s, m);
  } else {
    draw_standard(r, scene, d, &model, world);
  }

  if (r->active_array != g->array) {
    r->active_array = g->array;
    glBindVertexArray(g->array);
    if (!g->has_normal) {
      glVertexAttrib3f(AttributeNormal, 0, 0, 1);
    }
    if (!g->has_uv) {
      glVertexAttrib2f(AttributeUv, 0, 0);
    }
    if (!g->has_color) {
      glVertexAttrib3f(AttributeColor, 1, 1, 1);
    }
  }
  GLenum mode = draw_mode(d->primitive);
  if (mode == GL_LINES || mode == GL_LINE_STRIP || mode == GL_LINE_LOOP) {
    set_line_width(r, scene, m->line_width);
  }
  if (m->has_fragment_bounds) {
    /* Clip raster work without changing interpolation, derivatives or the
     * sample grid. Round outwards at the actual framebuffer resolution. */
    const float *b = m->fragment_bounds;
    int w = r->viewport[2], h = r->viewport[3];
    int x = (int)floor((double)b[0] * w), y = (int)floor((double)b[1] * h);
    int right = (int)ceil((double)b[2] * w), top = (int)ceil((double)b[3] * h);
    if (b[0] >= b[2] || b[1] >= b[3]) {
      return;
    }
    glEnable(GL_SCISSOR_TEST);
    glScissor(r->viewport[0] + x, r->viewport[1] + y, right - x, top - y);
  }
  if (g->index_type) {
    glDrawElements(mode, g->count, g->index_type, NULL);
  } else {
    glDrawArrays(mode, 0, g->count);
  }
  if (m->has_fragment_bounds) {
    glDisable(GL_SCISSOR_TEST);
  }
}

void three_renderer_draw(ThreeRenderer *r, const Scene3d *scene) {
  GLint bounds[4];
  glGetIntegerv(GL_VIEWPORT, bounds);
  r->viewport[0] = bounds[0];
  r->viewport[1] = bounds[1];
  three_renderer_draw_viewport(r, scene, bounds[2], bounds[3]);
  r->viewport[0] = r->viewport[1] = 0;
}

void three_renderer_draw_viewport(ThreeRenderer *r, const Scene3d *scene, int width,
                                  int height) {
  r->frame++;
  /* The compositor and other canvases share this context between scenes. */
  r->state_valid = 0;
  r->active_array = 0;
  for (int i = 0; i < StandardProgramCount; i++) {
    r->standard[i].scene_ready = 0;
  }
  r->viewport[2] = width;
  r->viewport[3] = height;
  glDisable(GL_DITHER);
  glDepthMask(GL_TRUE);
  if (scene->has_background) {
    float color[4] = {scene->background[0], scene->background[1], scene->background[2],
                      1};
    if (scene->output_srgb) {
      for (int i = 0; i < 3; i++) {
        float c = color[i];
        color[i] = c <= 0.0031308f ? c * 12.92f : powf(c, 0.41666f) * 1.055f - 0.055f;
      }
    }
    glClearColor(color[0], color[1], color[2], 1);
  } else {
    glClearColor(0, 0, 0, 0);
  }
  glClearDepthf(1);
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

  Item *opaque = calloc(scene->draw_count ? scene->draw_count : 1, sizeof *opaque);
  Item *transparent =
      calloc(scene->draw_count ? scene->draw_count : 1, sizeof *transparent);
  if (!opaque || !transparent) {
    fail("out of memory");
  }
  float view_projection[16];
  multiply(view_projection, scene->projection, scene->view);
  size_t opaque_count = 0, transparent_count = 0;
  for (size_t i = 0; i < scene->draw_count; i++) {
    const Scene3dDraw *d = &scene->draws[i];
    const float *w = d->world;
    const float *m = view_projection;
    float x = w[12], y = w[13], z = w[14];
    float clip_z = m[2] * x + m[6] * y + m[10] * z + m[14];
    float clip_w = m[3] * x + m[7] * y + m[11] * z + m[15];
    Item item = {d, clip_w != 0 ? clip_z / clip_w : clip_z, i, 0};
    if (d->material->transparent) {
      if (d->material->opacity < 1) {
        item.fade_group = model_material(d->material).fade_group;
        if (item.fade_group && !d->material->opacity) {
          continue;
        }
      }
      transparent[transparent_count++] = item;
    } else {
      opaque[opaque_count++] = item;
    }
  }
  qsort(opaque, opaque_count, sizeof *opaque, compare_opaque);
  qsort(transparent, transparent_count, sizeof *transparent, compare_transparent);

  for (size_t i = 0; i < opaque_count; i++) {
    set_coverage(r, scene, covers(scene, opaque[i].draw->material));
    draw_item(r, scene, opaque[i].draw);
  }
  set_coverage(r, scene, 0);
  for (size_t i = 0; i < transparent_count;) {
    size_t end = i + 1;
    float group = transparent[i].fade_group;
    if (group) {
      /* Model primitives share a transform and stay adjacent in scene order.
       * Resolve solid surfaces and cutouts before blending over the scene.
       * Authored BLEND layers never occlude the surfaces behind them. */
      while (end < transparent_count && transparent[end].fade_group == group) {
        end++;
      }
      glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
      for (size_t j = i; j < end; j++) {
        if (transparent[j].draw->material->depth_write) {
          draw_item(r, scene, transparent[j].draw);
        }
      }
      glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    }
    for (; i < end; i++) {
      draw_item(r, scene, transparent[i].draw);
    }
  }
  free(opaque);
  free(transparent);

  glBindVertexArray(0);
  glUseProgram(0);
  r->active_program = 0;
  glDepthMask(GL_TRUE);
  glDisable(GL_BLEND);
  prune(r, 0);
  if (three_timing() && (r->shader_ns || r->upload_ns || r->decode_ns)) {
    fprintf(stderr, "ZX_THREE\tshader=%llu\tupload=%llu\tdecode=%llu\n",
            (unsigned long long)r->shader_ns, (unsigned long long)r->upload_ns,
            (unsigned long long)r->decode_ns);
    r->shader_ns = r->upload_ns = r->decode_ns = 0;
  }
}

static int texture_ready(ThreeRenderer *r, const AppImage *image, int srgb) {
  Texture *t = begin_texture(r, image, srgb);
  return !t || !t->pixels;
}

int three_renderer_ready(ThreeRenderer *r, const Scene3d *scene) {
  int ready = 1;
  for (size_t i = 0; i < scene->draw_count; i++) {
    const Scene3dMaterial *m = scene->draws[i].material;
    ModelMaterial model = model_material(m);
    const AppImage *map = model.color ? model.map : m->has_map ? &m->map : NULL;
    if (model.color ||
        (m->kind != Scene3dMaterialShader && m->kind != Scene3dMaterialRawShader)) {
      ready &= !map || texture_ready(r, map, scene->output_srgb);
      continue;
    }
    for (size_t j = 0; j < m->uniform_count; j++) {
      const Scene3dUniform *u = &m->uniforms[j];
      ready &= u->type != Scene3dUniformTexture || texture_ready(r, &u->image, 0);
    }
  }
  return ready;
}

int three_renderer_step(ThreeRenderer *r) {
  for (Texture *t = r->textures; t; t = t->next) {
    if (t->pixels) {
      step_texture(r, t);
      return 1;
    }
  }
  return 0;
}

void three_renderer_pictures(ThreeRenderer *r, ThreePictures pictures) {
  r->pictures = pictures;
}

/* Programs stay: few bytes, and linking them again takes long. */
void three_renderer_trim(ThreeRenderer *r) {
  for (SkinPalette *p = r->palettes; p; p = p->next) {
    p->last_used = r->frame - CACHE_FRAMES - 1;
  }
  for (GeometryBuffer *b = r->geometries; b; b = b->next) {
    b->last_used = r->frame - CACHE_FRAMES - 1;
  }
  prune(r, 0);
}

void three_renderer_destroy(ThreeRenderer *r) {
  if (!r) {
    return;
  }
  r->frame += CACHE_FRAMES + 1;
  for (GeometryBuffer *b = r->geometries; b; b = b->next) {
    b->last_used = 0;
  }
  for (Texture *t = r->textures; t; t = t->next) {
    t->last_used = 0;
  }
  for (ShaderProgram *p = r->shaders; p; p = p->next) {
    p->last_used = 0;
  }
  prune(r, 1);
  for (int i = 0; i < StandardProgramCount; i++) {
    if (r->standard[i].program) {
      glDeleteProgram(r->standard[i].program);
    }
  }
  free(r->joint_rows);
  free(r);
}
