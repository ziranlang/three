#include "../ui/native.h"

ZxValue zx_three_skinned_model(ZxRuntime *, ZxValue, const ZxValue *, size_t);

enum {
  CANVAS_ID,
  CANVAS_CLASS,
  CANVAS_STYLE,
  CANVAS_CAMERA,
  CANVAS_ORTHOGRAPHIC,
  CANVAS_FLAT,
  CANVAS_LINEAR,
  CANVAS_CHILDREN
};

static const char *const bindings[] = {
    "id", "className", "style", "camera", "orthographic", "flat", "linear", "children"};

static UI_NATIVE(canvas_binding) {
  UI_SCOPE;
  UI_CONTEXT;
  /* Intrinsic TSX attributes and children are read when the UI refreshes. */
  UI_RETURN(op == CANVAS_STYLE || op == CANVAS_CAMERA
                ? u_read(s, context, bindings[op])
                : u_get(s, context, bindings[op]));
}

static UI_NATIVE(canvas) {
  UI_SCOPE;
  if (!count) {
    UI_RETURN(zx_void());
  }
  ZxValue props = args[0];
  ZxUiProperty properties[] = {
      {"id", u_bind(s, canvas_binding, props, CANVAS_ID, 0)},
      {"className", u_bind(s, canvas_binding, props, CANVAS_CLASS, 0)},
      {"style", u_bind(s, canvas_binding, props, CANVAS_STYLE, 0)},
      {"camera", u_bind(s, canvas_binding, props, CANVAS_CAMERA, 0)},
      {"orthographic", u_bind(s, canvas_binding, props, CANVAS_ORTHOGRAPHIC, 0)},
      {"flat", u_bind(s, canvas_binding, props, CANVAS_FLAT, 0)},
      {"linear", u_bind(s, canvas_binding, props, CANVAS_LINEAR, 0)},
      {"onFrame", u_get(s, props, "onFrame")},
      {"onClick", u_get(s, props, "onClick")},
      {"onPointerDown", u_get(s, props, "onPointerDown")},
      {"onPointerMove", u_get(s, props, "onPointerMove")},
      {"onPointerUp", u_get(s, props, "onPointerUp")},
      {"onPointerCancel", u_get(s, props, "onPointerCancel")},
      {"onPointerLeave", u_get(s, props, "onPointerLeave")},
      {"onWheel", u_get(s, props, "onWheel")}};
  ZxValue child = u_bind(s, canvas_binding, props, CANVAS_CHILDREN, 0);
  UI_RETURN(zx_ui_element(r, "threeCanvas", properties,
                          sizeof properties / sizeof *properties, &child, 1));
}

void zx_three_components_register(ZxRuntime *r, void *host) {
  (void)host;
  zx_register_native(r, "three.Canvas", canvas);
  zx_register_native(r, "three.SkinnedModel", zx_three_skinned_model);
}
