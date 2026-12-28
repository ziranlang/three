/* Link renderer.c with -Wl,--wrap,glBufferData -lEGL -lGLESv2 -lm.
 * Add -DTRACK_STATE -Wl,--wrap,glDepthFunc,--wrap,glUniform1f,--wrap,glFrontFace
 * to check state reuse across draws and invalidation on mirror and frame changes.
 * Add -DTRACK_PALETTES -Wl,--wrap,glTexImage2D,--wrap,glTexSubImage2D
 * to count allocations and pose updates across depth and color passes. */
#include "model.h"
#include "renderer.h"
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <assert.h>
#include <stdlib.h>
#include <string.h>

#ifdef TRACK_STATE
static int depths, scalars, windings;
void __real_glDepthFunc(GLenum);
void __wrap_glDepthFunc(GLenum func) {
  depths++;
  __real_glDepthFunc(func);
}
void __real_glFrontFace(GLenum);
void __wrap_glFrontFace(GLenum face) {
  windings++;
  __real_glFrontFace(face);
}
void __real_glUniform1f(GLint, GLfloat);
void __wrap_glUniform1f(GLint location, GLfloat value) {
  scalars++;
  __real_glUniform1f(location, value);
}
#endif

#ifdef TRACK_PALETTES
static int allocations, updates;
void __real_glTexImage2D(GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum,
                         GLenum, const void *);
void __wrap_glTexImage2D(GLenum target, GLint level, GLint internal, GLsizei width,
                         GLsizei height, GLint border, GLenum format, GLenum type,
                         const void *data) {
  allocations++;
  __real_glTexImage2D(target, level, internal, width, height, border, format, type, data);
}
void __real_glTexSubImage2D(GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum,
                            GLenum, const void *);
void __wrap_glTexSubImage2D(GLenum target, GLint level, GLint x, GLint y, GLsizei width,
                            GLsizei height, GLenum format, GLenum type, const void *data) {
  updates++;
  __real_glTexSubImage2D(target, level, x, y, width, height, format, type, data);
}
#endif

static int uploads;
void __real_glBufferData(GLenum, GLsizeiptr, const void *, GLenum);

void __wrap_glBufferData(GLenum target, GLsizeiptr size, const void *data,
                         GLenum usage) {
  if (target == GL_ELEMENT_ARRAY_BUFFER) {
    assert(size == 3 * sizeof(uint16_t));
  }
  uploads++;
  __real_glBufferData(target, size, data, usage);
}

static void pixel(ThreeRenderer *renderer, Scene3d *scene, int red, int green,
                  int blue) {
  three_renderer_draw(renderer, scene);
  unsigned char rgba[4];
  glReadPixels(8, 8, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
  assert(glGetError() == GL_NO_ERROR);
  assert(abs(rgba[0] - red) <= 1 && abs(rgba[1] - green) <= 1 &&
         abs(rgba[2] - blue) <= 1);
}

int main(void) {
  EGLDisplay display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
  EGLConfig config;
  EGLint count;
  const EGLint wanted[] = {EGL_RENDERABLE_TYPE,
                           EGL_OPENGL_ES3_BIT,
                           EGL_SURFACE_TYPE,
                           EGL_PBUFFER_BIT,
                           EGL_RED_SIZE,
                           8,
                           EGL_GREEN_SIZE,
                           8,
                           EGL_BLUE_SIZE,
                           8,
                           EGL_DEPTH_SIZE,
                           16,
                           EGL_NONE};
  assert(eglInitialize(display, NULL, NULL));
  assert(eglChooseConfig(display, wanted, &config, 1, &count) && count);
  EGLContext context =
      eglCreateContext(display, config, EGL_NO_CONTEXT,
                       (EGLint[]){EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE});
  EGLSurface surface = eglCreatePbufferSurface(
      display, config, (EGLint[]){EGL_WIDTH, 16, EGL_HEIGHT, 16, EGL_NONE});
  assert(eglMakeCurrent(display, surface, surface, context));
  const float identity[] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
  float positions[] = {-1, -1, 0, 1, -1, 0, 0, 1, 0};
  ThreeSkinVertex skin[3] = {0};
  ThreeBlinkVertex blink[3] = {0};
  for (int i = 0; i < 3; i++) {
    skin[i].weights[0] = 1;
    blink[i].position[0] = 1;
  }
  /* Exercise a non-contiguous blend. */
  skin[1].weights[0] = skin[1].weights[2] = .5f;
  uint32_t indices[] = {0, 1, 2};
  Scene3dGeometry geometry = {.key = 1, .positions = positions, .vertex_count = 3,
                              .indices = indices, .index_count = 3};
  Scene3dUniform uniforms[] = {
      {.name = "baseColor", .count = 4, .values = {1, 0, 0, 1}},
      {.name = "alphaMode", .count = 1, .values = {1}},
      {.name = "unlit", .count = 1, .values = {1}},
      {.name = "fadeGroup", .count = 1, .values = {1}},
      {.name = "jointPalette",
       .type = Scene3dUniformTexture,
       .image = {.resource = -1,
                 .bytes = (const unsigned char *)identity,
                 .length = sizeof identity,
                 .mime = THREE_MODEL_PALETTE}},
      {.name = "jointAttributes",
       .type = Scene3dUniformTexture,
       .image = {.resource = -2,
                 .bytes = (const unsigned char *)skin,
                 .length = sizeof skin,
                 .mime = THREE_MODEL_VERTICES}},
      {.name = "blinkAttributes",
       .type = Scene3dUniformTexture,
       .image = {.resource = -3,
                 .bytes = (const unsigned char *)blink,
                 .length = sizeof blink,
                 .mime = THREE_MODEL_BLINK}},
      {.name = "blink", .count = 1}};
  Scene3dMaterial front = {.kind = Scene3dMaterialShader,
                           .vertex_shader = THREE_MODEL_MATERIAL,
                           .uniforms = uniforms,
                           .uniform_count = 8,
                           .transparent = 1,
                           .opacity = .5f,
                           .depth_write = 1,
                           .depth_test = 1,
                           .blending = Scene3dNormalBlending};
  Scene3dUniform rear_uniforms[7];
  memcpy(rear_uniforms, uniforms, sizeof rear_uniforms);
  rear_uniforms[0].values[0] = 0;
  rear_uniforms[0].values[1] = 1;
  Scene3dMaterial rear = front;
  rear.uniforms = rear_uniforms;
  rear_uniforms[6] = (Scene3dUniform){.name = "poseRevision", .count = 1};
  rear.uniform_count = 7;
  Scene3dDraw draws[2] = {
      {.geometry = &geometry, .material = &rear, .primitive = Scene3dTriangles},
      {.geometry = &geometry, .material = &front, .primitive = Scene3dTriangles}};
  Scene3d scene = {.width = 16,
                   .height = 16,
                   .draws = draws,
                   .draw_count = 2,
                   .has_background = 1,
                   .background = {0, 0, 1}};
  memcpy(scene.view, identity, sizeof identity);
  memcpy(scene.projection, identity, sizeof identity);
  memcpy(draws[0].world, identity, sizeof identity);
  memcpy(draws[1].world, identity, sizeof identity);
  /* Equal sort depths, but the green surface lies behind the red one. */
  float rear_palette[16];
  memcpy(rear_palette, identity, sizeof identity);
  rear_palette[14] = .5f;
  rear_uniforms[4].image.resource = -4;
  rear_uniforms[4].image.bytes = (const unsigned char *)rear_palette;
  ThreeRenderer *renderer = three_renderer_create(NULL);
  pixel(renderer, &scene, 128, 0, 128);
#ifdef TRACK_STATE
  /* Two depth draws and two color draws share the same scalar settings.
   * Their colors and joint palettes still differ. */
  assert(depths == 1 && windings == 1 && scalars > 0);
  int one_material = scalars;
  glDisable(GL_DEPTH_TEST);
  glFrontFace(GL_CW);
  depths = scalars = windings = 0;
  pixel(renderer, &scene, 128, 0, 128);
  assert(glIsEnabled(GL_DEPTH_TEST));
  assert(depths == 1 && windings == 1 && scalars == one_material);
  draws[1].world[0] = -1;
  windings = 0;
  pixel(renderer, &scene, 128, 0, 128);
  assert(windings == 4);
  draws[1].world[0] = 1;
  front.opacity = .25f;
  scalars = 0;
  pixel(renderer, &scene, 64, 0, 191);
  assert(scalars > one_material);
  front.opacity = .5f;
#endif
  /* A clip on the front mesh applies to depth and color alike. At 16px,
   * 0.5 ends before pixel 8 and 0.51 rounds outward to include it. */
  front.has_fragment_bounds = 1;
  front.fragment_bounds[2] = .5f;
  front.fragment_bounds[3] = 1;
  pixel(renderer, &scene, 0, 128, 128);
  assert(!glIsEnabled(GL_SCISSOR_TEST));
  front.fragment_bounds[2] = .51f;
  pixel(renderer, &scene, 128, 0, 128);
  front.fragment_bounds[0] = .51f;
  pixel(renderer, &scene, 0, 128, 128);
  front.has_fragment_bounds = 0;
  pixel(renderer, &scene, 128, 0, 128);
  int first = uploads;
  uniforms[7].values[0] = 1;
  pixel(renderer, &scene, 0, 128, 128);
  uniforms[7].values[0] = 0;
  pixel(renderer, &scene, 128, 0, 128);
  assert(first && uploads == first);
#ifdef TRACK_PALETTES
  assert(allocations == 2 && updates == 0);
#endif
  rear_palette[14] = -.5f;
  rear_uniforms[6].values[0] = 1;
  pixel(renderer, &scene, 0, 128, 128);
  assert(uploads == first);
#ifdef TRACK_PALETTES
  assert(allocations == 2 && updates == 1);
#endif
  three_renderer_trim(renderer);
  pixel(renderer, &scene, 0, 128, 128);
  assert(uploads == 2 * first);
#ifdef TRACK_PALETTES
  assert(allocations == 4 && updates == 1);
#endif
  front.opacity = rear.opacity = 0;
  pixel(renderer, &scene, 0, 0, 255);
  three_renderer_destroy(renderer);
  eglTerminate(display);
}
