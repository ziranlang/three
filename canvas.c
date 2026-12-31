#include "../ui/components.h"

enum {
  CANVAS_ID,
  CANVAS_CLASS,
  CANVAS_STYLE,
  CANVAS_CAMERA,
  CANVAS_ORTHOGRAPHIC,
  CANVAS_FLAT,
  CANVAS_LINEAR,
  CANVAS_DPR,
  CANVAS_CHILDREN,
  CANVAS_FRAME
};

static const char *const bindings[] = {"id",     "className",    "style",
                                       "camera", "orthographic", "flat",
                                       "linear", "dpr",          "children"};

/* The callbacks of one children render pass. Each useFrame call during a
 * render registers here, and the canvas dispatches them every frame like the
 * react-three-fiber default render loop. */
static zx_value frame_callbacks;

zx_value zx_three_use_frame(zx_value callback) {
  if (!zxv_is_array(frame_callbacks)) {
    frame_callbacks = zxv_array();
  }
  u_push(frame_callbacks, callback);
  return zxv_undefined();
}

/* The canvas handler calls every registered callback with the frame time and
 * keeps rendering, then hands the canvas's own onFrame the same turn. */
static zx_value dispatch_frames(zx_value captures, zx_value arguments) {
  zx_value time = u_at(arguments, 0);
  if (zxv_is_array(frame_callbacks)) {
    for (size_t i = 0; i < u_length(frame_callbacks); i++) {
      zxv_call1(u_at(frame_callbacks, i), time);
    }
  }
  zx_value own = u_at(captures, 0);
  if (u_is_function(own)) {
    return zxv_call1(own, time);
  }
  return zxv_boolean(1);
}

/* One children evaluation is one render pass. Calls registered during it
 * replace the previous pass; passes that only re-read the tree, such as the
 * scene flattener's, leave the registrations alone. */
static zx_value canvas_children(zx_value captures, zx_value arguments) {
  (void)arguments;
  zx_value inner = u_at(captures, 0);
  if (!u_is_function(inner)) {
    return inner;
  }
  size_t before = zxv_is_array(frame_callbacks) ? u_length(frame_callbacks) : 0;
  zx_value result = u_eval(inner);
  size_t after = zxv_is_array(frame_callbacks) ? u_length(frame_callbacks) : 0;
  if (after > before) {
    zx_value current = frame_callbacks, fresh = zxv_array();
    for (size_t i = before; i < after; i++) {
      u_push(fresh, u_at(current, i));
    }
    frame_callbacks = fresh;
  }
  return result;
}

/* A React style record becomes CSS text: camelCase keys become kebab-case
 * and numbers take pixels, matching how browsers apply CSSProperties. */
static zx_value style_key(zx_value key) {
  zx_value text = __zxv_empty_string(), dash = zxv_string("-");
  for (size_t i = 0; i < u_length(key); i++) {
    unsigned code = u_code(key, i);
    if (code >= 'A' && code <= 'Z') {
      text = zxv_concat(text, dash);
      code += 'a' - 'A';
    }
    text = zxv_concat(text, zxv_char(code));
  }
  return text;
}

static int style_without_units(zx_value key) {
  return u_is(key, "opacity") || u_is(key, "zIndex") || u_is(key, "flexGrow") ||
         u_is(key, "flexShrink") || u_is(key, "fontWeight");
}

static zx_value style_text(zx_value style) {
  if (!u_is_object(style)) {
    return style;
  }
  zx_value keys = zxv_keys(style), text = __zxv_empty_string();
  for (size_t i = 0; i < u_length(keys); i++) {
    zx_value key = u_at(keys, i), value = zxv_get(style, key);
    if (u_is_undefined(value) || u_is_null(value)) {
      continue;
    }
    text = zxv_concat(text, style_key(key));
    text = zxv_concat(text, zxv_string(": "));
    if (zxv_is_number(value) && !style_without_units(key)) {
      text = u_number_suffix(text, zxv_as_number(value), "px");
    } else {
      text = zxv_concat(text, zxv_to_string(value));
    }
    text = zxv_concat(text, zxv_string("; "));
  }
  return text;
}

static zx_value canvas_binding(zx_value captures, zx_value arguments) {
  (void)arguments;
  zx_value context = u_at(captures, 0);
  int op = (int)u_value_number(u_at(captures, 1));
  if (op == CANVAS_STYLE) {
    return style_text(u_read(context, bindings[op]));
  }
  return op == CANVAS_CAMERA ? u_read(context, bindings[op])
                             : u_get(context, bindings[op]);
}

zx_value zx_three_canvas(zx_value props) {
  /* Keep the element tag and its key together. Shared inline builders can
   * be linked from a different C unit than the canvas capability. */
  zx_value node = zxv_object();
  u_set(node, "tag", zxv_string("threeCanvas"));
  u_set(node, "props", zxv_object());
  u_set(node, "children", zxv_array());
  /* A plain value stays the same for the life of the canvas. Only functions
   * and the camera, which an app can move in place, are read every frame. */
  for (int i = CANVAS_ID; i < CANVAS_CHILDREN; i++) {
    zx_value value = u_get(props, bindings[i]);
    if (i == CANVAS_CAMERA || u_is_function(value)) {
      value = u_bind(canvas_binding, props, i, 0);
    } else if (i == CANVAS_STYLE) {
      value = style_text(value);
    }
    u_attr(node, bindings[i], value);
  }
  zx_value gl = u_get(props, "gl");
  if (u_is_object(gl)) {
    u_attr(node, "antialias", u_get(gl, "antialias"));
    u_attr(node, "samples", u_get(gl, "samples"));
  }
  static const char *const events[] = {
      "onClick",         "onPointerDown",  "onPointerMove",  "onPointerUp",
      "onPointerCancel", "onPointerEnter", "onPointerLeave", "onWheel"};
  for (size_t i = 0; i < sizeof events / sizeof *events; i++) {
    u_attr(node, events[i], u_get(props, events[i]));
  }
  u_attr(node, "onFrame",
         u_bind(dispatch_frames, u_get(props, "onFrame"), CANVAS_FRAME, 0));
  u_push(u_get(node, "children"),
         u_bind(canvas_children, u_get(props, "children"), CANVAS_CHILDREN, 0));
  return node;
}
