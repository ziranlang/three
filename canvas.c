#include "../ui/components.h"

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

static zx_value canvas_binding(zx_value captures, zx_value arguments) {
  (void)arguments;
  zx_value context = u_at(captures, 0);
  int op = (int)u_value_number(u_at(captures, 1));
  return op == CANVAS_STYLE || op == CANVAS_CAMERA ? u_read(context, bindings[op])
                                                   : u_get(context, bindings[op]);
}

zx_value zx_three_canvas(zx_value props) {
  zx_value node = u_node("threeCanvas", "", zxv_undefined());
  for (int i = CANVAS_ID; i < CANVAS_CHILDREN; i++) {
    u_attr(node, bindings[i], u_bind(canvas_binding, props, i, 0));
  }
  static const char *const events[] = {
      "onFrame",     "onClick",         "onPointerDown",  "onPointerMove",
      "onPointerUp", "onPointerCancel", "onPointerLeave", "onWheel"};
  for (size_t i = 0; i < sizeof events / sizeof *events; i++) {
    u_attr(node, events[i], u_get(props, events[i]));
  }
  u_push(u_get(node, "children"), u_bind(canvas_binding, props, CANVAS_CHILDREN, 0));
  return node;
}
