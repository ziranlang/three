#include "zx/runtime.h"

ZxValue zx_three_skinned_model(ZxRuntime *, ZxValue, const ZxValue *, size_t);

void zx_three_components_register(ZxRuntime *r, void *host) {
  (void)host;
  /* Keep only numeric image ranges, scoped to this runtime's resource table. */
  ZxValue images = zx_array(r, NULL, 0);
  zx_register_native_with_captures(r, "three.SkinnedModel", zx_three_skinned_model,
                                   &images, 1);
}
