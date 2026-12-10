/* Shared offscreen GLES frame, extracted from the X11 host. */
#include "surface.h"
#include <GLES3/gl3.h>
#include <stdio.h>
#include <stdlib.h>

struct ThreeSurface {
  ThreeRenderer *renderer;
  GLuint sample_framebuffer, resolve_framebuffer;
  GLuint sample_color, sample_depth, resolve_color;
  int width, height, samples;
  unsigned char *pixels;
  size_t pixel_capacity;
};

static void fail(const char *message) {
  fprintf(stderr, "three: %s\n", message);
  exit(1);
}

ThreeSurface *three_surface_create(ThreeImageDecoder decode) {
  ThreeSurface *surface = calloc(1, sizeof *surface);
  if (!surface) {
    fail("cannot allocate the 3D surface");
  }

  GLint samples = 0;
  glGetIntegerv(GL_MAX_SAMPLES, &samples);
  surface->samples = samples < 4 ? samples : 4;
  surface->renderer = three_renderer_create(decode);
  return surface;
}

static void resize_framebuffers(ThreeSurface *surface, int width, int height) {
  if (width == surface->width && height == surface->height) {
    return;
  }
  if (surface->sample_framebuffer) {
    glDeleteFramebuffers(1, &surface->sample_framebuffer);
    glDeleteFramebuffers(1, &surface->resolve_framebuffer);
    GLuint renderbuffers[] = {surface->sample_color, surface->sample_depth,
                              surface->resolve_color};
    glDeleteRenderbuffers(3, renderbuffers);
  }

  GLint limit = 0;
  glGetIntegerv(GL_MAX_RENDERBUFFER_SIZE, &limit);
  if (width > limit || height > limit) {
    fail("the 3D canvas exceeds the shared sampling surface limit");
  }
  glGenRenderbuffers(1, &surface->sample_color);
  glBindRenderbuffer(GL_RENDERBUFFER, surface->sample_color);
  glRenderbufferStorageMultisample(GL_RENDERBUFFER, surface->samples, GL_RGBA8, width,
                                   height);
  glGenRenderbuffers(1, &surface->sample_depth);
  glBindRenderbuffer(GL_RENDERBUFFER, surface->sample_depth);
  glRenderbufferStorageMultisample(GL_RENDERBUFFER, surface->samples,
                                   GL_DEPTH_COMPONENT24, width, height);
  glGenFramebuffers(1, &surface->sample_framebuffer);
  glBindFramebuffer(GL_FRAMEBUFFER, surface->sample_framebuffer);
  glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER,
                            surface->sample_color);
  glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER,
                            surface->sample_depth);
  if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
    fail("the sampled 3D framebuffer is incomplete");
  }

  glGenRenderbuffers(1, &surface->resolve_color);
  glBindRenderbuffer(GL_RENDERBUFFER, surface->resolve_color);
  glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, width, height);
  glGenFramebuffers(1, &surface->resolve_framebuffer);
  glBindFramebuffer(GL_FRAMEBUFFER, surface->resolve_framebuffer);
  glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER,
                            surface->resolve_color);
  if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
    fail("the 3D resolve framebuffer is incomplete");
  }
  surface->width = width;
  surface->height = height;
}

void three_surface_destroy(ThreeSurface *surface) {
  if (!surface) {
    return;
  }
  three_renderer_destroy(surface->renderer);
  glDeleteFramebuffers(1, &surface->sample_framebuffer);
  glDeleteFramebuffers(1, &surface->resolve_framebuffer);
  GLuint buffers[] = {surface->sample_color, surface->sample_depth,
                      surface->resolve_color};
  glDeleteRenderbuffers(3, buffers);
  free(surface->pixels);
  free(surface);
}

void three_surface_draw(ThreeSurface *surface, const Scene3d *scene) {
  int width = scene->width, height = scene->height;
  if (width <= 0 || height <= 0) {
    fail("3D surface dimensions must be positive");
  }
  resize_framebuffers(surface, width, height);
  glBindFramebuffer(GL_FRAMEBUFFER, surface->sample_framebuffer);
  glViewport(0, 0, width, height);
  three_renderer_draw(surface->renderer, scene);
  glBindFramebuffer(GL_READ_FRAMEBUFFER, surface->sample_framebuffer);
  glBindFramebuffer(GL_DRAW_FRAMEBUFFER, surface->resolve_framebuffer);
  glBlitFramebuffer(0, 0, width, height, 0, 0, width, height, GL_COLOR_BUFFER_BIT,
                    GL_NEAREST);
  glBindFramebuffer(GL_READ_FRAMEBUFFER, surface->resolve_framebuffer);
}

const unsigned char *three_surface_pixels(ThreeSurface *surface) {
  size_t size = (size_t)surface->width * surface->height * 4;
  if (size > surface->pixel_capacity) {
    unsigned char *pixels = realloc(surface->pixels, size);
    if (!pixels) {
      fail("cannot allocate 3D frame pixels");
    }
    surface->pixels = pixels;
    surface->pixel_capacity = size;
  }
  glBindFramebuffer(GL_READ_FRAMEBUFFER, surface->resolve_framebuffer);
  glPixelStorei(GL_PACK_ALIGNMENT, 1);
  glReadPixels(0, 0, surface->width, surface->height, GL_RGBA, GL_UNSIGNED_BYTE,
               surface->pixels);
  return surface->pixels;
}

void three_surface_present(ThreeSurface *surface) {
  glBindFramebuffer(GL_READ_FRAMEBUFFER, surface->resolve_framebuffer);
  glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
  glBlitFramebuffer(0, 0, surface->width, surface->height, 0, 0, surface->width,
                    surface->height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
}
