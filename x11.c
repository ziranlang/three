#include <GLES3/gl3.h>

#include "platform/gpu/three_snapshot.h"
#include "platform/x11/images.h"
#include "platform/x11/scene3d.h"
#include "surface.h"

static GpuThreeCache *cache;
static ThreeSurface *surface;

static void *retain(const AppImage *image) {
  if (!cache) {
    cache = gpu_three_cache_create(x11_image_pixels);
    if (!cache) {
      return NULL;
    }
  }
  return gpu_three_frame(cache, image->scene3d);
}

static void release(void *frame) {
  gpu_three_frame_release(frame);
}

static int draw(void *frame, unsigned framebuffer, int width, int height) {
  if (!gpu_three_frame_usable(frame)) {
    three_surface_empty(framebuffer);
    return glGetError() == GL_NO_ERROR;
  }
  if (!surface) {
    surface = three_surface_create(gpu_three_picture_take);
    three_surface_pictures(surface, (ThreePictures){.wanted = gpu_three_picture_wanted,
                                                    .gone = gpu_three_picture_gone});
  }
  three_surface_draw_frame(surface, gpu_three_frame_scene(frame),
                           gpu_three_frame_serial(frame), framebuffer, width, height);
  return glGetError() == GL_NO_ERROR;
}

static void close_renderer(void) {
  three_surface_destroy(surface);
  surface = NULL;
}

static void dispose(void) {
  gpu_three_cache_destroy(cache);
  cache = NULL;
}

void x11_scene3d_prepare(void) {
  static const X11Three three = {retain, release, draw, close_renderer, dispose};
  x11_scene3d_host(&three);
}
