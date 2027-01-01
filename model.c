#include "model.h"
#include "zx/heap.h"
#include "zx/scene3d_values.h"
#include "../gltf/gltf.h"
#include "../ui/native.h"

#include <float.h>
#include <stdint.h>

#if defined(__ANDROID__) && ZIRAN_ANDROID_FRAME_TIMING
#include "runtime/threading.h"
#include <android/log.h>
#define MODEL_START double model_start = zx_executor_clock()
#define MODEL_SPAN(stage, length)                                                      \
  __android_log_print(ANDROID_LOG_INFO, "ZX_MODEL",                                    \
                      "stage=%s bytes=%zu start=%.0f end=%.0f", stage,                 \
                      (size_t)(length), model_start * 1e6, zx_executor_clock() * 1e6)
#else
#define MODEL_START ((void)0)
#define MODEL_SPAN(stage, length) ((void)0)
#endif

/* A page in a browser has no thread for reading a model beside the program. */
#if !defined(__EMSCRIPTEN__) || defined(__EMSCRIPTEN_PTHREADS__)
#define MODEL_THREADS 1
#include <pthread.h>
#endif

typedef struct {
  const unsigned char *bytes;
  size_t size;
  const char *mime;
  int owned;
} ModelBuffer;

typedef struct ThreeModel ThreeModel;
typedef struct ReadAhead ReadAhead;

/* A parsed file. Every model of the same resource shares it. */
typedef struct Asset {
  struct Asset *next;
  const unsigned char *bytes; /* of the resource, NULL for other data */
  ZxGltfModel *gltf;
  int users;
  ReadAhead *ahead;
} Asset;

/* The worker borrows the immutable payload, never the movable resource table. */
struct ReadAhead {
  Asset *asset;
  ZxGltfModel *gltf;
  const unsigned char *bytes;
  size_t size;
  int reading, done;
#ifdef MODEL_THREADS
  pthread_t thread;
  ZxRuntime *runtime;
  ReadAhead *next;
  void (*close_services)(ZxRuntime *);
#endif
};

static Asset *assets;

typedef struct {
  ZxRuntime *runtime;
  ThreeModel *models;
  int base;
} Models;

/* A material can outlive its model during scene replacement. Keep the last
 * published values alive independently of the model's working matrices. */
typedef struct ModelUniform {
  Scene3dUniformSource source;
  const float *input;
  struct ModelUniform *next;
} ModelUniform;

struct ThreeModel {
  Models *owner;
  ThreeModel *next;
  Asset *shared;
  const ZxGltfModel *asset;
  unsigned char *owned_bytes;
  float (*rotations)[4];
  float (*next_rotations)[4];
  float (*world)[16];
  float (*palette)[16];
  ModelBuffer *buffers;
  size_t count, capacity;
  int first, image_first;
  ModelUniform *uniforms;
  float revision;
  int has_blink;
  float blink, opacity;
};

/* Avoid reusing IDs after collection: a renderer may still cache their VBOs. */
static int next_handle = 1;

static int model_load(void *context, int id, const unsigned char **bytes, size_t *size,
                      const char **mime, int *edge) {
  Models *owner = context;
  id -= owner->base;
  for (ThreeModel *model = owner->models; model; model = model->next) {
    int image = id - model->image_first;
    if (image >= 0 && image < model->asset->image_count) {
      const ZxGltfImage *source = &model->asset->images[image];
      *bytes = source->data;
      *size = source->length;
      *mime = source->mime;
    } else if (id >= model->first && (size_t)(id - model->first) < model->count) {
      const ModelBuffer *buffer = &model->buffers[id - model->first];
      *bytes = buffer->bytes;
      *size = buffer->size;
      *mime = buffer->mime;
    } else {
      continue;
    }
    *edge = 0;
    return 1;
  }
  return 0;
}

static void asset_release(Asset *asset) {
  if (!asset || --asset->users) {
    return;
  }
  Asset **link = &assets;
  while (*link != asset) {
    link = &(*link)->next;
  }
  *link = asset->next;
  zx_gltf_free(asset->gltf);
  free(asset);
}

static Asset *asset_add(const unsigned char *bytes, ZxGltfModel *gltf) {
  Asset *asset = calloc(1, sizeof *asset);
  if (!asset) {
    zx_gltf_free(gltf);
    zx_error("three: cannot allocate glTF model data");
  }
  *asset = (Asset){.next = assets, .bytes = bytes, .gltf = gltf, .users = 1};
  return assets = asset;
}

static Asset *asset_find(const unsigned char *bytes) {
  Asset *asset = assets;
  while (asset && asset->bytes != bytes) {
    asset = asset->next;
  }
  return asset;
}

static void dispose_model(void *data) {
  ThreeModel *model = data;
  Models *owner = model->owner;
  if (owner) {
    ThreeModel **link = &owner->models;
    while (*link != model) {
      link = &(*link)->next;
    }
    *link = model->next;
    if (!owner->models) {
      zx_image_provider_close(owner->runtime, owner);
      free(owner);
    }
  }
  for (size_t slot = 0; slot < model->count; slot++) {
    if (model->buffers[slot].owned) {
      free((void *)model->buffers[slot].bytes);
    }
  }
  free(model->buffers);
  free(model->rotations);
  free(model->next_rotations);
  while (model->uniforms) {
    ModelUniform *item = model->uniforms;
    model->uniforms = item->next;
    scene3d_uniform_release(&item->source);
  }
  free(model->world);
  free(model->palette);
  asset_release(model->shared);
  free(model->owned_bytes);
  free(model);
}

static const ZxClass model_class = {"three.SkinnedModel", dispose_model, NULL};

static void *allocate(size_t count, size_t size) {
  void *result = calloc(count ? count : 1, size);
  if (!result) {
    zx_error("three: cannot allocate glTF model data");
  }
  return result;
}

static int reserve_handles(size_t count) {
  if (count > (size_t)(ZX_IMAGE_SPAN - next_handle)) {
    zx_error("three: too many glTF buffers");
  }
  int first = next_handle;
  next_handle += (int)count;
  return first;
}

static void register_model(ZxRuntime *r, ThreeModel *model, ZxValue images,
                           ZxValue resource) {
  /* A program resource always has the same embedded images. Share only their
   * IDs across instances. model_load resolves the bytes from a live model.
   * Arrays and strings have no resource identity, and poses are per instance. */
  const ZxGltfModel *asset = model->asset;
  if (asset->image_count) {
    ZxValue first = resource.type == ZX_NUMBER && resource.number < images.heap->length
                        ? images.heap->items[(size_t)resource.number]
                        : zx_void();
    if (first.type == ZX_NUMBER) {
      model->image_first = (int)first.number;
    } else {
      model->image_first = reserve_handles((size_t)asset->image_count);
      if (resource.type == ZX_NUMBER) {
        size_t index = (size_t)resource.number;
        zx_reserve_values(r, images.heap, index + 1);
        while (images.heap->length <= index) {
          images.heap->items[images.heap->length++] = zx_void();
        }
        images.heap->items[index] = zx_number(model->image_first);
      }
    }
  }
  model->capacity = (size_t)asset->skin_count + (model->has_blink ? 256 : 128);
  model->first = reserve_handles(model->capacity);
  model->buffers = allocate(model->capacity, sizeof *model->buffers);
  Models *owner = NULL;
  int available = 0;
  for (int slot = 0; slot < ZX_IMAGE_PROVIDERS; slot++) {
    available |= !r->image_providers[slot].load;
    if (r->image_providers[slot].load == model_load) {
      owner = r->image_providers[slot].host;
      break;
    }
  }
  if (!owner) {
    /* Register only after confirming the runtime has a free slot. */
    if (!available) {
      zx_error("three: no model buffer provider slot is available");
    }
    owner = allocate(1, sizeof *owner);
    owner->runtime = r;
    owner->base = zx_image_provider(r, model_load, NULL, owner);
  }
  model->owner = owner;
  model->next = owner->models;
  owner->models = model;
}

static int add_buffer(ThreeModel *model, ModelBuffer buffer) {
  if (model->count == model->capacity) {
    zx_error("three: glTF buffer capacity exceeded");
  }
  int id = model->owner->base + model->first + (int)model->count;
  model->buffers[model->count++] = buffer;
  return id;
}

#ifdef MODEL_THREADS
static void *read_run(void *data) {
  ReadAhead *ahead = data;
  char error[256];
  MODEL_START;
  ahead->gltf = zx_gltf_load(ahead->bytes, ahead->size, error, sizeof error);
  MODEL_SPAN("worker", ahead->size);
  __atomic_store_n(&ahead->done, 1, __ATOMIC_RELEASE);
  return NULL;
}

/* zx_dispose closes services before freeing program bytes, but finalizes userdata
 * afterwards. Chain the host's close callback only while workers are outstanding.
 * Runtime operations are serialized by their owner. The lock only protects the
 * list across runtimes and is never held during a join or a host callback. */
static pthread_mutex_t reads_lock = PTHREAD_MUTEX_INITIALIZER;
static ReadAhead *running;

static ReadAhead *first_read(ZxRuntime *r) {
  ReadAhead *p = running;
  while (p && p->runtime != r) {
    p = p->next;
  }
  return p;
}

static void join_read(ReadAhead *ahead) {
  pthread_join(ahead->thread, NULL);
  ahead->reading = 0;
  pthread_mutex_lock(&reads_lock);
  ReadAhead **link = &running;
  while (*link != ahead) {
    link = &(*link)->next;
  }
  *link = ahead->next;
  if (!first_read(ahead->runtime)) {
    ahead->runtime->close_services = ahead->close_services;
  }
  pthread_mutex_unlock(&reads_lock);
}

static void close_reads(ZxRuntime *r) {
  for (;;) {
    pthread_mutex_lock(&reads_lock);
    ReadAhead *ahead = first_read(r);
    pthread_mutex_unlock(&reads_lock);
    if (!ahead) {
      break;
    }
    join_read(ahead);
    zx_gltf_free(ahead->gltf);
    ahead->gltf = NULL;
  }
  if (r->close_services) {
    r->close_services(r);
  }
}

static void start_read(ZxRuntime *r, ReadAhead *ahead, const ZxResource *resource) {
  ahead->bytes = resource->bytes;
  ahead->size = resource->length;
  ahead->done = 0;
  ahead->reading = !pthread_create(&ahead->thread, NULL, read_run, ahead);
  if (ahead->reading) {
    pthread_mutex_lock(&reads_lock);
    ReadAhead *other = first_read(r);
    ahead->runtime = r;
    ahead->close_services = other ? other->close_services : r->close_services;
    ahead->next = running;
    running = ahead;
    r->close_services = close_reads;
    pthread_mutex_unlock(&reads_lock);
  }
}

/* Waits for the thread. A file that it could not read is parsed again by the model that
 * needs it, which reports the fault. */
static void read_end(ReadAhead *ahead) {
  MODEL_START;
  join_read(ahead);
  MODEL_SPAN("join", ahead->size);
  ZxGltfModel *gltf = ahead->gltf;
  ahead->gltf = NULL;
  if (gltf) {
    ahead->asset = asset_add(ahead->bytes, gltf);
    ahead->asset->ahead = ahead;
  }
}
#endif

static void dispose_read(void *data) {
  ReadAhead *ahead = data;
#ifdef MODEL_THREADS
  if (ahead->reading) {
    join_read(ahead);
    zx_gltf_free(ahead->gltf);
  }
#endif
  if (ahead->asset) {
    ahead->asset->ahead = NULL;
    asset_release(ahead->asset);
  }
  free(ahead);
}

static const ZxClass read_class = {"three.ModelRead", dispose_read, NULL};

static const ZxResource *model_resource(UiScope *s, ZxValue data, ZxValue *id) {
  *id = data.type == ZX_OBJECT ? u_get(s, data, "__ziranResource") : zx_void();
  ZxProgram *program = &s->runtime->program;
  if (id->type != ZX_NUMBER ||
      !(id->number >= 0 && id->number < program->resource_count) ||
      floor(id->number) != id->number) {
    zx_error("three: model bytes must be a resource, byte string or byte array");
  }
  return &program->resources[(uint32_t)id->number];
}

/* The list of reads, one place for each resource. */
static ZxValue *read_place(ZxRuntime *r, ZxValue reads, size_t index) {
  zx_reserve_values(r, reads.heap, index + 1);
  while (reads.heap->length <= index) {
    reads.heap->items[reads.heap->length++] = zx_void();
  }
  return &reads.heap->items[index];
}

ZxValue zx_three_model_ready(ZxRuntime *r, ZxValue self, const ZxValue *args,
                             size_t count);

UI_NATIVE(zx_three_model_ready) {
  UI_SCOPE;
  ZxValue id;
  const ZxResource *resource = model_resource(s, count == 1 ? args[0] : zx_void(), &id);
#ifdef MODEL_THREADS
  ZxValue reads = self.heap->items[0];
  ZxValue *place = read_place(r, reads, (size_t)id.number);
  ReadAhead *ahead =
      place->type == ZX_VOID ? NULL : zx_userdata_data(*place, &read_class);
  if (ahead && ahead->reading) {
    if (!__atomic_load_n(&ahead->done, __ATOMIC_ACQUIRE)) {
      UI_RETURN(zx_boolean(0));
    }
    read_end(ahead);
    UI_RETURN(zx_boolean(1));
  }
  if (asset_find(resource->bytes) || resource->length > ZX_GLTF_BYTES_MAX) {
    UI_RETURN(zx_boolean(1));
  }
  if (!ahead) {
    ahead = allocate(1, sizeof *ahead);
    ZxValue value = u_keep(s, zx_userdata(r, &read_class, ahead, zx_void()));
    *read_place(r, reads, (size_t)id.number) = value;
  }
  start_read(r, ahead, resource);
  UI_RETURN(zx_boolean(!ahead->reading));
#else
  (void)resource;
  (void)self;
  UI_RETURN(zx_boolean(1));
#endif
}

/* The parsed file of a resource, when there is one. */
static Asset *asset_ready(UiScope *s, ZxValue reads, ZxValue id,
                          const unsigned char *bytes) {
#ifdef MODEL_THREADS
  ZxValue *place = read_place(s->runtime, reads, (size_t)id.number);
  ReadAhead *ahead =
      place->type == ZX_VOID ? NULL : zx_userdata_data(*place, &read_class);
  if (ahead && ahead->reading) {
    read_end(ahead);
  }
#else
  (void)s;
  (void)reads;
  (void)id;
#endif
  Asset *asset = asset_find(bytes);
  if (asset && asset->ahead) {
    /* From here on it lives as long as the models that use it. */
    asset->ahead->asset = NULL;
    asset->ahead = NULL;
  } else if (asset) {
    asset->users++;
  }
  return asset;
}

static ZxValue load_asset(UiScope *s, ThreeModel *model, ZxValue data, ZxValue reads) {
  ZxValue resource_id = zx_void();
  const unsigned char *bytes;
  size_t size;
  if (data.type == ZX_OBJECT) {
    const ZxResource *resource = model_resource(s, data, &resource_id);
    bytes = resource->bytes;
    size = resource->length;
    MODEL_START;
    model->shared = asset_ready(s, reads, resource_id, bytes);
    if (model->shared) {
      MODEL_SPAN("reuse", size);
      model->asset = model->shared->gltf;
      return resource_id;
    }
  } else if (data.type == ZX_ARRAY || data.type == ZX_STRING) {
    size = data.heap->length;
    if (size > ZX_GLTF_BYTES_MAX) {
      zx_error("three: glTF model exceeds the size limit");
    }
    model->owned_bytes = allocate(size, 1);
    bytes = model->owned_bytes;
    for (size_t index = 0; index < size; index++) {
      ZxValue item = data.type == ZX_STRING ? zx_number(data.heap->text[index])
                                            : data.heap->items[index];
      if (item.type != ZX_NUMBER || !(item.number >= 0 && item.number <= 255) ||
          item.number != floor(item.number)) {
        zx_error("three: model bytes must be in the range 0–255");
      }
      model->owned_bytes[index] = (unsigned char)item.number;
    }
  } else {
    zx_error("three: model bytes must be a resource, byte string or byte array");
  }
  char error[256];
  MODEL_START;
  ZxGltfModel *gltf = zx_gltf_load(bytes, size, error, sizeof error);
  MODEL_SPAN("sync", size);
  if (!gltf) {
    zx_error("three: %s", error);
  }
  model->shared = asset_add(data.type == ZX_OBJECT ? bytes : NULL, gltf);
  model->asset = gltf;
  return resource_id;
}

static const char *pose_name(const ZxGltfModel *asset, int i) {
  return i < ZX_GLTF_BONE_COUNT ? zx_gltf_bone_name((ZxGltfBone)i)
                                : asset->nodes[i - ZX_GLTF_BONE_COUNT].name;
}

/* Keep the immutable lookup names in the children closure. The pose and
 * its properties can change on every evaluation, including through getters. */
static ZxValue pose_keys(UiScope *s, const ZxGltfModel *asset, ZxValue pose) {
  if (pose.type != ZX_OBJECT && pose.type != ZX_FUNCTION) {
    return zx_void();
  }
  int count = ZX_GLTF_BONE_COUNT + asset->node_count;
  ZxValue keys = u_keep(s, zx_heap_value(s->runtime, ZX_ARRAY, (size_t)count));
  for (int i = 0; i < count; i++) {
    const char *name =
        i < ZX_GLTF_BONE_COUNT && asset->vrm.bones[i] < 0 ? "" : pose_name(asset, i);
    keys.heap->items[i] = name[0] ? zx_utf8(s->runtime, name) : zx_void();
  }
  return keys;
}

static void update_pose(ZxRuntime *r, ThreeModel *model, ZxValue pose, ZxValue keys) {
  if (pose.type != ZX_VOID && pose.type != ZX_NULL && pose.type != ZX_OBJECT) {
    zx_error("three: pose must name VRM bones or glTF nodes");
  }
  size_t bytes = (size_t)model->asset->node_count * sizeof *model->rotations;
  memset(model->next_rotations, 0, bytes);
  // Resolve humanoid roles first, then explicitly named secondary joints
  // such as hair, cloth and accessories on a glTF skeleton.
  int count = pose.type == ZX_OBJECT ? (int)keys.heap->length : 0;
  for (int i = 0; i < count; i++) {
    ZxValue key = keys.heap->items[i];
    if (key.type == ZX_VOID) {
      continue;
    }
    // Consume the returned quaternion before the next collecting call.
    ZxValue value = zx_get(r, pose, key);
    /* Some VRM 0 files name the same node for more than one role. Prefer the
     * first specified role; an omitted role must not clear that rotation. */
    if (value.type == ZX_VOID || value.type == ZX_NULL) {
      continue;
    }
    const char *name = pose_name(model->asset, i);
    if (value.type != ZX_ARRAY || value.heap->length != 4) {
      zx_error("three: pose %s must be an XYZW quaternion", name);
    }
    float rotation[4];
    for (int i = 0; i < 4; i++) {
      ZxValue part = value.heap->items[i];
      if (part.type != ZX_NUMBER || !isfinite(part.number) ||
          fabs(part.number) > FLT_MAX) {
        zx_error("three: pose %s must contain finite numbers", name);
      }
      rotation[i] = (float)part.number;
    }
    if (!rotation[0] && !rotation[1] && !rotation[2] && !rotation[3]) {
      zx_error("three: pose %s cannot be a zero quaternion", name);
    }
    int node =
        i < ZX_GLTF_BONE_COUNT ? model->asset->vrm.bones[i] : i - ZX_GLTF_BONE_COUNT;
    float *next = model->next_rotations[node];
    if (!next[0] && !next[1] && !next[2] && !next[3]) {
      memcpy(next, rotation, sizeof rotation);
    }
  }
  if (model->revision && !memcmp(model->rotations, model->next_rotations, bytes)) {
    return;
  }
  if (!zx_gltf_world_matrices(model->asset, (const float(*)[4])model->next_rotations,
                              model->world)) {
    zx_error("three: cannot resolve glTF node transforms");
  }
  for (int i = 0; i < model->asset->skin_count; i++) {
    const ZxGltfSkin *skin = &model->asset->skins[i];
    if (!zx_gltf_skin_matrices(model->asset, i, (const float(*)[16])model->world,
                               model->palette + skin->joint_first)) {
      zx_error("three: cannot resolve glTF joint transforms");
    }
  }
  memcpy(model->rotations, model->next_rotations, bytes);
  model->revision = (unsigned)model->revision % 0xffffff + 1;
}

static ZxValue vector(UiScope *s, const float *data, int count) {
  ZxValue values[16];
  for (int i = 0; i < count; i++) {
    values[i] = zx_number(data[i]);
  }
  return u_keep(s, zx_array(s->runtime, values, (size_t)count));
}

static ZxValue handle(UiScope *s, int id) {
  ZxValue value = u_object(s);
  u_number(s, value, "__ziranImage", id);
  u_number(s, value, "__ziranThreeBuffer", 1);
  return value;
}

static void uniform(UiScope *s, ZxValue uniforms, const char *name, ZxValue value) {
  ZxValue entry = u_object(s);
  u_set(s, entry, "value", value);
  u_set(s, uniforms, name, entry);
}

extern const ZxClass zx_scene3d_uniform_class;

static ZxValue model_uniform(UiScope *s, ThreeModel *model, const float *input,
                             int count) {
  /* Primitives sharing a skin or node read the same published value. */
  ModelUniform *item = model->uniforms;
  while (item && item->input != input) {
    item = item->next;
  }
  if (!item) {
    item = allocate(1, sizeof *item);
    item->source.references = 1; /* model */
    item->source.count = count;
    item->input = input;
    item->next = model->uniforms;
    model->uniforms = item;
  }
  item->source.references++; /* userdata */
  return u_keep(
      s, zx_userdata(s->runtime, &zx_scene3d_uniform_class, &item->source, zx_void()));
}

static float model_factor(ZxValue value) {
  if (value.type != ZX_NUMBER || !isfinite(value.number)) {
    zx_error("three: blink and opacity need finite numbers");
  }
  return (float)fmin(1, fmax(0, value.number));
}

static UI_NATIVE(model_children) {
  UI_SCOPE;
  ZxValue *captures = self.heap->items;
  ThreeModel *model = zx_userdata_data(captures[0], &model_class);
  if (model->has_blink) {
    model->blink = model_factor(u_eval(s, captures[4]));
  }
  update_pose(r, model, u_eval(s, captures[1]), captures[3]);
  for (ModelUniform *item = model->uniforms; item; item = item->next) {
    memcpy(item->source.values, item->input, item->source.count * sizeof(float));
  }
  UI_RETURN(captures[2]);
}

/* Decode the immutable geometry once. Only transforms and joint palettes
 * change while playing a skeletal animation. The glTF reader validates the
 * triangle topology, attribute counts and index bounds before this point. */
static void read_attribute(const ZxGltfModel *asset, int accessor, float **out,
                           size_t width, int invert_v) {
  if (accessor < 0) {
    return;
  }
  size_t count = asset->accessors[accessor].count;
  *out = allocate(count, width * sizeof(float));
  for (size_t index = 0; index < count; index++) {
    float item[4];
    if (!zx_gltf_read_float(asset, accessor, index, item, 4)) {
      zx_error("three: cannot read glTF geometry attribute");
    }
    if (invert_v) {
      item[1] = 1 - item[1];
    }
    for (size_t component = 0; component < width; component++) {
      if (!isfinite(item[component])) {
        zx_error("three: non-finite glTF geometry attribute");
      }
      (*out)[index * width + component] = item[component];
    }
  }
}

static ZxValue model_geometry(UiScope *s, const ZxGltfModel *asset,
                              const ZxGltfPrimitive *primitive, int uv) {
  Scene3dGeometry *geometry;
  ZxValue buffer = u_keep(s, zx_scene3d_buffer(s->runtime, &geometry));
  const int *attributes = primitive->attributes;
  int position = attributes[ZX_GLTF_ATTRIBUTE_POSITION];
  geometry->vertex_count = asset->accessors[position].count;
  if (geometry->vertex_count > 16777216) {
    zx_error("three: glTF vertex count exceeds the exact index range");
  }
  read_attribute(asset, position, &geometry->positions, 3, 0);
  read_attribute(asset, attributes[ZX_GLTF_ATTRIBUTE_NORMAL], &geometry->normals, 3, 0);
  read_attribute(asset, attributes[uv], &geometry->uvs, 2, 1);
  read_attribute(asset, attributes[ZX_GLTF_ATTRIBUTE_COLOR_0], &geometry->colors, 3, 0);
  if (primitive->indices >= 0) {
    geometry->index_count = asset->accessors[primitive->indices].count;
    geometry->indices = allocate(geometry->index_count, sizeof *geometry->indices);
    for (size_t i = 0; i < geometry->index_count; i++) {
      if (!zx_gltf_read_uint(asset, primitive->indices, i, &geometry->indices[i], 1)) {
        zx_error("three: cannot read glTF geometry index");
      }
    }
  }
  ZxUiProperty prop = {"geometryBuffer", buffer};
  return u_keep(s, zx_ui_element(s->runtime, "bufferGeometry", &prop, 1, NULL, 0));
}

static int skin_attributes(ThreeModel *model, const ZxGltfPrimitive *primitive) {
  const ZxGltfModel *asset = model->asset;
  int joints = primitive->attributes[ZX_GLTF_ATTRIBUTE_JOINTS_0];
  int weights = primitive->attributes[ZX_GLTF_ATTRIBUTE_WEIGHTS_0];
  size_t count = asset->accessors[joints].count;
  ThreeSkinVertex *vertices = allocate(count, sizeof *vertices);
  int id = add_buffer(model,
                      (ModelBuffer){(const unsigned char *)vertices,
                                    count * sizeof *vertices, THREE_MODEL_VERTICES, 1});
  for (size_t index = 0; index < count; index++) {
    uint32_t ids[4];
    float values[4];
    if (!zx_gltf_read_uint(asset, joints, index, ids, 4) ||
        !zx_gltf_read_float(asset, weights, index, values, 4)) {
      zx_error("three: cannot read glTF joint attributes");
    }
    double total = 0;
    for (int slot = 0; slot < 4; slot++) {
      if (!isfinite(values[slot]) || values[slot] < 0) {
        zx_error("three: glTF joint weights must be finite and nonnegative");
      }
      vertices[index].joints[slot] = (uint16_t)ids[slot];
      total += values[slot];
    }
    if (!total) {
      zx_error("three: glTF vertex has no joint weight");
    }
    for (int slot = 0; slot < 4; slot++) {
      vertices[index].weights[slot] = (float)(values[slot] / total);
    }
  }
  return id;
}

/* Combine authored binds once. The shader scales the result before skinning. */
static int blink_attributes(ThreeModel *model, int mesh,
                            const ZxGltfPrimitive *primitive) {
  const ZxGltfModel *asset = model->asset;
  size_t count =
      asset->accessors[primitive->attributes[ZX_GLTF_ATTRIBUTE_POSITION]].count;
  ThreeBlinkVertex *vertices = NULL;
  int id = 0;
  for (int i = 0; i < asset->vrm.blink_count; i++) {
    const ZxGltfMorphBind *bind = &asset->morph_binds[asset->vrm.blink_first + i];
    if (bind->mesh != mesh || !bind->weight) {
      continue;
    }
    const ZxGltfTarget *target =
        &asset->targets[primitive->target_first + bind->target];
    for (int normal = 0; normal <= 1; normal++) {
      int accessor = target->attributes[normal ? ZX_GLTF_ATTRIBUTE_NORMAL
                                               : ZX_GLTF_ATTRIBUTE_POSITION];
      if (accessor < 0) {
        continue;
      }
      if (!vertices) {
        vertices = allocate(count, sizeof *vertices);
        id = add_buffer(model,
                        (ModelBuffer){(const unsigned char *)vertices,
                                      count * sizeof *vertices, THREE_MODEL_BLINK, 1});
      }
      for (size_t j = 0; j < count; j++) {
        float delta[3];
        float *out = normal ? vertices[j].normal : vertices[j].position;
        if (!zx_gltf_read_float(asset, accessor, j, delta, 3)) {
          zx_error("three: cannot read VRM blink target");
        }
        for (int k = 0; k < 3; k++) {
          out[k] += bind->weight * delta[k];
          if (!isfinite(out[k])) {
            zx_error("three: invalid VRM blink delta");
          }
        }
      }
    }
  }
  return id;
}

static ZxValue primitive_element(UiScope *s, ThreeModel *model, int node_index,
                                 const ZxGltfPrimitive *primitive) {
  const ZxGltfModel *asset = model->asset;
  const ZxGltfNode *node = &asset->nodes[node_index];
  const ZxGltfMaterial white = {.base_color = {1, 1, 1, 1}, .base_texture = -1};
  const ZxGltfMaterial *material =
      primitive->material < 0 ? &white : &asset->materials[primitive->material];
  int uv = material->base_texture >= 0 && material->base_texcoord == 1
               ? ZX_GLTF_ATTRIBUTE_TEXCOORD_1
               : ZX_GLTF_ATTRIBUTE_TEXCOORD_0;
  int color = primitive->attributes[ZX_GLTF_ATTRIBUTE_COLOR_0];
  int skin = node->skin >= 0 && primitive->attributes[ZX_GLTF_ATTRIBUTE_JOINTS_0] >= 0;

  ZxValue geometry = model_geometry(s, asset, primitive, uv);
  ZxValue uniforms = u_object(s);
  uniform(s, uniforms, "baseColor", vector(s, material->base_color, 4));
  uniform(s, uniforms, "alphaMode", zx_number(material->alpha_mode + 1));
  uniform(s, uniforms, "unlit", zx_number(material->unlit));
  uniform(s, uniforms, "vertexColors", zx_number(color >= 0));
  uniform(s, uniforms, "alphaCutoff", zx_number(material->alpha_cutoff));
  if (material->base_texture >= 0) {
    int image = asset->textures[material->base_texture].image;
    if (primitive->attributes[uv] < 0) {
      zx_error("three: glTF base texture needs its UV attribute");
    }
    if (strcmp(asset->images[image].mime, "image/png") &&
        strcmp(asset->images[image].mime, "image/webp")) {
      zx_error("three: glTF base textures must be embedded PNG or WebP images");
    }
    uniform(s, uniforms, "baseTexture",
            handle(s, model->owner->base + model->image_first + image));
  }
  if (skin) {
    uniform(s, uniforms, "jointAttributes",
            handle(s, skin_attributes(model, primitive)));
    uniform(s, uniforms, "jointPalette",
            handle(s, model->owner->base + model->first + node->skin));
    uniform(s, uniforms, "poseRevision", model_uniform(s, model, &model->revision, 1));
  } else {
    uniform(s, uniforms, "nodeMatrix",
            model_uniform(s, model, model->world[node_index], 16));
  }
  if (model->has_blink) {
    int id = blink_attributes(model, node->mesh, primitive);
    if (id) {
      uniform(s, uniforms, "blinkAttributes", handle(s, id));
      uniform(s, uniforms, "blink", model_uniform(s, model, &model->blink, 1));
    }
  }
  if (model->opacity < 1) {
    uniform(s, uniforms, "fadeGroup", zx_number(model->first));
  }
  int blend = material->alpha_mode == ZX_GLTF_ALPHA_BLEND;
  ZxUiProperty props[] = {{"vertexShader", u_text(s, THREE_MODEL_MATERIAL)},
                          {"fragmentShader", u_text(s, THREE_MODEL_MATERIAL)},
                          {"uniforms", uniforms},
                          {"side", zx_number(material->double_sided ? 2 : 0)},
                          {"opacity", zx_number(model->opacity)},
                          {"transparent", zx_boolean(blend || model->opacity < 1)},
                          {"depthWrite", zx_boolean(!blend)}};
  ZxValue shader = u_keep(s, zx_ui_element(s->runtime, "shaderMaterial", props,
                                           sizeof props / sizeof *props, NULL, 0));
  ZxValue children[] = {geometry, shader};
  /* Only the uniform sources change. The parent still evaluates the pose,
   * blink and group transforms on every scene refresh. */
  ZxUiProperty immutable = {"sceneImmutable", zx_boolean(1)};
  return u_keep(s, zx_ui_element(s->runtime, "mesh", &immutable, 1, children, 2));
}

static int mesh_hidden(UiScope *s, ZxValue hidden, const char *name) {
  size_t count = u_length(hidden);
  if (!count) {
    return 0;
  }
  ZxHeap *mesh_name = zx_utf8(s->runtime, name).heap;
  for (size_t i = 0; i < count; i++) {
    ZxHeap *excluded = hidden.heap->items[i].heap;
    if (excluded->length == mesh_name->length &&
        !memcmp(excluded->text, mesh_name->text,
                mesh_name->length * sizeof *mesh_name->text)) {
      return 1;
    }
  }
  return 0;
}

static int add_nodes(UiScope *s, ThreeModel *model, ZxValue meshes, ZxValue hidden,
                     int index) {
  const ZxGltfModel *asset = model->asset;
  const ZxGltfNode *node = &asset->nodes[index];
  int has_mesh = node->mesh >= 0;
  if (has_mesh) {
    const ZxGltfMesh *mesh = &asset->meshes[node->mesh];
    if (!mesh_hidden(s, hidden, mesh->name)) {
      for (int i = 0; i < mesh->primitive_count; i++) {
        if (u_length(meshes) >= 128) {
          zx_error("three: glTF scene exceeds the model primitive limit");
        }
        u_push(s, meshes,
               primitive_element(s, model, index,
                                 &asset->primitives[mesh->primitive_first + i]));
      }
    }
  }
  for (int i = 0; i < node->child_count; i++) {
    has_mesh |=
        add_nodes(s, model, meshes, hidden, asset->children[node->child_first + i]);
  }
  return has_mesh;
}

ZxValue zx_three_skinned_model(ZxRuntime *r, ZxValue self, const ZxValue *args,
                               size_t count);

UI_NATIVE(zx_three_skinned_model) {
  UI_SCOPE;
  if (count != 1 || args[0].type != ZX_OBJECT) {
    zx_error("three: SkinnedModel needs model props");
  }
  ZxValue props = args[0];
  ZxValue hidden = u_get(s, props, "hiddenMeshes");
  if (hidden.type != ZX_VOID && hidden.type != ZX_ARRAY) {
    zx_error("three: hiddenMeshes must be an array of mesh names");
  }
  for (size_t i = 0; i < u_length(hidden); i++) {
    if (hidden.heap->items[i].type != ZX_STRING) {
      zx_error("three: hiddenMeshes must be an array of mesh names");
    }
  }
  ThreeModel *model = allocate(1, sizeof *model);
  ZxValue state = u_keep(s, zx_userdata(r, &model_class, model, zx_void()));
  ZxValue resource =
      load_asset(s, model, u_read(s, props, "bytes"), self.heap->items[1]);
  const ZxGltfModel *asset = model->asset;
  model->rotations = allocate((size_t)asset->node_count, sizeof *model->rotations);
  model->next_rotations =
      allocate((size_t)asset->node_count, sizeof *model->next_rotations);
  model->world = allocate((size_t)asset->node_count, sizeof *model->world);
  model->palette = allocate((size_t)asset->joint_count, sizeof *model->palette);
  ZxValue blink = u_get(s, props, "blink");
  ZxValue opacity = u_get(s, props, "opacity");
  model->has_blink = blink.type != ZX_VOID && asset->vrm.blink_count;
  model->opacity = opacity.type == ZX_VOID ? 1 : model_factor(opacity);
  register_model(r, model, self.heap->items[0], resource);
  for (int i = 0; i < asset->skin_count; i++) {
    const ZxGltfSkin *skin = &asset->skins[i];
    add_buffer(model, (ModelBuffer){
                          (const unsigned char *)(model->palette + skin->joint_first),
                          (size_t)skin->joint_count * sizeof *model->palette,
                          THREE_MODEL_PALETTE, 0});
  }
  ZxValue meshes = u_array(s);
  int has_mesh = 0;
  if (asset->scene_count) {
    const ZxGltfScene *scene = &asset->scenes[asset->scene < 0 ? 0 : asset->scene];
    for (int i = 0; i < scene->node_count; i++) {
      has_mesh |= add_nodes(s, model, meshes, hidden,
                            asset->scene_nodes[scene->node_first + i]);
    }
  } else {
    for (int i = 0; i < asset->node_count; i++) {
      if (asset->nodes[i].parent < 0) {
        has_mesh |= add_nodes(s, model, meshes, hidden, i);
      }
    }
  }
  if (!has_mesh) {
    zx_error("three: glTF scene has no mesh primitives");
  }
  ZxValue pose = u_get(s, props, "pose");
  ZxValue captures[] = {state, pose, meshes, pose_keys(s, asset, pose), blink};
  ZxValue children = u_keep(s, zx_native_closure(r, model_children, captures, 5));
  ZxUiProperty group[] = {{"position", u_get(s, props, "position")},
                          {"rotation", u_get(s, props, "rotation")},
                          {"scale", u_get(s, props, "scale")},
                          {"visible", u_get(s, props, "visible")}};
  UI_RETURN(
      zx_ui_element(r, "group", group, sizeof group / sizeof *group, &children, 1));
}
