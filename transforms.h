#ifndef THREE_TRANSFORMS_H
#define THREE_TRANSFORMS_H
#include "world.h"

/* Keep the matrix objects stable. Applications may keep references to them
 * or supply their own matrices when either automatic update is disabled. */
static void update_local_matrix(zx_value node) {
  double local[16];
  world_local(node, local);
  fill4(u_get(node, "matrix"), local);
  u_set(node, "matrixWorldNeedsUpdate", zxv_boolean(1));
}

/* updateMatrixWorld propagates a dirty flag through descendants.
 * updateWorldMatrix instead chooses the ancestor and descendant traversals
 * independently and leaves the dirty flag alone. */
static void update_object_world(zx_value node, int traversal, int force, int parents,
                                int descendants) {
  zx_value parent = u_get(node, "parent"), local = u_get(node, "matrix"),
           world = u_get(node, "matrixWorld");
  if (parents && u_is_object(parent)) {
    zxv_method2(parent, "updateWorldMatrix", zxv_boolean(1), zxv_boolean(0));
  }
  if (zxv_truth(u_get(node, "matrixAutoUpdate"))) {
    update_local_matrix(node);
  }
  if (!traversal || force || zxv_truth(u_get(node, "matrixWorldNeedsUpdate"))) {
    if (zxv_truth(u_get(node, "matrixWorldAutoUpdate"))) {
      if (u_is_object(parent)) {
        zxv_method2(world, "multiplyMatrices", u_get(parent, "matrixWorld"), local);
      } else {
        zxv_method1(world, "copy", local);
      }
    }
    if (traversal) {
      u_set(node, "matrixWorldNeedsUpdate", zxv_boolean(0));
      force = 1;
    }
  }
  if (zxv_truth(u_get(node, "isCamera"))) {
    inverse4(u_get(node, "matrixWorldInverse"), world);
  }
  if (descendants) {
    zx_value children = u_get(node, "children");
    for (size_t i = 0; i < u_length(children); i++) {
      zx_value child = u_at(children, i);
      if (!zxv_truth(u_get(child, "isObject3D"))) {
        continue;
      }
      if (traversal) {
        zxv_method1(child, "updateMatrixWorld", zxv_boolean(force));
      } else {
        zxv_method2(child, "updateWorldMatrix", zxv_boolean(0), zxv_boolean(1));
      }
    }
  }
}

/* Object3D.lookAt removes the parent's rotation from the world basis.
 * Moving after lookAt must not keep tracking the original target. */
static void orient_object(zx_value node, XYZ to) {
  double parent[16], world[16], local[16];
  update_object_world(node, 0, 0, 1, 0);
  read_matrix4(u_get(u_get(node, "matrixWorld"), "elements"), 0, world);
  zx_value owner = u_get(node, "parent");
  if (u_is_object(owner)) {
    read_matrix4(u_get(u_get(owner, "matrixWorld"), "elements"), 0, parent);
  } else {
    world_identity(parent);
  }
  XYZ x, y, z;
  XYZ up = u_is_object(u_get(node, "up")) ? field3(node, "up") : xyz(0, 1, 0);
  XYZ eye = world_column(world, 3), wx, wy, wz;
  int looks_back =
      zxv_truth(u_get(node, "isCamera")) || zxv_truth(u_get(node, "isLight"));
  if (looks_back) {
    world_look_axes(eye, to, up, &wx, &wy, &wz);
  } else {
    world_look_axes(to, eye, up, &wx, &wy, &wz);
  }
  XYZ px = unit3(world_column(parent, 0)), py = unit3(world_column(parent, 1)),
      pz = unit3(world_column(parent, 2));
  x = xyz(dot3(px, wx), dot3(py, wx), dot3(pz, wx));
  y = xyz(dot3(px, wy), dot3(py, wy), dot3(pz, wy));
  z = xyz(dot3(px, wz), dot3(py, wz), dot3(pz, wz));
  world_identity(local);
  world_set_column(local, 0, x, 0);
  world_set_column(local, 1, y, 0);
  world_set_column(local, 2, z, 0);
  put3(u_get(node, "rotation"), world_rotation(local));
}

static void preserve_world(zx_value node, zx_value child) {
  update_object_world(node, 0, 0, 1, 0);
  zx_value change = matrix(4, zxv_array());
  inverse4(change, u_get(node, "matrixWorld"));
  zx_value previous = u_get(child, "parent");
  if (u_is_object(previous)) {
    zxv_method2(previous, "updateWorldMatrix", zxv_boolean(1), zxv_boolean(0));
    zxv_method1(change, "multiply", u_get(previous, "matrixWorld"));
  }
  zxv_method1(child, "applyMatrix4", change);
}

enum {
  OBJECT_LOCAL_MATRIX,
  OBJECT_MATRIX_WORLD,
  OBJECT_WORLD_MATRIX,
  OBJECT_WORLD_POSITION,
  OBJECT_WORLD_DIRECTION,
  OBJECT_WORLD_SCALE,
  OBJECT_TO_WORLD,
  OBJECT_TO_LOCAL,
  OBJECT_MATRIX_APPLY,
  OBJECT_ROTATION_MATRIX,
  OBJECT_TRANSLATE_AXIS,
  OBJECT_TRANSLATE_X,
  OBJECT_TRANSLATE_Y,
  OBJECT_TRANSLATE_Z,
  OBJECT_ROTATE_X,
  OBJECT_ROTATE_Y,
  OBJECT_ROTATE_Z
};

static zx_value object_transform(zx_value cap, zx_value args) {
  zx_value node = u_at(cap, 0), arg = u_at(args, 0), world = u_get(node, "matrixWorld");
  int op = u_int(cap, 1);
  if (op == OBJECT_LOCAL_MATRIX) {
    update_local_matrix(node);
    return zxv_undefined();
  }
  if (op == OBJECT_MATRIX_WORLD || op == OBJECT_WORLD_MATRIX) {
    int traverse = op == OBJECT_MATRIX_WORLD;
    update_object_world(node, traverse, traverse && zxv_truth(arg),
                        !traverse && zxv_truth(arg),
                        traverse || zxv_truth(u_at(args, 1)));
    return zxv_undefined();
  }
  if (op >= OBJECT_WORLD_POSITION && op <= OBJECT_TO_LOCAL) {
    update_object_world(node, 0, 0, 1, 0);
    if (op == OBJECT_TO_WORLD) {
      return zxv_method1(arg, "applyMatrix4", world);
    }
    if (op == OBJECT_TO_LOCAL) {
      zx_value inverse = matrix(4, zxv_array());
      inverse4(inverse, world);
      return zxv_method1(arg, "applyMatrix4", inverse);
    }
    double m[16];
    read_matrix4(u_get(world, "elements"), 0, m);
    if (op == OBJECT_WORLD_DIRECTION) {
      return put3(arg, unit3(world_column(m, 2)));
    }
    return put3(arg, op == OBJECT_WORLD_POSITION ? world_column(m, 3) : world_scale(m));
  }
  if (op == OBJECT_MATRIX_APPLY || op == OBJECT_ROTATION_MATRIX) {
    double m[16];
    if (op == OBJECT_MATRIX_APPLY) {
      if (zxv_truth(u_get(node, "matrixAutoUpdate"))) {
        update_local_matrix(node);
      }
      zx_value local = u_get(node, "matrix");
      zxv_method1(local, "premultiply", arg);
      read_matrix4(u_get(local, "elements"), 0, m);
      world_decompose(node, m);
    } else {
      read_matrix4(u_get(arg, "elements"), 0, m);
      put3(u_get(node, "rotation"), world_rotation(m));
    }
    return zxv_undefined();
  }
  XYZ x, y, z;
  world_euler_axes(field3(node, "rotation"), &x, &y, &z);
  if (op >= OBJECT_ROTATE_X) {
    double local[16], turn[16];
    world_identity(local);
    world_set_column(local, 0, x, 0);
    world_set_column(local, 1, y, 0);
    world_set_column(local, 2, z, 0);
    zx_value rotation = matrix(4, zxv_array());
    const char *methods[] = {"makeRotationX", "makeRotationY", "makeRotationZ"};
    zxv_call1(u_get(rotation, methods[op - OBJECT_ROTATE_X]), arg);
    read_matrix4(u_get(rotation, "elements"), 0, turn);
    world_multiply(local, local, turn);
    put3(u_get(node, "rotation"), world_rotation(local));
  } else {
    XYZ axis = op == OBJECT_TRANSLATE_X ? x : op == OBJECT_TRANSLATE_Y ? y : z;
    if (op == OBJECT_TRANSLATE_AXIS) {
      XYZ a = coord(arg);
      axis = plus3(plus3(scale3(x, a.x), scale3(y, a.y)), scale3(z, a.z));
    }
    double distance = u_at_number(args, op == OBJECT_TRANSLATE_AXIS ? 1 : 0);
    put3(u_get(node, "position"),
         plus3(field3(node, "position"), scale3(axis, distance)));
  }
  return node;
}

static void bind_transforms(zx_value node, zx_value defaults) {
  u_set(node, "matrix", matrix(4, zxv_array()));
  u_set(node, "matrixWorld", matrix(4, zxv_array()));
  u_set(node, "matrixAutoUpdate", u_get(defaults, "DEFAULT_MATRIX_AUTO_UPDATE"));
  u_set(node, "matrixWorldAutoUpdate",
        u_get(defaults, "DEFAULT_MATRIX_WORLD_AUTO_UPDATE"));
  u_set(node, "matrixWorldNeedsUpdate", zxv_boolean(0));
  const char *methods[] = {"updateMatrix",
                           "updateMatrixWorld",
                           "updateWorldMatrix",
                           "getWorldPosition",
                           "getWorldDirection",
                           "getWorldScale",
                           "localToWorld",
                           "worldToLocal",
                           "applyMatrix4",
                           "setRotationFromMatrix",
                           "translateOnAxis",
                           "translateX",
                           "translateY",
                           "translateZ",
                           "rotateX",
                           "rotateY",
                           "rotateZ"};
  for (size_t i = 0; i < u_count(methods); i++) {
    u_set(node, methods[i], u_bind(object_transform, node, i, 0));
  }
}
#endif
