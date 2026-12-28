/* WebGL is a host for the shared C scene, geometry, picking and GLES renderer.
 */
#include "../ui/native.h"
#include "bundle_internal.h"
#include "platform.h"
#include "zx/scene3d_values.h"
#include "platform/gpu/three_snapshot.h"
#include "surface.h"
#include "model.h"
#include "png.h"
#include "zx/events.h"
#include "platform/web/ui.h"
#include <emscripten.h>
#include <emscripten/html5.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>

typedef struct WebTexture {
  int id, width, height;
  unsigned char *rgba;
  unsigned used;
  struct WebTexture *next;
} WebTexture;

typedef struct {
  ZxRuntime *runtime;
  Bundle *bundle;
  ZxValue props[BUNDLE_MAX_NODE];
  ZxValue *evaluations;
  size_t evaluation_count, evaluation_capacity;
  unsigned char hover[BUNDLE_MAX_NODE];
  unsigned char inside[BUNDLE_MAX_NODE];
  int hover_count;
  int capture;
  char *capture_id;
  char *selector;
  EMSCRIPTEN_WEBGL_CONTEXT_HANDLE context;
  ThreeSurface *surface;
  WebTexture *textures;
  unsigned generation;
  int closed;
} WebThree;

static WebThree *drawing;
static const char *const pointer_events[] = {"onPointerDown",  "onPointerMove",
                                             "onPointerUp",    "onPointerCancel",
                                             "onPointerEnter", "onPointerLeave"};

void bundle_fatal(const char *format, ...) {
  char message[512];
  va_list args;
  va_start(args, format);
  vsnprintf(message, sizeof message, format, args);
  va_end(args);
  zx_error("three: %s", message);
}

static ZxValue get(WebThree *web, ZxValue object, const char *key) {
  return zx_get(web->runtime, object, zx_utf8(web->runtime, key));
}

static ZxValue evaluate(void *host, ZxValue value) {
  WebThree *web = host;
  if (value.type != ZX_FUNCTION) {
    return value;
  }
  for (size_t i = 0; i < web->evaluation_count; i += 2) {
    if (web->evaluations[i].heap == value.heap) {
      return web->evaluations[i + 1];
    }
  }
  ZxValue result = zx_call(web->runtime, value, NULL, 0);
  if (web->evaluation_count + 2 > web->evaluation_capacity) {
    size_t capacity = web->evaluation_capacity ? web->evaluation_capacity * 2 : 64;
    ZxValue *values = realloc(web->evaluations, capacity * sizeof *values);
    if (!values) {
      zx_error("cannot allocate Three property evaluations");
    }
    web->evaluations = values;
    web->evaluation_capacity = capacity;
  }
  web->evaluations[web->evaluation_count++] = value;
  web->evaluations[web->evaluation_count++] = result;
  return result;
}

static WebTexture *texture(WebThree *web, int id) {
  for (WebTexture *image = web->textures; image; image = image->next) {
    if (image->id == id) {
      return image;
    }
  }
  WebTexture *image = calloc(1, sizeof *image);
  if (!image) {
    zx_error("cannot allocate Three texture");
  }
  image->id = id;
  image->next = web->textures;
  web->textures = image;
  return image;
}

static int load_texture(void *host, int handle, const unsigned char **bytes,
                        size_t *length, const char **mime, int *edge) {
  WebTexture *image = texture(host, -handle);
  *bytes = image->rgba;
  *length = (size_t)image->width * image->height * 4;
  *mime = "image/rgba";
  *edge = 0;
  return image->rgba != NULL;
}

static int image_value(void *host, ZxValue value, AppImage *out) {
  WebThree *web = host;
  ZxValue reference = get(web, value, "__ziranResource");
  ZxValue handle = get(web, value, "__ziranImage");
  int dynamic = handle.type == ZX_NUMBER;
  ZxValue id = dynamic ? handle : reference;
  if (id.type != ZX_NUMBER || id.number < (dynamic ? 1 : 0) || id.number > 2147483647 ||
      floor(id.number) != id.number) {
    return 0;
  }
  int resource = dynamic ? -(int)id.number : (int)id.number;
  if (dynamic && zx_truth(get(web, value, "__ziranThreeBuffer"))) {
    const ZxImageProvider *provider = zx_image_provider_for(web->runtime, -resource);
    if (!provider) {
      zx_error("three: glTF buffer provider is unavailable");
    }
    AppImage source = {
        .resource = resource, .load = provider->load, .source = provider->host};
    if (!app_load_image(&source)) {
      zx_error("three: glTF buffer is unavailable");
    }
    if (!strcmp(source.mime, "image/webp") ||
        !strncmp(source.mime, THREE_MODEL_MIME_PREFIX,
                 sizeof THREE_MODEL_MIME_PREFIX - 1)) {
      *out = source;
      return 1;
    }
    WebTexture *image = texture(web, resource);
    image->used = web->generation;
    if (!image->rgba) {
      image->rgba = three_png_pixels(&source, &image->width, &image->height);
      if (!image->rgba) {
        zx_error("three: cannot decode glTF base texture");
      }
    }
    *out = (AppImage){.resource = resource, .load = load_texture, .source = web};
    return 1;
  }
  WebTexture *image = texture(web, resource);
  image->used = web->generation;
  *out = (AppImage){.resource = resource, .load = load_texture, .source = web};
  return 1;
}

static unsigned char *decode_image(const AppImage *source, int *width, int *height) {
  WebTexture *image = texture(drawing, source->resource);
  if (!image->rgba) {
    return NULL;
  }
  size_t size = (size_t)image->width * image->height * 4;
  unsigned char *rgba = malloc(size);
  if (!rgba) {
    zx_error("cannot allocate Three texture pixels");
  }
  memcpy(rgba, image->rgba, size);
  *width = image->width;
  *height = image->height;
  return rgba;
}

static void clear_nodes(WebThree *web) {
  if (!web->bundle) {
    return;
  }
  for (int i = 0; i < web->bundle->nnode; i++) {
    scene3d_dispose(web->bundle->node[i].scene3d);
    web->bundle->node[i].scene3d = NULL;
    web->props[i] = zx_void();
  }
  web->bundle->nnode = 0;
  web->evaluation_count = 0;
}

static void close_web(WebThree *web) {
  if (web->closed) {
    return;
  }
  web->closed = 1;
  clear_nodes(web);
  if (web->context) {
    emscripten_webgl_make_context_current(web->context);
    three_surface_destroy(web->surface);
    emscripten_webgl_destroy_context(web->context);
  }
  while (web->textures) {
    WebTexture *image = web->textures;
    web->textures = image->next;
    free(image->rgba);
    free(image);
  }
  free(web->evaluations);
  free(web->bundle);
  free(web->selector);
  free(web->capture_id);
  web->bundle = NULL;
}

static void finalize(void *data) {
  WebThree *web = data;
  close_web(web);
  free(web);
}

static void trace(void *data, void (*mark)(ZxValue)) {
  WebThree *web = data;
  if (web->closed) {
    return;
  }
  for (int i = 0; i < web->bundle->nnode; i++) {
    mark(web->props[i]);
  }
  for (size_t i = 0; i < web->evaluation_count; i++) {
    mark(web->evaluations[i]);
  }
}

static const ZxClass web_class = {"Three WebGL surface", finalize, trace};

static WebThree *context(const ZxValue *args, size_t count) {
  WebThree *web = zx_check_userdata(args, count, 0, &web_class, "Three WebGL host");
  if (web->closed) {
    zx_error("Three WebGL surface is closed");
  }
  if (emscripten_is_webgl_context_lost(web->context)) {
    zx_error("Three WebGL 2 context was lost");
  }
  if (emscripten_webgl_make_context_current(web->context) !=
      EMSCRIPTEN_RESULT_SUCCESS) {
    zx_error("cannot make the Three WebGL 2 context current");
  }
  return web;
}

static UI_NATIVE(create) {
  UI_SCOPE;
  if (count != 1 || args[0].type != ZX_STRING) {
    zx_error("Three surface needs a canvas selector");
  }
  WebThree *web = calloc(1, sizeof *web);
  if (!web) {
    zx_error("cannot allocate Three WebGL surface");
  }
  web->runtime = r;
  web->bundle = calloc(1, sizeof *web->bundle);
  web->selector = zx_to_utf8(r, args[0]);
  web->capture = -1;
  if (!web->bundle) {
    finalize(web);
    zx_error("cannot allocate Three scene");
  }
  EmscriptenWebGLContextAttributes attributes;
  emscripten_webgl_init_context_attributes(&attributes);
  attributes.majorVersion = 2;
  attributes.minorVersion = 0;
  attributes.alpha = EM_TRUE;
  attributes.premultipliedAlpha = EM_TRUE;
  attributes.antialias = EM_FALSE;
  attributes.preserveDrawingBuffer = EM_TRUE;
  web->context = emscripten_webgl_create_context(web->selector, &attributes);
  if (web->context <= 0) {
    web->context = 0;
    finalize(web);
    zx_error("Three requires WebGL 2; it is unavailable");
  }
  emscripten_webgl_make_context_current(web->context);
  web->surface = three_surface_create(decode_image);
  UI_RETURN(zx_userdata(r, &web_class, web, zx_void()));
}

static void build(WebThree *web, ZxValue value, int parent, int depth) {
  if (depth > BUNDLE_MAX_DEPTH) {
    zx_error("Three element nesting is too deep");
  }
  value = evaluate(web, value);
  if (value.type == ZX_VOID || value.type == ZX_NULL || value.type == ZX_BOOLEAN) {
    return;
  }
  if (value.type == ZX_ARRAY) {
    for (size_t i = 0; i < value.heap->length; i++) {
      build(web, value.heap->items[i], parent, depth);
    }
    return;
  }
  if (value.type != ZX_OBJECT) {
    zx_error("Three children must be three elements");
  }
  ZxValue props = get(web, value, "props"), name = get(web, value, "tag");
  if (props.type != ZX_OBJECT || name.type != ZX_STRING) {
    zx_error("invalid Three element");
  }
  ZxValue when = get(web, props, "when");
  if (when.type != ZX_VOID && !zx_truth(evaluate(web, when))) {
    return;
  }
  Bundle *bundle = web->bundle;
  if (bundle->nnode >= BUNDLE_MAX_NODE) {
    zx_error("too many UI elements");
  }
  int at = bundle->nnode++;
  Node *node = &bundle->node[at];
  memset(node, 0, sizeof *node);
  node->parent = parent;
  web->props[at] = props;
  node->event = get(web, props, "onClick").type == ZX_FUNCTION ? 0 : 0xffff;
  node->context_event =
      get(web, props, "onContextMenu").type == ZX_FUNCTION ? 0 : 0xffff;
  node->wheel_event = get(web, props, "onWheel").type == ZX_FUNCTION ? 0 : 0xffff;
  for (int i = 0; i < 6; i++) {
    node->pointer_event[i] =
        get(web, props, pointer_events[i]).type == ZX_FUNCTION ? 0 : 0xffff;
  }
  char *tag = zx_to_utf8(web->runtime, name);
  ZxScene3dValues values = {web->runtime, web, evaluate, image_value};
  node->scene3d = zx_scene3d_properties(&values, tag, props);
  free(tag);
  if (!node->scene3d || (parent < 0 && !scene3d_is_root(node->scene3d))) {
    zx_error("Three children must be three elements inside threeCanvas");
  }
  if (parent >= 0) {
    Node *owner = &bundle->node[parent];
    owner->nkids++;
  }
  build(web, get(web, value, "children"), at, depth + 1);
}

static UI_NATIVE(update) {
  UI_SCOPE;
  WebThree *web = context(args, count);
  if (count != 4 || args[2].type != ZX_NUMBER || args[3].type != ZX_NUMBER) {
    zx_error("Three update needs an element, width and height");
  }
  int width = (int)args[2].number, height = (int)args[3].number;
  if (width <= 0 || height <= 0 || width > 16384 || height > 16384) {
    zx_error("invalid Three canvas size");
  }
  clear_nodes(web);
  web->generation++;
  build(web, args[1], -1, 0);
  bundle_link_children(web->bundle);
  if (!web->bundle->nnode) {
    zx_error("Three canvas is missing");
  }
  web->bundle->scene.nimage = web->bundle->scene.npaint = web->bundle->scene.nbutton =
      0;
  if (web->capture_id && *web->capture_id) {
    web->capture = -1;
    for (int i = 0; i < web->bundle->nnode; i++) {
      ZxValue id = evaluate(web, get(web, web->props[i], "id"));
      if (id.type == ZX_STRING) {
        char *text = zx_to_utf8(r, id);
        int matches = !strcmp(text, web->capture_id);
        free(text);
        if (matches) {
          web->capture = i;
          break;
        }
      }
    }
  } else if (web->capture >= web->bundle->nnode) {
    web->capture = -1;
  }
  scene3d_layout(web->bundle, 0, 0, 0, width, height);
  emscripten_set_canvas_element_size(web->selector, width, height);
  ZxValue missing = zx_array(r, NULL, 0);
  u_keep(s, missing);
  for (WebTexture *image = web->textures; image; image = image->next) {
    if (image->used == web->generation && !image->rgba) {
      zx_set(r, missing, zx_number(missing.heap->length), zx_number(image->id));
    }
  }
  UI_RETURN(missing);
}

static UI_NATIVE(set_texture) {
  UI_SCOPE;
  WebThree *web = context(args, count);
  if (count != 5 || args[1].type != ZX_NUMBER || args[2].type != ZX_NUMBER ||
      args[3].type != ZX_NUMBER || args[4].type != ZX_STRING) {
    zx_error("invalid Three texture pixels");
  }
  int width = (int)args[2].number, height = (int)args[3].number;
  if (width <= 0 || height <= 0 || width > 16384 || height > 16384 ||
      (uint64_t)width * height > 16777216 ||
      args[4].heap->length != (size_t)width * height * 4) {
    zx_error("invalid Three texture dimensions");
  }
  WebTexture *image = texture(web, (int)args[1].number);
  size_t size = (size_t)width * height * 4;
  unsigned char *rgba = malloc(size);
  if (!rgba) {
    zx_error("cannot allocate Three texture pixels");
  }
  for (size_t i = 0; i < size; i++) {
    uint16_t byte = args[4].heap->text[i];
    if (byte > 255) {
      free(rgba);
      zx_error("invalid Three texture byte");
    }
    rgba[i] = (unsigned char)byte;
  }
  free(image->rgba);
  image->rgba = rgba;
  image->width = width;
  image->height = height;
  UI_RETURN(zx_void());
}

static UI_NATIVE(set_png) {
  UI_SCOPE;
  WebThree *web = context(args, count);
  if (count != 3 || args[1].type != ZX_NUMBER || args[2].type != ZX_STRING) {
    zx_error("invalid Three PNG texture");
  }
  size_t size = args[2].heap->length;
  unsigned char *bytes = malloc(size ? size : 1);
  if (!bytes) {
    zx_error("cannot allocate Three PNG bytes");
  }
  for (size_t i = 0; i < size; i++) {
    uint16_t byte = args[2].heap->text[i];
    if (byte > 255) {
      free(bytes);
      zx_error("invalid Three PNG byte");
    }
    bytes[i] = (unsigned char)byte;
  }
  AppImage source = {.bytes = bytes, .length = size};
  int width, height;
  unsigned char *rgba = three_png_pixels(&source, &width, &height);
  free(bytes);
  if (!rgba) {
    zx_error("cannot decode Three PNG texture");
  }
  WebTexture *image = texture(web, (int)args[1].number);
  free(image->rgba);
  image->rgba = rgba;
  image->width = width;
  image->height = height;
  UI_RETURN(zx_void());
}

static UI_NATIVE(draw) {
  UI_SCOPE;
  WebThree *web = context(args, count);
  if (!web->bundle->scene.nimage) {
    zx_error("Three scene has not been updated");
  }
  drawing = web;
  three_surface_draw(web->surface, web->bundle->scene.image[0].scene3d);
  three_surface_present(web->surface);
  drawing = NULL;
  UI_RETURN(zx_void());
}

static int call(WebThree *web, int at, const char *name, ZxValue payload,
                int *invoked) {
  ZxValue handler = get(web, web->props[at], name);
  if (handler.type != ZX_FUNCTION) {
    return 0;
  }
  *invoked = 1;
  return zx_truth(zx_event_call(web->runtime, handler, payload));
}

static int input_number(WebThree *web, ZxValue input, const char *key) {
  ZxValue value = get(web, input, key);
  return value.type == ZX_NUMBER ? (int)value.number : 0;
}

static ZxValue payload(WebThree *web, const char *name, ZxValue input) {
  ZxRuntime *r = web->runtime;
  int x = input_number(web, input, "clientX");
  int y = input_number(web, input, "clientY");
  unsigned modifiers = (zx_truth(get(web, input, "shiftKey")) ? PlatformShift : 0) |
                       (zx_truth(get(web, input, "ctrlKey")) ? PlatformControl : 0) |
                       (zx_truth(get(web, input, "altKey")) ? PlatformAlt : 0);
  if (!strcmp(name, "onClick")) {
    return zx_click_event(r, x, y, input_number(web, input, "detail"), modifiers);
  }
  if (!strcmp(name, "onWheel")) {
    return zx_wheel_event(r, x, y, input_number(web, input, "pixels"), modifiers);
  }
  char *type = zx_to_utf8(r, get(web, input, "pointerType"));
  ZxValue result = zx_pointer_event(r, x, y, !strcmp(name, "onContextMenu") ? 2 : 0,
                                    modifiers, type);
  free(type);
  return result;
}

static int hover(WebThree *web, int hit, ZxValue event, int *invoked) {
  if (web->capture >= 0) {
    return 0;
  }
  int nnode = web->bundle->nnode;
  if (nnode > 0) {
    memset(web->inside, 0, (size_t)nnode);
  }
  for (int at = hit; at >= 0 && at < nnode; at = web->bundle->node[at].parent) {
    web->inside[at] = 1;
  }
  int handled = 0;
  for (int at = web->bundle->nnode - 1; at >= 0; at--) {
    if (at < nnode && web->hover[at] && !web->inside[at]) {
      handled |= call(web, at, "onPointerLeave", event, invoked);
    }
  }
  for (int at = 0; at < web->bundle->nnode && at < nnode; at++) {
    if (web->inside[at] && !web->hover[at]) {
      handled |= call(web, at, "onPointerEnter", event, invoked);
    }
  }
  if (nnode > 0) {
    memcpy(web->hover, web->inside, (size_t)nnode);
  }
  if (web->hover_count > nnode) {
    memset(web->hover + nnode, 0, (size_t)(web->hover_count - nnode));
  }
  web->hover_count = nnode;
  return handled;
}

static UI_NATIVE(event) {
  UI_SCOPE;
  WebThree *web = context(args, count);
  if (count != 5 || args[1].type != ZX_STRING || args[2].type != ZX_NUMBER ||
      args[3].type != ZX_NUMBER || args[4].type != ZX_OBJECT) {
    zx_error("invalid Three pointer event");
  }
  char *name = zx_to_utf8(r, args[1]);
  ZxValue event = payload(web, name, args[4]);
  u_keep(s, event);
  int x = (int)args[2].number, y = (int)args[3].number, hit = -1;
  Bundle *bundle = web->bundle;
  if (strcmp(name, "onPointerLeave") && x >= 0 && y >= 0 && bundle->scene.nimage &&
      x < bundle->scene.image[0].w && y < bundle->scene.image[0].h) {
    for (int i = bundle->scene.nbutton - 1; i >= 0; i--) {
      int at = bundle->scene.button[i].arg;
      if (scene3d_hit(bundle, at, x, y)) {
        hit = at;
        break;
      }
    }
    if (hit < 0 && bundle->nnode) {
      hit = 0;
    }
  }
  int invoked = 0, handled = 0;
  if (!strcmp(name, "onPointerDown") || !strcmp(name, "onPointerMove") ||
      !strcmp(name, "onPointerLeave")) {
    handled |= hover(web, hit, event, &invoked);
  }
  if (!strcmp(name, "onPointerDown")) {
    int at = hit, clickable = 0;
    while (at > 0 && bundle->node[at].pointer_event[0] == 0xffff) {
      clickable |= bundle->node[at].event != 0xffff;
      at = bundle->node[at].parent;
    }
    /* A mesh that takes taps keeps its click instead of starting a canvas drag. */
    if (at >= 0 && !(at == 0 && clickable) &&
        bundle->node[at].pointer_event[0] != 0xffff) {
      web->capture = at;
      free(web->capture_id);
      ZxValue id = evaluate(web, get(web, web->props[at], "id"));
      web->capture_id = id.type == ZX_STRING ? zx_to_utf8(r, id) : NULL;
      handled |= call(web, at, name, event, &invoked);
    }
  } else if (!strcmp(name, "onPointerUp") || !strcmp(name, "onPointerCancel")) {
    if (web->capture >= 0 && web->capture < bundle->nnode) {
      handled |= call(web, web->capture, name, event, &invoked);
    }
    web->capture = -1;
    free(web->capture_id);
    web->capture_id = NULL;
    ZxValue type = get(web, event, "pointerType");
    char *pointer_type = type.type == ZX_STRING ? zx_to_utf8(r, type) : NULL;
    int touch = pointer_type && !strcmp(pointer_type, "touch");
    free(pointer_type);
    handled |= hover(web, touch || !strcmp(name, "onPointerCancel") ? -1 : hit, event,
                     &invoked);
  } else if (strcmp(name, "onPointerLeave")) {
    int target =
        !strcmp(name, "onPointerMove") && web->capture >= 0 ? web->capture : hit;
    for (int at = target; at >= 0 && at < bundle->nnode; at = bundle->node[at].parent) {
      int result = call(web, at, name, event, &invoked);
      handled |= result;
      if (result && (!strcmp(name, "onClick") || !strcmp(name, "onContextMenu") ||
                     !strcmp(name, "onWheel"))) {
        break;
      }
    }
  }
  free(name);
  UI_RETURN(
      zx_number((invoked ? 1 : 0) | (handled ? 2 : 0) | (web->capture >= 0 ? 4 : 0)));
}

static UI_NATIVE(dispose) {
  UI_SCOPE;
  WebThree *web = zx_check_userdata(args, count, 0, &web_class, "Three WebGL host");
  close_web(web);
  UI_RETURN(zx_void());
}

void zx_three_web_register(ZxRuntime *r, void *host) {
  (void)host;
  zx_register_native(r, "three.web.create", create);
  zx_register_native(r, "three.web.update", update);
  zx_register_native(r, "three.web.texture", set_texture);
  zx_register_native(r, "three.web.png", set_png);
  zx_register_native(r, "three.web.draw", draw);
  zx_register_native(r, "three.web.event", event);
  zx_register_native(r, "three.web.dispose", dispose);
}

static GpuThreeCache *frames;
static ThreeSurface *presented;

/* The browser decodes every format but PNG, and only later. Until all pictures
 * of a scene are there, its canvas keeps the frame it showed before. */
enum { PictureDecoding, PictureReady, PictureFailed };

typedef struct {
  const unsigned char *bytes;
  size_t length;
  int resource, token, state, width, height;
  unsigned used;
  unsigned char *rgba;
} Picture;

static struct {
  Picture *items;
  size_t count, capacity, decoding;
  int token, missing;
} pictures;

/* The frame each canvas shows, by the canvas's place in the window. */
static struct {
  GpuThreeFrame **items;
  size_t count, capacity, next;
} shown;

/* Counts the window's frames, to find what the latest one did not use. */
static unsigned captures;

EM_JS_DEPS(three_picture_decode, "$UTF8ToString");
/* clang-format off */
EM_JS(void, three_picture_decode, (int token, const void *bytes, size_t length, const char *mime), {
  const done = (pixels, width, height) => {
    const out = pixels ? _zx_three_picture_buffer(pixels.length) : 0;
    if (out) {
      HEAPU8.set(pixels, out);
    }
    _zx_three_picture_ready(token, out, width, height);
  };
  const source = new Blob([HEAPU8.slice(bytes, bytes + length)], { type: UTF8ToString(mime) });
  createImageBitmap(source, { premultiplyAlpha: "none", colorSpaceConversion: "none" })
    .then((bitmap) => {
      const width = bitmap.width;
      const height = bitmap.height;
      if (width > 16384 || height > 16384 || width * height > 16777216) {
        bitmap.close();
        return done(null, 0, 0);
      }
      const context = new OffscreenCanvas(width, height).getContext("2d", { willReadFrequently: true });
      context.drawImage(bitmap, 0, 0);
      bitmap.close();
      done(context.getImageData(0, 0, width, height).data, width, height);
    })
    .catch(() => done(null, 0, 0));
});
/* clang-format on */

EMSCRIPTEN_KEEPALIVE unsigned char *zx_three_picture_buffer(size_t bytes) {
  return malloc(bytes);
}

EMSCRIPTEN_KEEPALIVE void zx_three_picture_ready(int token, unsigned char *rgba,
                                                 int width, int height) {
  for (size_t i = 0; i < pictures.count; i++) {
    Picture *p = &pictures.items[i];
    if (p->token == token && p->state == PictureDecoding) {
      p->state = rgba ? PictureReady : PictureFailed;
      p->rgba = rgba;
      p->width = width;
      p->height = height;
      if (!--pictures.decoding) {
        web_images_changed();
      }
      return;
    }
  }
  free(rgba);
}

static Picture *picture(const AppImage *image) {
  for (size_t i = 0; i < pictures.count; i++) {
    Picture *p = &pictures.items[i];
    if (p->resource == image->resource && p->bytes == image->bytes &&
        p->length == image->length) {
      p->used = captures;
      return p;
    }
  }
  if (pictures.count == pictures.capacity) {
    size_t capacity = pictures.capacity ? pictures.capacity * 2 : 16;
    Picture *grown = realloc(pictures.items, capacity * sizeof *grown);
    if (!grown) {
      zx_error("cannot allocate Three textures");
    }
    pictures.items = grown;
    pictures.capacity = capacity;
  }
  Picture *p = &pictures.items[pictures.count++];
  *p = (Picture){.bytes = image->bytes,
                 .length = image->length,
                 .resource = image->resource,
                 .token = ++pictures.token,
                 .used = captures};
  pictures.decoding++;
  three_picture_decode(p->token, p->bytes, p->length, image->mime);
  return p;
}

/* A loader hears of a damaged picture. A packaged one is reported here, and its
 * material is drawn without it. */
static unsigned char *damaged(const AppImage *image, int *width, int *height) {
  if (image->load) {
    return NULL;
  }
  fprintf(stderr, "three: cannot decode texture %d (%s, %zu bytes)\n", image->resource,
          image->mime, image->length);
  unsigned char *white = malloc(4);
  if (white) {
    memset(white, 255, 4);
    *width = *height = 1;
  }
  return white;
}

static int browser_picture(const AppImage *image) {
  return strcmp(image->mime, "image/png") && strcmp(image->mime, "image/x-ziran-rgba");
}

static unsigned char *frame_pixels(const AppImage *image, int *width, int *height) {
  if (!image->mime || !image->bytes) {
    return NULL;
  }
  if (!strcmp(image->mime, "image/png")) {
    unsigned char *rgba = three_png_pixels(image, width, height);
    return rgba ? rgba : damaged(image, width, height);
  }
  if (browser_picture(image)) {
    Picture *p = picture(image);
    if (p->state == PictureDecoding) {
      pictures.missing = 1;
      *width = -1;
      return NULL;
    }
    if (p->state == PictureFailed) {
      return damaged(image, width, height);
    }
    unsigned char *rgba = p->rgba;
    *width = p->width;
    *height = p->height;
    *p = pictures.items[--pictures.count];
    return rgba;
  }
  if (image->length < 8) {
    return NULL;
  }
  const unsigned char *b = image->bytes;
  unsigned w = b[0] | b[1] << 8 | b[2] << 16 | (unsigned)b[3] << 24;
  unsigned h = b[4] | b[5] << 8 | b[6] << 16 | (unsigned)b[7] << 24;
  if (!w || !h || w > 16384 || h > 16384 || image->length - 8 != (size_t)w * h * 4) {
    return NULL;
  }
  unsigned char *rgba = malloc(image->length - 8);
  if (!rgba) {
    zx_error("cannot allocate Three texture pixels");
  }
  memcpy(rgba, b + 8, image->length - 8);
  *width = (int)w;
  *height = (int)h;
  return rgba;
}

static GpuThreeFrame **next_canvas(void) {
  if (shown.next == shown.capacity) {
    size_t capacity = shown.capacity ? shown.capacity * 2 : 8;
    GpuThreeFrame **grown = realloc(shown.items, capacity * sizeof *grown);
    if (!grown) {
      zx_error("cannot allocate Three canvases");
    }
    shown.items = grown;
    shown.capacity = capacity;
  }
  if (shown.next == shown.count) {
    shown.items[shown.count++] = NULL;
  }
  return &shown.items[shown.next++];
}

void *web_scene3d_capture(const AppImage *image) {
  if (!frames && !(frames = gpu_three_cache_create(frame_pixels))) {
    return NULL;
  }
  GpuThreeFrame **earlier = next_canvas();
  const Scene3d *scene = image->scene3d;
  pictures.missing = 0;
  GpuThreeFrame *frame = gpu_three_frame(frames, scene);
  if (frame) {
    gpu_three_frame_release(*earlier);
    *earlier = gpu_three_frame_retain(frame);
    return frame;
  }
  if (!pictures.missing) {
    return NULL;
  }
  const Scene3d *old = gpu_three_frame_scene(*earlier);
  if (old && old->width == scene->width && old->height == scene->height &&
      gpu_three_frame_usable(*earlier)) {
    frame = gpu_three_frame_retain(*earlier);
  } else {
    Scene3d empty = *scene;
    empty.draws = NULL;
    empty.lights = NULL;
    empty.draw_count = empty.light_count = 0;
    empty.has_background = 0;
    frame = gpu_three_frame(frames, &empty);
  }
  return frame;
}

/* The window's frame is complete: free what it did not use. */
void web_scene3d_captured(void) {
  size_t kept = 0;
  for (size_t i = 0; i < pictures.count; i++) {
    Picture *p = &pictures.items[i];
    if (p->state == PictureDecoding || p->used == captures) {
      pictures.items[kept++] = *p;
    } else {
      free(p->rgba);
    }
  }
  pictures.count = kept;
  while (shown.count > shown.next) {
    gpu_three_frame_release(shown.items[--shown.count]);
  }
  shown.next = 0;
  captures++;
}

void web_scene3d_release(void *frame) {
  gpu_three_frame_release(frame);
}

static int draw_canvas(void *frame, unsigned framebuffer, int width, int height,
                       int samples) {
  if (!gpu_three_frame_usable(frame)) {
    three_surface_empty(framebuffer); /* the page is drawn again with a new context */
    return 1;
  }
  if (!presented) {
    presented = three_surface_create(gpu_three_picture_take);
    three_surface_pictures(presented,
                           (ThreePictures){.wanted = gpu_three_picture_wanted,
                                           .gone = gpu_three_picture_gone});
  }
  const Scene3d *scene = gpu_three_frame_scene(frame);
  if (samples) {
    /* The compositor supplied the full sampling dimensions and depth buffer. */
    three_surface_draw_grid(presented, scene, framebuffer, width, height);
  } else {
    three_surface_draw_frame(presented, scene, gpu_three_frame_serial(frame),
                             framebuffer, width, height);
  }
  return 1;
}

int web_scene3d_draw(void *user, void *frame, unsigned framebuffer, int width,
                     int height) {
  (void)user;
  return draw_canvas(frame, framebuffer, width, height, 0);
}

int web_scene3d_samples(void *user, void *frame, unsigned framebuffer, int width,
                        int height) {
  (void)user;
  return draw_canvas(frame, framebuffer, width, height, 1);
}

/* What the surface had on the graphics chip went with the context. */
void web_scene3d_lost(void) {
  three_surface_destroy(presented);
  presented = NULL;
}

void web_scene3d_close(void) {
  web_scene3d_lost();
  for (size_t i = 0; i < shown.count; i++) {
    gpu_three_frame_release(shown.items[i]);
  }
  free(shown.items);
  memset(&shown, 0, sizeof shown);
  gpu_three_cache_destroy(frames);
  frames = NULL;
  for (size_t i = 0; i < pictures.count; i++) {
    free(pictures.items[i].rgba);
  }
  pictures.count = pictures.decoding = 0;
}
