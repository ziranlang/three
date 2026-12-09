/*
 * X11 painter for threeCanvas. Rendering uses a surfaceless EGL OpenGL ES 3.0
 * context with a multisampled offscreen framebuffer; the resolved pixels are
 * composited into the window frame with XRender, honouring the paint clip.
 */
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <X11/Xutil.h>
#include <X11/extensions/Xrender.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "renderer.h"
#include "../../src/platform/x11/images.h"
#include "../../src/platform/x11/scene3d.h"

typedef struct {
  EGLDisplay display;
  EGLContext context;
  ThreeRenderer *renderer;
  GLuint multisample_framebuffer, resolve_framebuffer;
  GLuint multisample_color, multisample_depth, resolve_color;
  int width, height, samples;
  unsigned char *pixels;
  size_t pixel_capacity;
  XImage *image;
  Pixmap pixmap;
  Picture picture;
  int pixmap_width, pixmap_height;
  Picture destination;
  Drawable destination_drawable;
} X11Three;

static X11Three three;

static _Noreturn void fail(const char *message) {
  fprintf(stderr, "three: %s\n", message);
  exit(1);
}

static void start(void) {
  PFNEGLGETPLATFORMDISPLAYEXTPROC platform_display =
      (PFNEGLGETPLATFORMDISPLAYEXTPROC)eglGetProcAddress("eglGetPlatformDisplayEXT");
  if (!platform_display) {
    fail("EGL_EXT_platform_base is unavailable");
  }
  three.display =
      platform_display(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, NULL);
  if (three.display == EGL_NO_DISPLAY || !eglInitialize(three.display, NULL, NULL)) {
    fail("cannot initialize a surfaceless EGL display");
  }
  if (!eglBindAPI(EGL_OPENGL_ES_API)) {
    fail("EGL cannot bind OpenGL ES");
  }

  static const EGLint config_attributes[] = {EGL_SURFACE_TYPE,
                                             EGL_PBUFFER_BIT,
                                             EGL_RENDERABLE_TYPE,
                                             EGL_OPENGL_ES3_BIT,
                                             EGL_RED_SIZE,
                                             8,
                                             EGL_GREEN_SIZE,
                                             8,
                                             EGL_BLUE_SIZE,
                                             8,
                                             EGL_ALPHA_SIZE,
                                             8,
                                             EGL_NONE};
  EGLConfig config;
  EGLint count = 0;
  if (!eglChooseConfig(three.display, config_attributes, &config, 1, &count) ||
      count < 1) {
    fail("no OpenGL ES 3.0 EGL configuration is available");
  }
  static const EGLint context_attributes[] = {EGL_CONTEXT_MAJOR_VERSION, 3,
                                              EGL_CONTEXT_MINOR_VERSION, 0, EGL_NONE};
  three.context =
      eglCreateContext(three.display, config, EGL_NO_CONTEXT, context_attributes);
  if (three.context == EGL_NO_CONTEXT) {
    fail("cannot create an OpenGL ES 3.0 context");
  }
  if (!eglMakeCurrent(three.display, EGL_NO_SURFACE, EGL_NO_SURFACE, three.context)) {
    fail("EGL surfaceless contexts are unavailable");
  }

  GLint samples = 0;
  glGetIntegerv(GL_MAX_SAMPLES, &samples);
  three.samples = samples < 4 ? samples : 4;
  three.renderer = three_renderer_create(x11_image_pixels);
}

static void resize_framebuffers(int width, int height) {
  if (width == three.width && height == three.height) {
    return;
  }
  if (three.multisample_framebuffer) {
    glDeleteFramebuffers(1, &three.multisample_framebuffer);
    glDeleteFramebuffers(1, &three.resolve_framebuffer);
    GLuint renderbuffers[] = {three.multisample_color, three.multisample_depth,
                              three.resolve_color};
    glDeleteRenderbuffers(3, renderbuffers);
  }

  glGenRenderbuffers(1, &three.multisample_color);
  glBindRenderbuffer(GL_RENDERBUFFER, three.multisample_color);
  glRenderbufferStorageMultisample(GL_RENDERBUFFER, three.samples, GL_RGBA8, width,
                                   height);
  glGenRenderbuffers(1, &three.multisample_depth);
  glBindRenderbuffer(GL_RENDERBUFFER, three.multisample_depth);
  glRenderbufferStorageMultisample(GL_RENDERBUFFER, three.samples, GL_DEPTH_COMPONENT24,
                                   width, height);
  glGenFramebuffers(1, &three.multisample_framebuffer);
  glBindFramebuffer(GL_FRAMEBUFFER, three.multisample_framebuffer);
  glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER,
                            three.multisample_color);
  glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER,
                            three.multisample_depth);
  if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
    fail("the multisampled 3D framebuffer is incomplete");
  }

  glGenRenderbuffers(1, &three.resolve_color);
  glBindRenderbuffer(GL_RENDERBUFFER, three.resolve_color);
  glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, width, height);
  glGenFramebuffers(1, &three.resolve_framebuffer);
  glBindFramebuffer(GL_FRAMEBUFFER, three.resolve_framebuffer);
  glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER,
                            three.resolve_color);
  if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
    fail("the 3D resolve framebuffer is incomplete");
  }
  three.width = width;
  three.height = height;
}

static void prepare_pixmap(Display *display, Drawable target, int width, int height) {
  if (three.pixmap && three.pixmap_width == width && three.pixmap_height == height) {
    return;
  }
  if (three.pixmap) {
    XRenderFreePicture(display, three.picture);
    XFreePixmap(display, three.pixmap);
    three.image->data = NULL;
    XDestroyImage(three.image);
  }
  three.pixmap = XCreatePixmap(display, target, (unsigned)width, (unsigned)height, 32);
  three.picture = XRenderCreatePicture(
      display, three.pixmap, XRenderFindStandardFormat(display, PictStandardARGB32), 0,
      NULL);
  three.image =
      XCreateImage(display, DefaultVisual(display, DefaultScreen(display)), 32, ZPixmap,
                   0, NULL, (unsigned)width, (unsigned)height, 32, width * 4);
  if (!three.image) {
    fail("cannot allocate the 3D frame image");
  }
  three.pixmap_width = width;
  three.pixmap_height = height;
}

static void draw(Display *display, Drawable target, const AppImage *source,
                 const AppClip *clip) {
  const Scene3d *scene = source->scene3d;
  int width = source->w, height = source->h;
  if (width <= 0 || height <= 0) {
    return;
  }
  if (!three.context) {
    start();
  }
  eglMakeCurrent(three.display, EGL_NO_SURFACE, EGL_NO_SURFACE, three.context);
  resize_framebuffers(width, height);

  glBindFramebuffer(GL_FRAMEBUFFER, three.multisample_framebuffer);
  glViewport(0, 0, width, height);
  three_renderer_draw(three.renderer, scene);

  glBindFramebuffer(GL_READ_FRAMEBUFFER, three.multisample_framebuffer);
  glBindFramebuffer(GL_DRAW_FRAMEBUFFER, three.resolve_framebuffer);
  glBlitFramebuffer(0, 0, width, height, 0, 0, width, height, GL_COLOR_BUFFER_BIT,
                    GL_NEAREST);
  glBindFramebuffer(GL_READ_FRAMEBUFFER, three.resolve_framebuffer);

  size_t size = (size_t)width * height * 4;
  if (size > three.pixel_capacity) {
    unsigned char *pixels = realloc(three.pixels, size * 2);
    if (!pixels) {
      fail("out of memory");
    }
    three.pixels = pixels;
    three.pixel_capacity = size * 2;
  }
  unsigned char *rgba = three.pixels, *argb = three.pixels + size;
  glPixelStorei(GL_PACK_ALIGNMENT, 1);
  glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, rgba);

  /* GL rows start at the bottom; blending keeps colors premultiplied. */
  for (int y = 0; y < height; y++) {
    const unsigned char *from = rgba + (size_t)(height - 1 - y) * width * 4;
    uint32_t *to = (uint32_t *)(argb + (size_t)y * width * 4);
    for (int x = 0; x < width; x++) {
      const unsigned char *p = from + x * 4;
      to[x] = ((uint32_t)p[3] << 24) | ((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8) |
              p[2];
    }
  }

  prepare_pixmap(display, target, width, height);
  three.image->data = (char *)argb;
  GC gc = XCreateGC(display, three.pixmap, 0, NULL);
  XPutImage(display, three.pixmap, gc, three.image, 0, 0, 0, 0, (unsigned)width,
            (unsigned)height);
  XFreeGC(display, gc);

  if (three.destination_drawable != target) {
    if (three.destination) {
      XRenderFreePicture(display, three.destination);
    }
    three.destination = XRenderCreatePicture(
        display, target,
        XRenderFindVisualFormat(display,
                                DefaultVisual(display, DefaultScreen(display))),
        0, NULL);
    three.destination_drawable = target;
  }
  XRectangle rectangle = {(short)clip->x, (short)clip->y, (unsigned short)clip->w,
                          (unsigned short)clip->h};
  XRenderSetPictureClipRectangles(display, three.destination, 0, 0, &rectangle, 1);
  XRenderComposite(display, PictOpOver, three.picture, None, three.destination, 0, 0, 0,
                   0, source->x, source->y, (unsigned)width, (unsigned)height);
}

void x11_scene3d_prepare(void) {
  x11_scene3d_host(draw);
}
