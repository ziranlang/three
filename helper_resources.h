#ifndef THREE_HELPER_RESOURCES_H
#define THREE_HELPER_RESOURCES_H

static void release_helper_part(zx_value part) {
  zxv_method0(u_get(part, "geometry"), "dispose");
  zxv_method0(u_get(part, "material"), "dispose");
}

/* Only release the helper's own drawables. Applications can attach other
 * children, and the source camera, skeleton or light is always borrowed. */
static zx_value helper_dispose(zx_value obj, zx_value args) {
  (void)args;
  int kind = (int)u_num(obj, "_kind");
  if (kind == ARROW) {
    release_helper_part(u_get(obj, "line"));
    release_helper_part(u_get(obj, "cone"));
  } else if (kind == PLANE_GUIDE) {
    release_helper_part(obj);
    release_helper_part(u_get(obj, "_fill"));
  } else if (kind == DIR_GUIDE) {
    release_helper_part(u_get(obj, "lightPlane"));
    release_helper_part(u_get(obj, "targetLine"));
  } else if (kind == SPOT_GUIDE) {
    release_helper_part(u_get(obj, "cone"));
  } else {
    release_helper_part(obj);
  }
  return zxv_undefined();
}

/* Directional and point helpers share their light's matrix. A spot helper
 * has its own local matrix, relative to the parent that displays it. */
static XYZ light_target(zx_value obj, zx_value light, int kind) {
  update_object_world(light, 0, 0, 1, 0);
  if (kind == SPOT_GUIDE) {
    zx_value parent = u_get(obj, "parent"), local = u_get(obj, "matrix"),
             world = u_get(light, "matrixWorld");
    if (u_is_object(parent)) {
      update_object_world(parent, 0, 0, 1, 0);
      inverse4(local, u_get(parent, "matrixWorld"));
      zxv_method1(local, "multiply", world);
    } else {
      zxv_method1(local, "copy", world);
    }
    zxv_method1(u_get(obj, "matrixWorld"), "copy", world);
  }
  zx_value target = u_get(light, "target");
  if (!u_is_object(target)) {
    return xyz(0, 0, 0);
  }
  update_object_world(target, 0, 0, 1, 0);
  return coord(zxv_method1(vec3(0, 0, 0), "setFromMatrixPosition",
                           u_get(target, "matrixWorld")));
}
#endif
