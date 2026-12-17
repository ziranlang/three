#include "surface.h"
#include "png.h"
#include "platform/gpu/three_snapshot.h"
#include <android/bitmap.h>
#include <android/log.h>
#include <android/trace.h>
#include <jni.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static struct {
  jclass presentation;
  jmethodID decode;
  JNIEnv *env;
  GpuThreeCache *cache;
  ThreeSurface *surface;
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

static void load_presentation(JNIEnv *env) {
  jclass presentation = (*env)->FindClass(env, "com/ziran/app/ThreeSurface");
  if (!presentation) {
    fail("ThreeSurface presentation host is unavailable");
  }
  three.presentation = (*env)->NewGlobalRef(env, presentation);
  (*env)->DeleteLocalRef(env, presentation);
  three.decode = (*env)->GetStaticMethodID(env, three.presentation, "decode",
                                           "([B)Landroid/graphics/Bitmap;");
  if (!three.decode) {
    fail("ThreeSurface decoder is unavailable");
  }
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

void *android_scene3d_capture(JNIEnv *env, const AppImage *image) {
  trace_begin("ZX Three capture");
  if (!three.presentation) {
    load_presentation(env);
  }
  if (!three.cache && !(three.cache = gpu_three_cache_create(decode_image))) {
    trace_end();
    return NULL;
  }
  three.env = env;
  GpuThreeFrame *frame = gpu_three_frame(three.cache, image->scene3d);
  three.env = NULL;
  trace_end();
  return frame;
}

void android_scene3d_release(void *frame) {
  gpu_three_frame_release(frame);
}

void android_scene3d_capture_reset(void) {
  gpu_three_cache_destroy(three.cache);
  three.cache = NULL;
}

int android_scene3d_gpu(void *user, void *frame, unsigned framebuffer, int width,
                        int height) {
  (void)user;
  trace_begin("ZX Three GLES");
  if (!three.surface) {
    three.surface = three_surface_create(gpu_three_snapshot_decode);
  }
  three_surface_draw_into(three.surface, gpu_three_frame_scene(frame), framebuffer,
                          width, height);
  trace_end();
  return 1;
}

void android_scene3d_gpu_close(void) {
  three_surface_destroy(three.surface);
  three.surface = NULL;
}
