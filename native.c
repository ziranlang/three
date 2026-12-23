#include "zx/runtime.h"

ZxValue zx_three_skinned_model(ZxRuntime *, ZxValue, const ZxValue *, size_t);
ZxValue zx_three_model_ready(ZxRuntime *, ZxValue, const ZxValue *, size_t);

void zx_three_components_register(ZxRuntime *r, void *host) {
  (void)host;
  /* Keep only numeric image ranges, scoped to this runtime's resource table. */
  ZxValue captures[] = {zx_array(r, NULL, 0), zx_void()};
  ZxRoots roots = {r->roots, captures, 2};
  r->roots = &roots;
  /* Files that are parsed beside the program, by the same numbers. */
  captures[1] = zx_array(r, NULL, 0);
  zx_register_native_with_captures(r, "three.SkinnedModel", zx_three_skinned_model,
                                   captures, 2);
  zx_register_native_with_captures(r, "three.modelReady", zx_three_model_ready,
                                   &captures[1], 1);
  r->roots = roots.parent;
}
