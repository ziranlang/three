#include "core.h"

#include "transforms.h"
#include "object_copy.h"
#include "orientation.h"

zx_value three_vector3(zx_value x, zx_value y, zx_value z) {
  return vec3(u_value_number(x), u_value_number(y), u_value_number(z));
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

enum {
  ADD_OBJECT,
  REMOVE_OBJECT,
  DETACH_OBJECT,
  CLEAR_OBJECT,
  TRAVERSE,
  TRAVERSE_VISIBLE,
  TRAVERSE_ANCESTORS,
  BY_ID,
  BY_NAME,
  BY_PROPERTY,
  ALL_BY_PROPERTY,
  LOOK_AT,
  ATTACH_OBJECT
};

static void detach(zx_value child) {
  zx_value parent = u_get(child, "parent");
  if (!u_is_object(parent)) {
    return;
  }
  zx_value children = u_get(parent, "children");
  three_remove(children, three_index(children, child));
  u_set(child, "parent", zxv_null());
  zxv_method1(child, "dispatchEvent", zxv_record("type", zxv_string("removed")));
  zxv_method1(parent, "dispatchEvent",
              zxv_record("type", zxv_string("childremoved"), "child", child));
}

/* Search the object hierarchy in insertion order. Renderer-only children
 * such as geometry and material elements are not scene objects. */
static zx_value search_tree(zx_value obj, zx_value key, zx_value value,
                            zx_value matches) {
  if (zxv_equal(zxv_get(obj, key), value)) {
    if (u_is_undefined(matches)) {
      return obj;
    }
    u_push(matches, obj);
  }
  zx_value children = u_get(obj, "children");
  for (size_t i = 0; i < u_length(children); i++) {
    zx_value child = u_at(children, i);
    if (zxv_truth(u_get(child, "isObject3D"))) {
      zx_value found = search_tree(child, key, value, matches);
      if (!u_is_undefined(found)) {
        return found;
      }
    }
  }
  return zxv_undefined();
}

static zx_value tree_action(zx_value captures, zx_value args) {
  zx_value obj = u_at(captures, 0), children = u_get(obj, "children");
  int op = u_int(captures, 1);
  if (op == DETACH_OBJECT) {
    detach(obj);
  } else if (op == CLEAR_OBJECT) {
    /* remove(...children) snapshots the list before any removed event.
     * A listener can move a later child or append a new one. */
    zx_value original = zxv_method0(children, "slice");
    for (size_t i = 0; i < u_length(original); i++) {
      zx_value child = u_at(original, i);
      if (zxv_equal(u_get(child, "parent"), obj)) {
        detach(child);
      }
    }
  } else if (op == TRAVERSE_ANCESTORS) {
    for (zx_value parent = u_get(obj, "parent"); u_is_object(parent);
         parent = u_get(parent, "parent")) {
      zxv_call1(u_at(args, 0), parent);
    }
    return zxv_undefined();
  } else if (op == ALL_BY_PROPERTY) {
    zx_value matches = u_at(args, 2);
    if (u_is_undefined(matches)) {
      matches = zxv_array();
    }
    search_tree(obj, u_at(args, 0), u_at(args, 1), matches);
    return matches;
  } else if (op == BY_ID || op == BY_NAME || op == BY_PROPERTY) {
    zx_value key =
        op == BY_PROPERTY ? u_at(args, 0) : zxv_string(op == BY_ID ? "id" : "name");
    return search_tree(obj, key, u_at(args, op == BY_PROPERTY ? 1 : 0),
                       zxv_undefined());
  } else if (op == TRAVERSE || op == TRAVERSE_VISIBLE) {
    if (op == TRAVERSE_VISIBLE && !zxv_truth(u_get(obj, "visible"))) {
      return zxv_undefined();
    }
    zxv_call1(u_at(args, 0), obj);
    for (size_t i = 0; i < u_length(children); i++) {
      zx_value child = u_at(children, i);
      if (zxv_truth(u_get(child, "isObject3D"))) {
        zxv_call1(u_get(child, op == TRAVERSE ? "traverse" : "traverseVisible"),
                  u_at(args, 0));
      }
    }
    return zxv_undefined();
  } else if (op == LOOK_AT) {
    zx_value p = u_at(args, 0);
    orient_object(obj, u_is_object(p) ? coord(p)
                                      : xyz(u_at_number(args, 0), u_at_number(args, 1),
                                            u_at_number(args, 2)));
    return zxv_undefined();
  } else {
    for (size_t i = 0; i < u_length(args); i++) {
      zx_value child = u_at(args, i);
      if (!u_is_object(child) || !zxv_truth(u_get(child, "isObject3D"))) {
        continue;
      }
      if (op == REMOVE_OBJECT) {
        if (zxv_equal(u_get(child, "parent"), obj)) {
          detach(child);
        }
        continue;
      }
      for (zx_value p = obj; u_is_object(p); p = u_get(p, "parent")) {
        if (zxv_equal(p, child)) {
          zxv_throw(zxv_string("Object3D cannot contain an ancestor"));
        }
      }
      if (op == ATTACH_OBJECT) {
        preserve_world(obj, child);
      }
      detach(child);
      u_set(child, "parent", obj);
      u_push(children, child);
      if (op == ATTACH_OBJECT) {
        zxv_method2(child, "updateWorldMatrix", zxv_boolean(0), zxv_boolean(1));
      }
      zxv_method1(child, "dispatchEvent", zxv_record("type", zxv_string("added")));
      zxv_method1(obj, "dispatchEvent",
                  zxv_record("type", zxv_string("childadded"), "child", child));
    }
  }
  return obj;
}

enum {
  OBJECT_NODE,
  BONE_NODE,
  LIGHT_NODE,
  POINT_LIGHT,
  SPOT_LIGHT,
  RING_SHAPE,
  CYLINDER_SHAPE,
  CONE_SHAPE
};

static unsigned next_object_id;
static zx_value object_constructor;
static zx_value make_scene_item(zx_value which, zx_value args);

/* Constructors exported independently (Group, Scene, Mesh) share the same
 * public defaults. Each new object still owns a separate up vector. */
static zx_value object_class(void) {
  if (!u_is_function(object_constructor)) {
    object_constructor = zxv_bind(make_scene_item, zxv_number(OBJECT_NODE));
    u_set(object_constructor, "DEFAULT_UP", vec3(0, 1, 0));
    u_set(object_constructor, "DEFAULT_MATRIX_AUTO_UPDATE", zxv_boolean(1));
    u_set(object_constructor, "DEFAULT_MATRIX_WORLD_AUTO_UPDATE", zxv_boolean(1));
  }
  return object_constructor;
}

static zx_value scene_json(zx_value obj, zx_value args);

static zx_value object3d(zx_value tag, const char *type) {
  zx_value node = u_element(tag, zxv_object(), zxv_array());
  u_set(node, "type", zxv_string(type));
  attach_events(node);
  u_set(node, "uuid", three_uuid());
  u_set(node, "parent", zxv_null());
  u_set(node, "name", zxv_string(""));
  zxv_define_property(node, zxv_string("id"),
                      zxv_record("value", zxv_number(next_object_id++)));
  u_set(node, "userData", zxv_object());
  zx_value defaults = object_class();
  u_set(node, "up", zxv_method0(u_get(defaults, "DEFAULT_UP"), "clone"));
  u_set(node, "animations", zxv_array());
  u_set(node, "castShadow", zxv_boolean(0));
  u_set(node, "receiveShadow", zxv_boolean(0));
  u_set(node, "frustumCulled", zxv_boolean(1));
  u_number(node, "renderOrder", 0);
  u_set(node, "isObject3D", zxv_boolean(1));
  u_set(node, "toJSON", zxv_bind(scene_json, node));
  u_set(node, "layers", make_layers());
  const char *methods[] = {"add",
                           "remove",
                           "removeFromParent",
                           "clear",
                           "traverse",
                           "traverseVisible",
                           "traverseAncestors",
                           "getObjectById",
                           "getObjectByName",
                           "getObjectByProperty",
                           "getObjectsByProperty",
                           "lookAt",
                           "attach"};
  for (int i = 0; i <= ATTACH_OBJECT; i++) {
    u_set(node, methods[i], u_bind(tree_action, node, i, 0));
  }
  u_set(node, "visible", zxv_boolean(1));
  u_attr(node, "visible", u_bind(read_transform, node, 1, 0));
  bind_orientation(node, u_get(defaults, "_numerics"));
  const char *axes[] = {"position", "rotation", "scale"};
  for (int i = 0; i < 3; i++) {
    zx_value n = zxv_number(i == 2);
    zx_value v = i == 1 ? u_get(node, "rotation") : three_vector3(n, n, n);
    u_set(node, axes[i], v);
    u_attr(node, axes[i], u_bind(read_transform, v, 0, 0));
  }
  bind_transforms(node, defaults);
  u_set(node, "modelViewMatrix", matrix(4, zxv_array()));
  u_set(node, "normalMatrix", matrix(3, zxv_array()));
  return node;
}

zx_value three_group(void) {
  zx_value node = object3d(zxv_string("group"), "Group");
  u_set(node, "isGroup", zxv_boolean(1));
  bind_copy(node);
  return node;
}

static zx_value make_scene(zx_value euler, zx_value args);

static zx_value clone_scene(zx_value capture, zx_value args) {
  zx_value result = make_scene(u_at(capture, 1), zxv_array());
  return zxv_method2(result, "copy", u_at(capture, 0), u_at(args, 0));
}

static zx_value copy_scene(zx_value dest, zx_value args) {
  zx_value src = u_at(args, 0);
  copy_transform(dest, src, u_at(args, 1));
  const char *resources[] = {"background", "environment", "fog", "overrideMaterial"};
  for (size_t i = 0; i < u_count(resources); i++) {
    zx_value item = u_get(src, resources[i]);
    if (!zxv_equal(item, zxv_null())) {
      u_set(dest, resources[i], zxv_method0(item, "clone"));
    }
  }
  const char *settings[] = {"backgroundBlurriness", "backgroundIntensity",
                            "environmentIntensity"};
  for (size_t i = 0; i < u_count(settings); i++) {
    u_set(dest, settings[i], u_get(src, settings[i]));
  }
  const char *angles[] = {"backgroundRotation", "environmentRotation"};
  for (size_t i = 0; i < u_count(angles); i++) {
    zxv_method1(u_get(dest, angles[i]), "copy", u_get(src, angles[i]));
  }
  return dest;
}

static zx_value make_scene(zx_value euler, zx_value args) {
  (void)args;
  zx_value node = object3d(zxv_string("group"), "Scene");
  u_set(node, "isScene", zxv_boolean(1));
  u_set(node, "background", zxv_null());
  u_set(node, "environment", zxv_null());
  u_set(node, "fog", zxv_null());
  u_set(node, "overrideMaterial", zxv_null());
  u_number(node, "backgroundBlurriness", 0);
  u_number(node, "backgroundIntensity", 1);
  u_number(node, "environmentIntensity", 1);
  u_set(node, "backgroundRotation", zxv_call0(euler));
  u_set(node, "environmentRotation", zxv_call0(euler));
  u_set(node, "copy", zxv_bind(copy_scene, node));
  u_set(node, "clone", zxv_bind(clone_scene, zxv_list(node, euler)));
  return node;
}

zx_value three_scene(zx_value euler) {
  return zxv_bind(make_scene, euler);
}

zx_value three_mesh(zx_value geometry, zx_value material) {
  zx_value obj = object3d(zxv_string("mesh"), "Mesh");
  u_set(obj, "geometry", geometry);
  u_set(obj, "material", material);
  u_push(u_get(obj, "children"), geometry);
  u_push(u_get(obj, "children"), material);
  bind_mesh(obj);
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

#include "lighting.h"
#include "scene_json.h"

static zx_value light(zx_value tag, const char *type, zx_value color,
                      zx_value intensity) {
  zx_value node = object3d(tag, type);
  bind_light_color(node, "color", color);
  u_attr(node, "intensity",
         zxv_bind(light_field, zxv_list(node, zxv_string("intensity"))));
  u_set(node, "intensity", dimension(intensity, 1));
  u_set(node, "isLight", zxv_boolean(1));
  u_set(node, "copy", zxv_bind(light_copy, node));
  u_set(node, "dispose", zxv_bind(light_dispose, node));
  return node;
}

zx_value three_directional(zx_value color, zx_value intensity) {
  zx_value node =
      light(zxv_string("directionalLight"), "DirectionalLight", color, intensity);
  u_set(node, "isDirectionalLight", zxv_boolean(1));
  u_set(node, "shadow", make_shadow(1, 0));
  u_set(node, "target", make_scene_item(zxv_number(OBJECT_NODE), zxv_array()));
  u_number(u_get(node, "position"), "y", 1);
  update_local_matrix(node);
  return node;
}

zx_value three_ambient(zx_value color, zx_value intensity) {
  zx_value node = light(zxv_string("ambientLight"), "AmbientLight", color, intensity);
  u_set(node, "isAmbientLight", zxv_boolean(1));
  return node;
}

zx_value three_hemisphere(zx_value sky, zx_value ground, zx_value intensity) {
  zx_value node =
      light(zxv_string("hemisphereLight"), "HemisphereLight", sky, intensity);
  u_number(u_get(node, "position"), "y", 1);
  u_set(node, "isHemisphereLight", zxv_boolean(1));
  update_local_matrix(node);
  bind_light_color(node, "groundColor", ground);
  return node;
}

/* Read live numeric properties on each frame, including edits after construction. */
static zx_value read_property(zx_value captured, zx_value args) {
  (void)args;
  return zxv_get(u_at(captured, 0), u_at(captured, 1));
}

static void scene_number(zx_value obj, const char *key, zx_value input,
                         double initial) {
  u_set(obj, key, three_option(input, initial));
  u_attr(obj, key, zxv_bind(read_property, zxv_list(obj, zxv_string(key))));
}

static zx_value radial_copy(zx_value node, zx_value args) {
  zx_value src = u_at(args, 0), values = u_get(u_get(src, "props"), "args"),
           copy = zxv_array();
  for (size_t i = 0; i < u_length(values); i++) {
    u_push(copy, u_at(values, i));
  }
  u_attr(node, "args", copy);
  u_set(node, "parameters", three_shallow_copy(u_get(src, "parameters")));
  u_set(node, "name", u_get(src, "name"));
  return node;
}

static zx_value build_radial(int kind, zx_value args, int named) {
  const char *ring[] = {"innerRadius", "outerRadius", "thetaSegments",
                        "phiSegments", "thetaStart",  "thetaLength"};
  const char *cylinder[] = {"radiusTop",      "radiusBottom",   "height",
                            "radialSegments", "heightSegments", "openEnded",
                            "thetaStart",     "thetaLength"};
  const char *cone[] = {"radius",    "height",     "radialSegments", "heightSegments",
                        "openEnded", "thetaStart", "thetaLength"};
  const char **keys = kind == RING_SHAPE ? ring : kind == CONE_SHAPE ? cone : cylinder;
  int count = kind == RING_SHAPE ? 6 : kind == CONE_SHAPE ? 7 : 8;
  const char *tag = kind == RING_SHAPE   ? "ringGeometry"
                    : kind == CONE_SHAPE ? "coneGeometry"
                                         : "cylinderGeometry";
  const char *name = kind == RING_SHAPE   ? "RingGeometry"
                     : kind == CONE_SHAPE ? "ConeGeometry"
                                          : "CylinderGeometry";
  zx_value params = zxv_object(), values = zxv_array();
  for (int i = 0; i < count; i++) {
    int open = kind != RING_SHAPE && i == count - 3;
    double initial = i == count - 1                              ? 6.283185307179586
                     : i == count - 2 || open                    ? 0
                     : i == count - (kind == RING_SHAPE ? 4 : 5) ? 32
                     : i == 0 && kind == RING_SHAPE              ? .5
                                                                 : 1;
    zx_value value =
        three_option(named ? u_get(args, keys[i]) : u_at(args, i), initial);
    u_set(params, keys[i], open ? zxv_boolean(zxv_truth(value)) : value);
    u_push(values, open ? zxv_number(zxv_truth(value)) : value);
  }
  zx_value node = geometry(zxv_string(tag), values);
  u_set(node, "type", zxv_string(name));
  u_set(node, "parameters", params);
  u_set(node, "name", zxv_string(""));
  u_set(node, "copy", zxv_bind(radial_copy, node));
  return node;
}

static zx_value radial_geometry(int kind, zx_value args) {
  return build_radial(kind, args, 0);
}

/* The area light uses its current emitting surface for both conversions. */
static zx_value light_power(zx_value captures, zx_value args) {
  zx_value node = u_at(captures, 0);
  double solid_angle = u_at_number(captures, 1);
  if (zxv_truth(u_get(node, "isRectAreaLight"))) {
    double width = u_num(node, "width"), height = u_num(node, "height");
    if (!u_length(args)) {
      return zxv_number(u_num(node, "intensity") * width * height * solid_angle);
    }
    solid_angle = width * height * solid_angle;
  }
  if (u_length(args)) {
    u_number(node, "intensity", u_at_number(args, 0) / solid_angle);
    return zxv_undefined();
  }
  return zxv_number(u_num(node, "intensity") * solid_angle);
}

static zx_value make_scene_item(zx_value which, zx_value args) {
  int kind = (int)zxv_as_number(which);
  if (kind >= RING_SHAPE) {
    return radial_geometry(kind, args);
  }
  if (kind == OBJECT_NODE || kind == BONE_NODE) {
    zx_value obj =
        object3d(zxv_string("group"), kind == OBJECT_NODE ? "Object3D" : "Bone");
    bind_copy(obj);
    if (kind == BONE_NODE) {
      u_set(obj, "isBone", zxv_boolean(1));
    }
    return obj;
  }
  const char *type = kind == POINT_LIGHT  ? "PointLight"
                     : kind == SPOT_LIGHT ? "SpotLight"
                                          : "Light";
  zx_value node = light(zxv_string(kind == LIGHT_NODE    ? "group"
                                   : kind == POINT_LIGHT ? "pointLight"
                                                         : "spotLight"),
                        type, u_at(args, 0), u_at(args, 1));
  if (kind == LIGHT_NODE) {
    return node;
  }
  u_set(node, "shadow", make_shadow(0, kind == SPOT_LIGHT));
  zx_value power = zxv_bind(
      light_power, zxv_list(node, zxv_number(kind == POINT_LIGHT ? 12.566370614359172
                                                                 : 3.141592653589793)));
  zxv_define_property(node, zxv_string("power"),
                      zxv_record("get", power, "set", power));
  scene_number(node, "distance", u_at(args, 2), 0);
  scene_number(node, "decay", u_at(args, kind == SPOT_LIGHT ? 5 : 3), 2);
  if (kind == SPOT_LIGHT) {
    u_set(node, "isSpotLight", zxv_boolean(1));
    u_set(node, "target", make_scene_item(zxv_number(OBJECT_NODE), zxv_array()));
    u_set(node, "map", zxv_null());
    u_number(u_get(node, "position"), "y", 1);
    update_local_matrix(node);
    scene_number(node, "angle", u_at(args, 3), 1.0471975511965976);
    scene_number(node, "penumbra", u_at(args, 4), 0);
  } else {
    u_set(node, "isPointLight", zxv_boolean(1));
  }
  return node;
}

static zx_value transform_clone(zx_value obj, zx_value args) {
  zx_value copy =
      zxv_truth(u_get(obj, "isGroup"))
          ? three_group()
          : make_scene_item(
                zxv_number(zxv_truth(u_get(obj, "isBone")) ? BONE_NODE : OBJECT_NODE),
                zxv_array());
  return zxv_method2(copy, "copy", obj, u_at(args, 0));
}

static zx_value radial_json(zx_value kind, zx_value args) {
  return build_radial((int)zxv_as_number(kind), u_at(args, 0), 1);
}

zx_value three_scene_items(zx_value numerics) {
  u_set(object_class(), "_numerics", numerics);
  const char *names[] = {"Object3D",         "Bone",        "Light",
                         "PointLight",       "SpotLight",   "RingGeometry",
                         "CylinderGeometry", "ConeGeometry"};
  zx_value api = zxv_object();
  for (int i = 0; i <= CONE_SHAPE; i++) {
    u_set(api, names[i],
          i == OBJECT_NODE ? object_class() : zxv_bind(make_scene_item, zxv_number(i)));
    if (i >= RING_SHAPE) {
      u_set(u_get(api, names[i]), "fromJSON", zxv_bind(radial_json, zxv_number(i)));
    }
  }
  return api;
}

#include "views.h"

#include "nodes.h"
