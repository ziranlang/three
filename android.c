/* Android's Canvas host composites the same C GLES frame as the X11 host. */
#include "surface.h"
#include "png.h"
#include <EGL/egl.h>
#include <android/bitmap.h>
#include <android/log.h>
#include <android/trace.h>
#include <jni.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static struct {
  EGLDisplay display;
  EGLContext context;
  EGLSurface pbuffer;
  ThreeSurface *surface;
  jclass presentation;
  jmethodID decode, target, draw, close;
  JNIEnv *env;
  uint64_t frame_hash;
  int frame_valid;
} three;

static void fail(const char *message) {
  __android_log_print(ANDROID_LOG_FATAL, "Three", "%s", message);
  fprintf(stderr, "three Android: %s\n", message);
  abort();
}

static unsigned char *decode_image(const AppImage *source, int *width, int *height) {
  JNIEnv *env = three.env;
  AppImage image = *source;
  if (!app_load_image(&image)) {
    return NULL;
  }
  if (!strcmp(image.mime, "image/png")) {
    return three_png_pixels(&image, width, height);
  }
  if (image.length > INT_MAX) {
    fail("texture resource is too large");
  }
  jbyteArray bytes = (*env)->NewByteArray(env, (jsize)image.length);
  if (!bytes) {
    fail("cannot allocate texture resource bytes");
  }
  (*env)->SetByteArrayRegion(env, bytes, 0, (jsize)image.length,
                             (const jbyte *)image.bytes);
  jobject bitmap =
      (*env)->CallStaticObjectMethod(env, three.presentation, three.decode, bytes);
  (*env)->DeleteLocalRef(env, bytes);
  if ((*env)->ExceptionCheck(env) || !bitmap) {
    fail("cannot decode texture image");
  }
  AndroidBitmapInfo info;
  void *pixels;
  int result = AndroidBitmap_getInfo(env, bitmap, &info);
  if (result != ANDROID_BITMAP_RESULT_SUCCESS) {
    fail("cannot read decoded texture bitmap information");
  }
  if (info.format != ANDROID_BITMAP_FORMAT_RGBA_8888 || !info.width || !info.height ||
      info.width > 16384 || info.height > 16384 ||
      (uint64_t)info.width * info.height > 16777216) {
    char message[160];
    snprintf(message, sizeof message, "invalid texture image pixels: format %d, %ux%u",
             info.format, info.width, info.height);
    fail(message);
  }
  if (AndroidBitmap_lockPixels(env, bitmap, &pixels) != ANDROID_BITMAP_RESULT_SUCCESS) {
    fail("cannot access decoded texture bitmap pixels");
  }
  unsigned char *rgba = malloc((size_t)info.width * info.height * 4);
  if (!rgba) {
    fail("cannot allocate texture pixels");
  }
  for (uint32_t y = 0; y < info.height; y++) {
    memcpy(rgba + (size_t)y * info.width * 4,
           (const unsigned char *)pixels + (size_t)y * info.stride,
           (size_t)info.width * 4);
  }
  AndroidBitmap_unlockPixels(env, bitmap);
  jclass bitmap_class = (*env)->GetObjectClass(env, bitmap);
  jmethodID recycle = (*env)->GetMethodID(env, bitmap_class, "recycle", "()V");
  (*env)->CallVoidMethod(env, bitmap, recycle);
  (*env)->DeleteLocalRef(env, bitmap_class);
  (*env)->DeleteLocalRef(env, bitmap);
  *width = (int)info.width;
  *height = (int)info.height;
  app_image_result(&image, 1);
  return rgba;
}

static void start(JNIEnv *env) {
  jclass presentation = (*env)->FindClass(env, "com/ziran/app/ThreeSurface");
  if (!presentation) {
    fail("ThreeSurface presentation host is unavailable");
  }
  three.presentation = (*env)->NewGlobalRef(env, presentation);
  (*env)->DeleteLocalRef(env, presentation);
  three.decode = (*env)->GetStaticMethodID(env, three.presentation, "decode",
                                           "([B)Landroid/graphics/Bitmap;");
  three.target = (*env)->GetStaticMethodID(env, three.presentation, "target",
                                           "(II)Landroid/graphics/Bitmap;");
  three.draw = (*env)->GetStaticMethodID(env, three.presentation, "drawGl",
                                         "(Landroid/graphics/Canvas;IIII)V");
  three.close = (*env)->GetStaticMethodID(env, three.presentation, "close", "()V");
  if (!three.decode || !three.target || !three.draw || !three.close) {
    fail("ThreeSurface methods are unavailable");
  }
  three.display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
  if (three.display == EGL_NO_DISPLAY || !eglInitialize(three.display, NULL, NULL) ||
      !eglBindAPI(EGL_OPENGL_ES_API)) {
    fail("cannot initialize an EGL OpenGL ES display");
  }
  const EGLint attributes[] = {EGL_SURFACE_TYPE,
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
  if (!eglChooseConfig(three.display, attributes, &config, 1, &count) || count < 1) {
    fail("OpenGL ES 3.0 is unavailable");
  }
  const EGLint context_attributes[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
  three.context =
      eglCreateContext(three.display, config, EGL_NO_CONTEXT, context_attributes);
  const EGLint pbuffer_attributes[] = {EGL_WIDTH, 1, EGL_HEIGHT, 1, EGL_NONE};
  three.pbuffer = eglCreatePbufferSurface(three.display, config, pbuffer_attributes);
  if (three.context == EGL_NO_CONTEXT || three.pbuffer == EGL_NO_SURFACE ||
      !eglMakeCurrent(three.display, three.pbuffer, three.pbuffer, three.context)) {
    fail("cannot create an offscreen OpenGL ES 3.0 context");
  }
  three.surface = three_surface_create(decode_image);
}

/* The Canvas host also runs on Android 21 and 22, before NDK tracing. */
static void trace_begin(const char *name) {
  if (__builtin_available(android 23, *)) {
    ATrace_beginSection(name);
  }
}

static void trace_end(void) {
  if (__builtin_available(android 23, *)) {
    ATrace_endSection();
  }
}

void android_scene3d_draw(JNIEnv *env, jobject canvas, const AppImage *image) {
  if (image->w <= 0 || image->h <= 0) {
    return;
  }
  /* The scene hash includes skin pose revisions, the camera, materials and
   * lighting. An overlay or a breathing cue can change on its own. */
  trace_begin("ZX Three frame");
  trace_begin("ZX Three hash");
  uint64_t hash = scene3d_frame_hash(image->scene3d);
  trace_end();
  if (three.frame_valid && three.frame_hash == hash) {
    (*env)->CallStaticVoidMethod(env, three.presentation, three.draw, canvas, image->w,
                                 image->h, image->x, image->y);
    trace_end();
    return;
  }
  trace_begin("ZX Three EGL");
  EGLDisplay previous_display = eglGetCurrentDisplay();
  EGLContext previous_context = eglGetCurrentContext();
  EGLSurface previous_draw = eglGetCurrentSurface(EGL_DRAW);
  EGLSurface previous_read = eglGetCurrentSurface(EGL_READ);
  three.env = env;
  if (!three.context) {
    start(env);
  }
  if (!eglMakeCurrent(three.display, three.pbuffer, three.pbuffer, three.context)) {
    fail("cannot make the OpenGL ES 3.0 context current");
  }
  trace_end();
  trace_begin("ZX Three GLES");
  three_surface_draw(three.surface, image->scene3d);
  trace_end();
  /* Unlocking publishes the changed bitmap pixels to Android. No intermediate
   * frame buffer or Java copy is needed; GPU readback still waits for rendering. */
  jobject bitmap = (*env)->CallStaticObjectMethod(env, three.presentation, three.target,
                                                  image->w, image->h);
  if ((*env)->ExceptionCheck(env) || !bitmap) {
    fail("cannot allocate 3D presentation bitmap");
  }
  AndroidBitmapInfo info;
  void *pixels;
  if (AndroidBitmap_getInfo(env, bitmap, &info) != ANDROID_BITMAP_RESULT_SUCCESS ||
      info.format != ANDROID_BITMAP_FORMAT_RGBA_8888 ||
      info.width != (unsigned)image->w || info.height != (unsigned)image->h ||
      info.stride < (size_t)image->w * 4 || info.stride % 4) {
    fail("invalid 3D presentation bitmap");
  }
  trace_begin("ZX Three readback");
  if (AndroidBitmap_lockPixels(env, bitmap, &pixels) != ANDROID_BITMAP_RESULT_SUCCESS) {
    fail("cannot lock 3D presentation pixels");
  }
  three_surface_read_pixels(three.surface, pixels, image->w, image->h, info.stride);
  if (AndroidBitmap_unlockPixels(env, bitmap) != ANDROID_BITMAP_RESULT_SUCCESS) {
    fail("cannot publish 3D presentation pixels");
  }
  trace_end();
  (*env)->CallStaticVoidMethod(env, three.presentation, three.draw, canvas, image->w,
                               image->h, image->x, image->y);
  (*env)->DeleteLocalRef(env, bitmap);
  three.frame_hash = hash;
  three.frame_valid = !(*env)->ExceptionCheck(env);
  if (previous_display != EGL_NO_DISPLAY) {
    eglMakeCurrent(previous_display, previous_draw, previous_read, previous_context);
  } else {
    eglMakeCurrent(three.display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
  }
  three.env = NULL;
  trace_end();
}

void android_scene3d_close(JNIEnv *env) {
  if (!three.context) {
    return;
  }
  if (!eglMakeCurrent(three.display, three.pbuffer, three.pbuffer, three.context)) {
    fail("cannot dispose the OpenGL ES 3.0 context");
  }
  three_surface_destroy(three.surface);
  eglMakeCurrent(three.display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
  eglDestroySurface(three.display, three.pbuffer);
  eglDestroyContext(three.display, three.context);
  /* The EGL display can also belong to another graphical module. */
  (*env)->CallStaticVoidMethod(env, three.presentation, three.close);
  (*env)->DeleteGlobalRef(env, three.presentation);
  memset(&three, 0, sizeof three);
}
