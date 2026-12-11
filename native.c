#include "zx/runtime.h"

ZxValue zx_three_skinned_model(ZxRuntime *, ZxValue, const ZxValue *, size_t);

void zx_three_components_register(ZxRuntime *r, void *host) {
  (void)host;
  zx_register_native(r, "three.SkinnedModel", zx_three_skinned_model);
}
