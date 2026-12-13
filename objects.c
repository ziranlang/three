#include "../ui/components.h"

static zx_value set_vector(zx_value captures, zx_value args) {
  zx_value v = u_at(captures, 0);
  int scalar = u_int(captures, 1);
  u_set(v, "x", u_at(args, 0));
  u_set(v, "y", u_at(args, scalar ? 0 : 1));
  u_set(v, "z", u_at(args, scalar ? 0 : 2));
  return v;
}

zx_value three_vector3(zx_value x, zx_value y, zx_value z) {
  zx_value v = zxv_object();
  u_number(v, "x", u_value_number(x));
  u_number(v, "y", u_value_number(y));
  u_number(v, "z", u_value_number(z));
  u_set(v, "set", u_bind(set_vector, v, 0, 0));
  u_set(v, "setScalar", u_bind(set_vector, v, 1, 0));
  return v;
}

/* The same nodes work inside a Fiber Canvas and in a retained object tree.
 * Resolve mutable transform fields when the host visits a frame. */
static zx_value read_transform(zx_value captures, zx_value args) {
  (void)args;
  zx_value v = u_at(captures, 0);
  if (u_int(captures, 1)) {
    return u_get(v, "visible");
  }
  return zxv_list(u_get(v, "x"), u_get(v, "y"), u_get(v, "z"));
}

static zx_value add_child(zx_value captures, zx_value args) {
  zx_value parent = u_at(captures, 0);
  for (size_t i = 0; i < u_length(args); i++) {
    zx_value child = u_at(args, i);
    if (zxv_equal(child, parent)) {
      zxv_throw(zxv_string("Object3D cannot contain itself"));
    }
    u_push(u_get(parent, "children"), child);
  }
  return parent;
}

static zx_value object3d(zx_value tag, const char *type) {
  zx_value node = u_element(tag, zxv_object(), zxv_array());
  u_set(node, "type", zxv_string(type));
  u_set(node, "add", u_bind(add_child, node, 0, 0));
  u_set(node, "visible", zxv_boolean(1));
  u_attr(node, "visible", u_bind(read_transform, node, 1, 0));
  const char *axes[] = {"position", "rotation", "scale"};
  for (int i = 0; i < 3; i++) {
    zx_value n = zxv_number(i == 2);
    zx_value v = three_vector3(n, n, n);
    u_set(node, axes[i], v);
    u_attr(node, axes[i], u_bind(read_transform, v, 0, 0));
  }
  return node;
}

zx_value three_group(void) {
  return object3d(zxv_string("group"), "Group");
}

zx_value three_scene(void) {
  return object3d(zxv_string("group"), "Scene");
}

zx_value three_mesh(zx_value geometry, zx_value material) {
  zx_value obj = object3d(zxv_string("mesh"), "Mesh");
  u_set(obj, "geometry", geometry);
  u_set(obj, "material", material);
  u_push(u_get(obj, "children"), geometry);
  u_push(u_get(obj, "children"), material);
  return obj;
}

static zx_value material(zx_value tag, zx_value options) {
  return u_element(tag, u_is_object(options) ? options : zxv_object(), zxv_array());
}

zx_value three_basic(zx_value options) {
  return material(zxv_string("meshBasicMaterial"), options);
}

zx_value three_standard(zx_value options) {
  return material(zxv_string("meshStandardMaterial"), options);
}

zx_value three_lambert(zx_value options) {
  return material(zxv_string("meshLambertMaterial"), options);
}

static zx_value geometry(zx_value tag, zx_value args) {
  zx_value node = u_element(tag, zxv_object(), zxv_array());
  u_attr(node, "args", args);
  return node;
}

static zx_value dimension(zx_value value, double default_value) {
  return u_is_undefined(value) ? zxv_number(default_value) : value;
}

zx_value three_plane(zx_value w, zx_value h) {
  return geometry(zxv_string("planeGeometry"),
                  zxv_list(dimension(w, 1), dimension(h, 1)));
}

zx_value three_box(zx_value w, zx_value h, zx_value d) {
  return geometry(zxv_string("boxGeometry"),
                  zxv_list(dimension(w, 1), dimension(h, 1), dimension(d, 1)));
}

zx_value three_sphere(zx_value r, zx_value w, zx_value h) {
  return geometry(zxv_string("sphereGeometry"),
                  zxv_list(dimension(r, 1), dimension(w, 32), dimension(h, 16)));
}

zx_value three_circle(zx_value r, zx_value segments) {
  return geometry(zxv_string("circleGeometry"),
                  zxv_list(dimension(r, 1), dimension(segments, 32)));
}

static zx_value light(zx_value tag, const char *type, zx_value color,
                      zx_value intensity) {
  zx_value node = object3d(tag, type);
  u_attr(node, "color", u_is_undefined(color) ? zxv_string("#ffffff") : color);
  u_attr(node, "intensity", dimension(intensity, 1));
  return node;
}

zx_value three_directional(zx_value color, zx_value intensity) {
  zx_value node =
      light(zxv_string("directionalLight"), "DirectionalLight", color, intensity);
  u_number(u_get(node, "position"), "y", 1);
  return node;
}

zx_value three_ambient(zx_value color, zx_value intensity) {
  return light(zxv_string("ambientLight"), "AmbientLight", color, intensity);
}

zx_value three_hemisphere(zx_value sky, zx_value ground, zx_value intensity) {
  zx_value node =
      light(zxv_string("hemisphereLight"), "HemisphereLight", sky, intensity);
  u_number(u_get(node, "position"), "y", 1);
  u_attr(node, "groundColor", u_is_undefined(ground) ? zxv_string("#ffffff") : ground);
  return node;
}
