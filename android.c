#include "surface.h"
#include "png.h"
#ifdef ZIRAN_ANDROID_AVIF
#include "../avif/decode.h"
#include <avif/avif.h>
#endif
#include "platform/android/gpu.h"
#include "platform/gpu/renderer.h"
#include "platform/gpu/three_snapshot.h"
#include "runtime/threading.h"
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#if ZIRAN_ANDROID_FRAME_TIMING
#include <inttypes.h>
#include <time.h>
#endif
#include <android/bitmap.h>
#include <android/log.h>
#include <android/trace.h>
#include <jni.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static struct {
  jclass presentation;
  jmethodID decode;
  JavaVM *vm;
  JNIEnv *env;
  GpuThreeCache *cache;
  ThreeSurface *surface;
#if ZIRAN_ANDROID_FRAME_TIMING
  int reported_renderer;
#endif
} three;

static void fail(const char *message) {
  __android_log_print(ANDROID_LOG_FATAL, "Three", "%s", message);
  fprintf(stderr, "three Android: %s\n", message);
  abort();
}

#ifdef ZIRAN_ANDROID_AVIF
/* BitmapFactory on older Android releases cannot decode AVIF. Three needs
 * straight RGBA, exactly as returned by the shared decoder. */
static unsigned char *avif_pixels(const AppImage *image, int *width, int *height) {
  return avif_decode_rgba(image->bytes, image->length, width, height);
}
#endif

/* A large texture is decoded beside the program. Until all pictures of a scene are
 * there, its canvas keeps the frame it showed before. A new canvas is empty. */
enum { DECODE_WORKERS = 2, DECODE_WAITING = 64, DECODE_AT_ONCE = 16384 };

typedef struct {
  const unsigned char *source; /* tells pictures apart, never read by the worker */
  size_t length;
  int resource, width, height, done;
  ThreeImageDecoder decode;
  unsigned char *bytes, *rgba;
} Picture;

static struct {
  ZxExecutor *executor;
  Picture *items[DECODE_WAITING];
  int count, missing, announced, stopping;
} pictures;

/* The frame each canvas shows, by the canvas's place in the window. */
static struct {
  GpuThreeFrame **items;
  size_t count, next;
  int open;
} shown;

static void picture_free(Picture *p) {
  free(p->bytes);
  free(p->rgba);
  free(p);
}

static void picture_decode(void *payload) {
  Picture *p = payload;
  AppImage image = {.bytes = p->bytes, .length = p->length};
  if (!__atomic_load_n(&pictures.stopping, __ATOMIC_RELAXED)) {
#if ZIRAN_ANDROID_FRAME_TIMING
    double start = zx_executor_clock();
#endif
    p->rgba = p->decode(&image, &p->width, &p->height);
#if ZIRAN_ANDROID_FRAME_TIMING
    __android_log_print(ANDROID_LOG_INFO, "ZX_MODEL",
                        "stage=decode bytes=%zu size=%dx%d start=%.0f end=%.0f",
                        p->length, p->width, p->height, start * 1e6,
                        zx_executor_clock() * 1e6);
#endif
  }
  __atomic_store_n(&p->done, 1, __ATOMIC_RELEASE);
}

static int picture_done(const Picture *p) {
  return __atomic_load_n(&p->done, __ATOMIC_ACQUIRE);
}

/* Returns 0 when the picture has to be decoded at once. */
static int picture_start(const AppImage *image, ThreeImageDecoder decode) {
  if (pictures.count == DECODE_WAITING) {
    return 0;
  }
  if (!pictures.executor) {
    ZxExecutorConfig config = {
        .workers = DECODE_WORKERS, .capacity = DECODE_WAITING, .name = "zx-texture"};
    pictures.executor = zx_executor_create(&config);
  }
  Picture *p = pictures.executor ? calloc(1, sizeof *p) : NULL;
  if (!p) {
    return 0;
  }
  *p = (Picture){.decode = decode,
                 .source = image->bytes,
                 .length = image->length,
                 .resource = image->resource,
                 .bytes = malloc(image->length)};
  if (!p->bytes) {
    free(p);
    return 0;
  }
  memcpy(p->bytes, image->bytes, image->length);
  if (zx_executor_submit(pictures.executor,
                         (ZxTask){.run = picture_decode, .payload = p})) {
    picture_free(p);
    return 0;
  }
  pictures.items[pictures.count++] = p;
  pictures.announced = 0;
  return 1;
}

static unsigned char *picture_pixels(const AppImage *image, ThreeImageDecoder decode,
                                     int *width, int *height) {
  for (int i = 0; i < pictures.count; i++) {
    Picture *p = pictures.items[i];
    if (p->source != image->bytes || p->length != image->length ||
        p->resource != image->resource || p->decode != decode) {
      continue;
    }
    if (!picture_done(p)) {
      pictures.missing = 1;
      *width = -1;
      return NULL;
    }
    unsigned char *rgba = p->rgba;
    *width = p->width;
    *height = p->height;
    p->rgba = NULL;
    picture_free(p);
    pictures.items[i] = pictures.items[--pictures.count];
    return rgba;
  }
  if (image->length <= DECODE_AT_ONCE || !picture_start(image, decode)) {
    return decode(image, width, height);
  }
  pictures.missing = 1;
  *width = -1;
  return NULL;
}

int android_scene3d_decoding(void) {
  for (int i = 0; i < pictures.count; i++) {
    if (!picture_done(pictures.items[i])) {
      return 1;
    }
  }
  return 0;
}

int android_scene3d_ready(void) {
  if (!pictures.count || android_scene3d_decoding()) {
    return 0;
  }
  if (!pictures.announced) {
    return pictures.announced = 1;
  }
  /* The frame after the announcement took what it shows. The rest left the page. */
  while (pictures.count) {
    picture_free(pictures.items[--pictures.count]);
  }
  return 0;
}

static unsigned char *bitmap_pixels(JNIEnv *env, AppImage image, int *width,
                                    int *height) {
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
  if ((*env)->ExceptionCheck(env)) {
    (*env)->ExceptionClear(env);
    __android_log_print(ANDROID_LOG_ERROR, "Three",
                        "Texture decode failed (%s, %zu bytes)", image.mime,
                        image.length);
    return NULL;
  }
  if (!bitmap) {
    return NULL;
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
  return rgba;
}

/* The executor owns its threads. Never borrow the render thread's JNI environment. */
static unsigned char *webp_pixels(const AppImage *source, int *width, int *height) {
  JNIEnv *env = NULL;
  jint state = (*three.vm)->GetEnv(three.vm, (void **)&env, JNI_VERSION_1_6);
  if (state == JNI_EDETACHED) {
    if ((*three.vm)->AttachCurrentThread(three.vm, &env, NULL) != JNI_OK) {
      return NULL;
    }
  } else if (state != JNI_OK) {
    return NULL;
  }
  AppImage image = *source;
  image.mime = "image/webp";
  unsigned char *rgba = bitmap_pixels(env, image, width, height);
  if (state == JNI_EDETACHED) {
    (*three.vm)->DetachCurrentThread(three.vm);
  }
  return rgba;
}

static unsigned char *decode_image(const AppImage *source, int *width, int *height) {
  AppImage image = *source;
  if (!app_load_image(&image)) {
    return NULL;
  }
#ifdef ZIRAN_ANDROID_AVIF
  if (avifPeekCompatibleFileType(&(avifROData){image.bytes, image.length})) {
    return picture_pixels(&image, avif_pixels, width, height);
  }
#endif
  if (!strcmp(image.mime, "image/png")) {
    return picture_pixels(&image, three_png_pixels, width, height);
  }
  unsigned char *rgba = !strcmp(image.mime, "image/webp")
                            ? picture_pixels(&image, webp_pixels, width, height)
                            : bitmap_pixels(three.env, image, width, height);
  if (rgba) {
    app_image_result(&image, 1);
  }
  return rgba;
}

static void load_presentation(JNIEnv *env) {
  if ((*env)->GetJavaVM(env, &three.vm) != JNI_OK) {
    fail("cannot access Java VM for texture decoding");
  }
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

static GpuThreeFrame **next_canvas(void) {
  if (!shown.open) {
    return NULL;
  }
  if (shown.next == shown.count) {
    GpuThreeFrame **grown =
        realloc(shown.items, (shown.count + 1) * sizeof *shown.items);
    if (!grown) {
      fail("cannot allocate Three canvases");
    }
    shown.items = grown;
    shown.items[shown.count++] = NULL;
  }
  return &shown.items[shown.next++];
}

/* Brackets the capture of the visible window. Pages captured ahead have no frame yet.
 */
void android_scene3d_window(int open) {
  while (!open && shown.count > shown.next) {
    gpu_three_frame_release(shown.items[--shown.count]);
  }
  shown.next = 0;
  shown.open = open;
}

/* An outstanding decode has no frame identity. Keep it distinct from a
 * legitimately empty canvas, which is immediately presentable. This token
 * never enters the snapshot cache or the list of retained canvas frames. */
static char decoding_frame;

static void *unfinished(GpuThreeFrame *earlier, const Scene3d *scene) {
  const Scene3d *old = earlier ? gpu_three_frame_scene(earlier) : NULL;
  if (old && old->width == scene->width && old->height == scene->height &&
      old->dpr == scene->dpr && old->single_sample == scene->single_sample &&
      gpu_three_frame_usable(earlier)) {
    return gpu_three_frame_retain(earlier);
  }
  return &decoding_frame;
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
  pictures.missing = 0;
  void *frame = gpu_three_frame(three.cache, image->scene3d);
  GpuThreeFrame **canvas = next_canvas();
  if (frame && canvas) {
    gpu_three_frame_release(*canvas);
    *canvas = gpu_three_frame_retain(frame);
  } else if (!frame && pictures.missing) {
    frame = unfinished(canvas ? *canvas : NULL, image->scene3d);
  }
  three.env = NULL;
  trace_end();
  return frame;
}

void android_scene3d_release(void *frame) {
  if (frame != &decoding_frame) {
    gpu_three_frame_release(frame);
  }
}

/* Memory is low: only what a visible scene shows stays. */
void android_scene3d_trim(void) {
  gpu_three_cache_trim(three.cache, 0, shown.items, shown.count);
}

/* The window shows a page with this many canvases, also outside the visible part.
 * Returns 1 when the last page with 3D is gone. A small part of the phone's memory
 * keeps what it showed last, so that it comes back at once. */
int android_scene3d_page(int canvases) {
  static int page;
  int left = page && !canvases;
  page = canvases;
  if (left) {
    size_t memory =
        (size_t)sysconf(_SC_PHYS_PAGES) / 40 * (size_t)sysconf(_SC_PAGESIZE);
    gpu_three_cache_trim(three.cache, memory, shown.items, shown.count);
  }
  return left;
}

void android_scene3d_capture_reset(void) {
  if (pictures.executor) {
    __atomic_store_n(&pictures.stopping, 1, __ATOMIC_RELAXED);
    zx_executor_destroy(pictures.executor);
    pictures.executor = NULL;
    pictures.stopping = 0;
  }
  shown.next = 0;
  android_scene3d_window(0);
  while (pictures.count) {
    picture_free(pictures.items[--pictures.count]);
  }
  gpu_three_cache_destroy(three.cache);
  three.cache = NULL;
}

/* A shared context can link programs without stopping window swaps. The worker
 * never touches a scene or the renderer, only a mask of built-in materials.
 * At most one batch is in flight. Join it before releasing the share group. */
static struct {
  ZxExecutor *worker;
  EGLDisplay display;
  EGLContext parent;
  EGLConfig config;
  unsigned mask;
  ThreePrograms *programs;
  int done, stopping, unavailable;
} compiler;

static void compile_programs(void *unused) {
  (void)unused;
  EGLDisplay display = compiler.display;
  const EGLint version[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
  const EGLint size[] = {EGL_WIDTH, 1, EGL_HEIGHT, 1, EGL_NONE};
  EGLContext context =
      eglCreateContext(display, compiler.config, compiler.parent, version);
  if (context != EGL_NO_CONTEXT) {
    EGLSurface idle = eglCreatePbufferSurface(display, compiler.config, size);
    if (idle != EGL_NO_SURFACE) {
      if (eglMakeCurrent(display, idle, idle, context)) {
#if ZIRAN_ANDROID_FRAME_TIMING
        double start = zx_executor_clock();
#endif
        compiler.programs = three_programs_compile(compiler.mask);
        glFlush();
#if ZIRAN_ANDROID_FRAME_TIMING
        __android_log_print(ANDROID_LOG_INFO, "ZX_THREE",
                            "ZX_THREE linked=%x start_ms=%.3f ms=%.2f", compiler.mask,
                            start, zx_executor_clock() - start);
#endif
        eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
      }
      eglDestroySurface(display, idle);
    }
    eglDestroyContext(display, context);
  }
  eglReleaseThread();
  __atomic_store_n(&compiler.done, 1, __ATOMIC_RELEASE);
  while (!__atomic_load_n(&compiler.stopping, __ATOMIC_ACQUIRE) &&
         !android_gpu_programs_ready()) {
    usleep(1000);
  }
}

static void take_programs(void) {
  __atomic_store_n(&compiler.stopping, 1, __ATOMIC_RELEASE);
  zx_executor_destroy(compiler.worker);
  compiler.worker = NULL;
  if (compiler.programs) {
    three_surface_take_programs(three.surface, compiler.programs);
    compiler.programs = NULL;
  } else {
    compiler.unavailable = 1;
  }
}

static int programs_ready(const Scene3d *scene) {
  if (compiler.worker && __atomic_load_n(&compiler.done, __ATOMIC_ACQUIRE)) {
    take_programs();
  }
  if (compiler.unavailable) {
    return 1; /* Context sharing unavailable. The drawing context links as usual. */
  }
  unsigned mask = three_surface_missing_programs(three.surface, scene);
  if (!mask || compiler.worker) {
    return !mask;
  }
  compiler.display = eglGetCurrentDisplay();
  compiler.parent = eglGetCurrentContext();
  EGLint id, count;
  if (eglQueryContext(compiler.display, compiler.parent, EGL_CONFIG_ID, &id)) {
    EGLint attributes[] = {EGL_CONFIG_ID, id, EGL_NONE};
    if (eglChooseConfig(compiler.display, attributes, &compiler.config, 1, &count) &&
        count) {
      compiler.mask = mask;
      compiler.done = compiler.stopping = 0;
      compiler.worker = zx_executor_create(
          &(ZxExecutorConfig){.workers = 1, .capacity = 1, .name = "zx-shaders"});
      if (compiler.worker &&
          !zx_executor_submit(compiler.worker, (ZxTask){.run = compile_programs})) {
        return 0;
      }
      zx_executor_destroy(compiler.worker);
      compiler.worker = NULL;
    }
  }
  compiler.unavailable = 1;
  return 1;
}

uint64_t android_scene3d_gpu_serial(void *frame) {
  return frame != &decoding_frame && gpu_three_frame_usable(frame)
             ? gpu_three_frame_serial(frame)
             : 0;
}

int android_scene3d_gpu(void *user, void *frame, unsigned framebuffer, int width,
                        int height) {
  (void)user;
  if (frame == &decoding_frame) {
    /* The runtime requests a new capture when the pictures finish. */
    three_surface_empty(framebuffer);
    return 1;
  }
  if (!gpu_three_frame_usable(frame)) {
    /* The context took its textures along. Empty until the scene is there again. */
    three_surface_empty(framebuffer);
    if (android_gpu_ask) {
      android_gpu_ask();
    }
    return 1;
  }
  trace_begin("ZX Three GLES");
  if (!three.surface) {
    three.surface = three_surface_create(gpu_three_picture_take);
    three_surface_pictures(three.surface,
                           (ThreePictures){.wanted = gpu_three_picture_wanted,
                                           .gone = gpu_three_picture_gone});
  }
  const Scene3d *scene = gpu_three_frame_scene(frame);
  int linked = programs_ready(scene);
  int uploaded = three_surface_ready(three.surface, scene);
#if ZIRAN_ANDROID_FRAME_TIMING
  if (!linked || !uploaded) {
    __android_log_print(ANDROID_LOG_INFO, "ZX_MODEL",
                        "stage=prepare serial=%" PRIu64 " size=%dx%d linked=%d uploaded=%d at=%.0f",
                        gpu_three_frame_serial(frame), width, height, linked, uploaded,
                        zx_executor_clock() * 1e6);
  }
#endif
  if (linked && uploaded) {
    three_surface_draw_frame(three.surface, scene, gpu_three_frame_serial(frame),
                             framebuffer, width, height);
#if ZIRAN_ANDROID_FRAME_TIMING
    if (scene->draw_count) {
      if (!three.reported_renderer) {
        __android_log_print(ANDROID_LOG_INFO, "ZX_THREE", "renderer=%s version=%s",
                            glGetString(GL_RENDERER), glGetString(GL_VERSION));
        three.reported_renderer = 1;
      }
      struct timespec now;
      if (!clock_gettime(CLOCK_MONOTONIC, &now)) {
        uint64_t ns = (uint64_t)now.tv_sec * UINT64_C(1000000000) + now.tv_nsec;
        __android_log_print(ANDROID_LOG_INFO, "ZX_THREE",
                            "draw=%" PRIu64 " serial=%" PRIu64 " size=%dx%d meshes=%zu",
                            ns, gpu_three_frame_serial(frame), width, height,
                            scene->draw_count);
      }
    }
#endif
  } else {
    /* Upload alongside the compiler. Each signals completion independently. */
    three_surface_empty(framebuffer);
    if (!uploaded) {
      android_gpu_unfinished();
    }
  }
  trace_end();
  return linked && uploaded ? GPU_THREE_COMPLETE : 1;
}

int android_scene3d_gpu_step(void) {
  return three_surface_step(three.surface);
}

void android_scene3d_gpu_trim(void) {
  three_surface_trim(three.surface);
}

void android_scene3d_gpu_close(void) {
  if (compiler.worker) {
    take_programs();
  }
  compiler.unavailable = 0;
  three_surface_destroy(three.surface);
  three.surface = NULL;
#if ZIRAN_ANDROID_FRAME_TIMING
  three.reported_renderer = 0;
#endif
}
