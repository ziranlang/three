/* Shared GLES 3/WebGL 2 frame with a 2x2 sample grid, or with multisampled edges
 * when the canvas asks for them. */
#include "surface.h"
#include <GLES3/gl3.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>

/* A frame drawn lately, with its picture from the second time on. */
typedef struct {
  uint64_t serial, used;
  int width, height;
  GLuint framebuffer, color;
} Still;

enum { STILLS = 8, STILL_PIXELS = 1 << 20 };

struct ThreeSurface {
  ThreeRenderer *renderer;
  GLuint sample_framebuffer, resolve_framebuffer;
  GLuint sample_color, sample_depth, resolve_color;
  int width, height, scale, samples;
  unsigned char *pixels;
  size_t pixel_capacity;
  Still stills[STILLS];
  uint64_t draws;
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

  surface->renderer = three_renderer_create(decode);
  return surface;
}

static void resize_framebuffers(ThreeSurface *surface, int width, int height, int scale,
                                int samples) {
  if (width == surface->width && height == surface->height && scale == surface->scale &&
      samples == surface->samples) {
    return;
  }
  if (surface->sample_framebuffer) {
    glDeleteFramebuffers(1, &surface->sample_framebuffer);
    glDeleteFramebuffers(1, &surface->resolve_framebuffer);
    GLuint renderbuffers[] = {surface->sample_color, surface->sample_depth,
                              surface->resolve_color};
    glDeleteRenderbuffers(3, renderbuffers);
    surface->resolve_framebuffer = surface->resolve_color = 0;
  }

  GLint limit = 0;
  glGetIntegerv(GL_MAX_RENDERBUFFER_SIZE, &limit);
  if (width > limit / scale || height > limit / scale) {
    fail("the 3D canvas exceeds the shared sampling surface limit");
  }
  glGenRenderbuffers(1, &surface->sample_color);
  glBindRenderbuffer(GL_RENDERBUFFER, surface->sample_color);
  glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_RGBA8, width * scale,
                                   height * scale);
  glGenRenderbuffers(1, &surface->sample_depth);
  glBindRenderbuffer(GL_RENDERBUFFER, surface->sample_depth);
  glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_DEPTH_COMPONENT24,
                                   width * scale, height * scale);
  glGenFramebuffers(1, &surface->sample_framebuffer);
  glBindFramebuffer(GL_FRAMEBUFFER, surface->sample_framebuffer);
  glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER,
                            surface->sample_color);
  glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER,
                            surface->sample_depth);
  if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
    fail("the sampled 3D framebuffer is incomplete");
  }

  surface->scale = scale;
  surface->samples = samples;
  surface->width = width;
  surface->height = height;
}

/* The compositor supplies a destination texture. Only standalone draws need
 * a private destination for presentation or explicit pixel reads. */
static void ensure_resolve(ThreeSurface *surface) {
  if (surface->resolve_framebuffer) {
    return;
  }
  glGenRenderbuffers(1, &surface->resolve_color);
  glBindRenderbuffer(GL_RENDERBUFFER, surface->resolve_color);
  glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, surface->width, surface->height);
  glGenFramebuffers(1, &surface->resolve_framebuffer);
  glBindFramebuffer(GL_DRAW_FRAMEBUFFER, surface->resolve_framebuffer);
  glFramebufferRenderbuffer(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER,
                            surface->resolve_color);
  if (glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
    fail("the 3D resolve framebuffer is incomplete");
  }
}

static void still_free(Still *still) {
  if (still->framebuffer) {
    glDeleteFramebuffers(1, &still->framebuffer);
    glDeleteRenderbuffers(1, &still->color);
  }
  *still = (Still){0};
}

void three_surface_destroy(ThreeSurface *surface) {
  if (!surface) {
    return;
  }
  for (int i = 0; i < STILLS; i++) {
    still_free(&surface->stills[i]);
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

unsigned three_surface_missing_programs(const ThreeSurface *surface,
                                        const Scene3d *scene) {
  return three_renderer_missing_programs(surface->renderer, scene);
}

void three_surface_take_programs(ThreeSurface *surface, ThreePrograms *programs) {
  three_renderer_take_programs(surface->renderer, programs);
}

void three_surface_pictures(ThreeSurface *surface, ThreePictures pictures) {
  three_renderer_pictures(surface->renderer, pictures);
}

void three_surface_trim(ThreeSurface *surface) {
  if (!surface) {
    return;
  }
  for (int i = 0; i < STILLS; i++) {
    still_free(&surface->stills[i]);
  }
  three_renderer_trim(surface->renderer);
}

static void draw_samples(ThreeSurface *surface, const Scene3d *scene, int width,
                         int height) {
  if (scene->width <= 0 || scene->height <= 0 || width <= 0 || height <= 0) {
    fail("3D surface dimensions must be positive");
  }
  int scale = scene->single_sample || scene->multisample ? 1 : 2;
  resize_framebuffers(surface, width, height, scale, scene->multisample ? 4 : 0);
  glBindFramebuffer(GL_FRAMEBUFFER, surface->sample_framebuffer);
  glViewport(0, 0, width * scale, height * scale);
  three_renderer_draw_viewport(surface->renderer, scene, width * scale, height * scale);
  /* Only color is resolved. A tile GPU can discard depth before the blit. */
  const GLenum depth = GL_DEPTH_ATTACHMENT;
  glInvalidateFramebuffer(GL_FRAMEBUFFER, 1, &depth);
  glBindFramebuffer(GL_READ_FRAMEBUFFER, surface->sample_framebuffer);
}

static void resolve(ThreeSurface *surface, GLuint framebuffer) {
  glBindFramebuffer(GL_DRAW_FRAMEBUFFER, framebuffer);
  glBlitFramebuffer(0, 0, surface->width * surface->scale,
                    surface->height * surface->scale, 0, 0, surface->width,
                    surface->height, GL_COLOR_BUFFER_BIT,
                    surface->samples ? GL_NEAREST : GL_LINEAR);
  if (surface->samples) {
    /* A tile GPU need not keep the four samples once they are averaged. */
    const GLenum color = GL_COLOR_ATTACHMENT0;
    glInvalidateFramebuffer(GL_READ_FRAMEBUFFER, 1, &color);
  }
}

void three_surface_draw(ThreeSurface *surface, const Scene3d *scene) {
  draw_samples(surface, scene, scene->width, scene->height);
  ensure_resolve(surface);
  resolve(surface, surface->resolve_framebuffer);
  glBindFramebuffer(GL_READ_FRAMEBUFFER, surface->resolve_framebuffer);
}

void three_surface_draw_grid(ThreeSurface *surface, const Scene3d *scene,
                             unsigned framebuffer, int width, int height) {
  glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
  glViewport(0, 0, width, height);
  three_renderer_draw_viewport(surface->renderer, scene, width, height);
  const GLenum discard[] = {GL_DEPTH_ATTACHMENT, GL_STENCIL_ATTACHMENT};
  glInvalidateFramebuffer(GL_FRAMEBUFFER, 2, discard);
}

void three_surface_draw_into(ThreeSurface *surface, const Scene3d *scene,
                             unsigned framebuffer, int width, int height) {
  if (scene->single_sample) {
    three_surface_draw_grid(surface, scene, framebuffer, width, height);
    return;
  }
  draw_samples(surface, scene, width, height);
  resolve(surface, framebuffer);
}

static void copy_still(const Still *still, GLuint from, GLuint to) {
  glBindFramebuffer(GL_READ_FRAMEBUFFER, from);
  glBindFramebuffer(GL_DRAW_FRAMEBUFFER, to);
  glBlitFramebuffer(0, 0, still->width, still->height, 0, 0, still->width,
                    still->height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
}

/* Makes room for a picture of STILL's size, or answers 0. */
static int still_room(ThreeSurface *surface, const Still *still) {
  int64_t size = (int64_t)still->width * still->height;
  if (size > STILL_PIXELS) {
    return 0;
  }
  for (;;) {
    int64_t held = size;
    Still *oldest = NULL;
    for (int i = 0; i < STILLS; i++) {
      Still *other = &surface->stills[i];
      if (other->framebuffer) {
        held += (int64_t)other->width * other->height;
        oldest = !oldest || other->used < oldest->used ? other : oldest;
      }
    }
    if (held <= STILL_PIXELS) {
      return 1;
    }
    still_free(oldest);
  }
}

static void still_keep(ThreeSurface *surface, Still *still, GLuint framebuffer) {
  if (!still_room(surface, still)) {
    return;
  }
  glGenRenderbuffers(1, &still->color);
  glBindRenderbuffer(GL_RENDERBUFFER, still->color);
  glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, still->width, still->height);
  glGenFramebuffers(1, &still->framebuffer);
  glBindFramebuffer(GL_FRAMEBUFFER, still->framebuffer);
  glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER,
                            still->color);
  if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
    fail("the framebuffer of a still 3D frame is incomplete");
  }
  copy_still(still, framebuffer, still->framebuffer);
}

void three_surface_draw_frame(ThreeSurface *surface, const Scene3d *scene,
                              uint64_t serial, unsigned framebuffer, int width,
                              int height) {
  Still *still = &surface->stills[0];
  int again = 0;
  for (int i = 0; i < STILLS && !again; i++) {
    Still *other = &surface->stills[i];
    again = other->used && other->serial == serial && other->width == width &&
            other->height == height;
    still = again || other->used < still->used ? other : still;
  }
  if (!again) {
    still_free(still);
    still->serial = serial;
    still->width = width;
    still->height = height;
  }
  still->used = ++surface->draws;
  if (still->framebuffer) {
    copy_still(still, still->framebuffer, framebuffer);
    return;
  }
  three_surface_draw_into(surface, scene, framebuffer, width, height);
  if (again) {
    still_keep(surface, still, framebuffer);
  }
}

int three_surface_ready(ThreeSurface *surface, const Scene3d *scene) {
  return three_renderer_ready(surface->renderer, scene);
}

int three_surface_step(ThreeSurface *surface) {
  return surface && three_renderer_step(surface->renderer);
}

void three_surface_empty(unsigned framebuffer) {
  glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
  glClearColor(0, 0, 0, 0);
  glClear(GL_COLOR_BUFFER_BIT);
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
  three_surface_read_pixels(surface, surface->pixels, surface->width, surface->height,
                            (size_t)surface->width * 4);
  return surface->pixels;
}

void three_surface_read_pixels(ThreeSurface *surface, unsigned char *pixels, int width,
                               int height, size_t stride) {
  if (!pixels || width != surface->width || height != surface->height || width <= 0 ||
      height <= 0 || stride < (size_t)width * 4 || stride % 4 || stride / 4 > INT_MAX) {
    fail("invalid 3D frame pixel target");
  }
  int padded = stride != (size_t)width * 4;
  glBindFramebuffer(GL_READ_FRAMEBUFFER, surface->resolve_framebuffer);
  glPixelStorei(GL_PACK_ALIGNMENT, 1);
  if (padded) {
    glPixelStorei(GL_PACK_ROW_LENGTH, (GLint)(stride / 4));
  }
  glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
  if (padded) {
    glPixelStorei(GL_PACK_ROW_LENGTH, 0);
  }
}

void three_surface_present(ThreeSurface *surface) {
  glBindFramebuffer(GL_READ_FRAMEBUFFER, surface->resolve_framebuffer);
  glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
  glBlitFramebuffer(0, 0, surface->width, surface->height, 0, 0, surface->width,
                    surface->height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
}
