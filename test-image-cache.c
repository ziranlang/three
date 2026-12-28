#include "model.c"
#include <assert.h>
#include <stdio.h>

static ThreeModel *instance(ZxRuntime *r, ZxValue cache, ZxValue resource) {
  static const unsigned char pixel[] = {1, 2, 3, 4};
  static ZxGltfImage images[] = {
      {.data = pixel, .length = sizeof pixel, .mime = "image/png"},
      {.data = pixel, .length = sizeof pixel, .mime = "image/webp"}};
  ThreeModel *model = allocate(1, sizeof *model);
  static const ZxGltfModel asset = {.images = images, .image_count = 2};
  model->asset = &asset;
  register_model(r, model, cache, resource);
  return model;
}

int main(void) {
  ZxRuntime first_runtime = {0}, second_runtime = {0};
  ZxValue cache = zx_array(&first_runtime, NULL, 0);
  first_runtime.root = cache;
  ThreeModel *first = instance(&first_runtime, cache, zx_number(7));
  ThreeModel *same = instance(&first_runtime, cache, zx_number(7));
  assert(first->image_first == same->image_first);
  assert(first->first != same->first && first->buffers != same->buffers);
  assert(cache.heap->length == 8 && cache.heap->items[0].type == ZX_VOID);
  ThreeModel *different = instance(&first_runtime, cache, zx_number(8));
  assert(different->image_first != first->image_first);
  ThreeModel *high = instance(&first_runtime, cache, zx_number(8193));
  ThreeModel *same_high = instance(&first_runtime, cache, zx_number(8193));
  assert(high->image_first == same_high->image_first);
  ThreeModel *bytes = instance(&first_runtime, cache, zx_void());
  ThreeModel *more_bytes = instance(&first_runtime, cache, zx_void());
  assert(bytes->image_first != more_bytes->image_first);
  ZxValue other_cache = zx_array(&second_runtime, NULL, 0);
  ThreeModel *other = instance(&second_runtime, other_cache, zx_number(7));
  assert(other->image_first != first->image_first);

  int shared_image = same->owner->base + same->image_first;
  dispose_model(first);
  const ZxImageProvider *provider = zx_image_provider_for(&first_runtime, shared_image);
  const unsigned char *data;
  size_t length;
  const char *mime;
  int edge;
  assert(provider &&
         provider->load(provider->host, shared_image, &data, &length, &mime, &edge));
  assert(length == 4 && data[0] == 1 && !strcmp(mime, "image/png"));
  assert(provider->load(provider->host, shared_image + 1, &data, &length, &mime, &edge));
  assert(length == 4 && !strcmp(mime, "image/webp"));
  zx_collect(&first_runtime);
  ThreeModel *after_gc = instance(&first_runtime, cache, zx_number(7));
  assert(after_gc->image_first == same->image_first);
  dispose_model(same);
  dispose_model(different);
  dispose_model(high);
  dispose_model(same_high);
  dispose_model(bytes);
  dispose_model(more_bytes);
  dispose_model(after_gc);
  dispose_model(other);
  zx_dispose(&first_runtime);
  zx_dispose(&second_runtime);
  puts("PASS Three resource image reuse, instance buffers, lifetime and runtime "
       "isolation");
  return 0;
}
