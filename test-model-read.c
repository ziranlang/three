/* Link with gltf/{gltf,json,tests/fixtures}.c, src/ui/scene3d.c, src/zx/context.c,
 * build/libzx.a, -ffunction-sections -fdata-sections -Wl,--gc-sections -pthread -lm.
 * Optional arguments are binary models to exercise with the runtime. */
#include "model.c"
#include "../gltf/tests/fixtures.h"
#include <assert.h>

#include <stdio.h>

static int closed;

static void close_host(ZxRuntime *r) {
  assert(!first_read(r));
  closed++;
}

static ReadAhead *begin(ZxRuntime *r, ZxResource resource) {
  ReadAhead *ahead = calloc(1, sizeof *ahead);
  assert(ahead);
  start_read(r, ahead, &resource);
  assert(ahead->reading && ahead->bytes == resource.bytes);
  return ahead;
}

static void runtime_reads(unsigned char *bytes, size_t length) {
  ZxRuntime r = {0};
  uint32_t id = zx_resource_append(&r, "model/gltf-binary", bytes, length);
  ZxResource file = r.program.resources[id];
  ReadAhead *ahead = begin(&r, file);
  read_end(ahead);
  assert(ahead->asset && ahead->asset->gltf->buffer_count);
  assert((uintptr_t)ahead->asset->gltf->buffers[0].data - (uintptr_t)bytes < length);
  dispose_read(ahead);
  zx_userdata(&r, &read_class, begin(&r, file), zx_void());
  zx_collect(&r);
  zx_collect_rest(&r);
  assert(!running);
  r.root = zx_userdata(&r, &read_class, begin(&r, file), zx_void());
  zx_dispose(&r);
  assert(!running && !assets);
}

int main(int argc, char **argv) {
  static ZxRuntime runtime, second;
  runtime.close_services = close_host;
  for (int i = 0; i < FIXTURE_COUNT; i++) {
    ZxResource file = {0};
    file.bytes = fixture_build(i, &file.length);
    assert(file.bytes);
    ReadAhead *first = begin(&runtime, file);
    ReadAhead *collected = begin(&runtime, file);
    ReadAhead *other = begin(&second, file);
    dispose_read(collected);
    assert(runtime.close_services == close_reads);
    read_end(first);
    assert(runtime.close_services == close_host && first->asset);
    assert(asset_find(file.bytes) == first->asset);
    if (i != FIXTURE_EMBEDDED_JSON) {
      ZxGltfModel *model = first->asset->gltf;
      assert((uintptr_t)model->buffers[0].data - (uintptr_t)file.bytes < file.length);
      for (int j = 0; j < model->image_count; j++) {
        assert((uintptr_t)model->images[j].data - (uintptr_t)file.bytes < file.length);
      }
    }
    dispose_read(first);
    assert(!assets);
    ReadAhead *a = begin(&runtime, file);
    ReadAhead *b = begin(&runtime, file);
    runtime.close_services(&runtime);
    assert(closed == i + 1 && !a->reading && !b->reading && other->reading);
    second.close_services(&second);
    assert(!second.close_services && !running);
    free(file.bytes);
    dispose_read(a);
    dispose_read(b);
    dispose_read(other);
  }
  size_t length;
  unsigned char *bytes = fixture_build(FIXTURE_VRM1, &length);
  runtime_reads(bytes, length);
  for (int i = 1; i < argc; i++) {
    FILE *file = fopen(argv[i], "rb");
    assert(file && !fseek(file, 0, SEEK_END));
    long size = ftell(file);
    assert(size > 0 && size <= ZX_GLTF_BYTES_MAX);
    rewind(file);
    bytes = malloc(size);
    assert(bytes && fread(bytes, 1, size, file) == (size_t)size);
    fclose(file);
    runtime_reads(bytes, size);
    printf("PASS %s (%ld bytes)\n", argv[i], size);
  }
  return 0;
}
