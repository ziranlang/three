#ifndef THREE_ORIENTATION_H
#define THREE_ORIENTATION_H

// Euler and Quaternion stay live even when users retain either reference or
// assign a single component. Convert only when the other view is read or edited.
static zx_value orientation_component(zx_value binding, zx_value args) {
  zx_value state = u_at(binding, 0), key = u_at(binding, 1);
  int side = u_int(binding, 2);
  zx_value euler = u_get(state, "euler"), quat = u_get(state, "quat");
  zx_value data = side ? quat : euler;
  if (u_num(state, "dirty") == side) {
    double q[4];
    if (side) {
      rotation_from_euler(q, euler);
      put3(quat, xyz(q[0], q[1], q[2]));
      u_number(quat, "w", q[3]);
    } else {
      q[0] = u_num(quat, "x");
      q[1] = u_num(quat, "y");
      q[2] = u_num(quat, "z");
      q[3] = u_num(quat, "w");
      zx_value m = zxv_record("elements", zxv_array());
      compose_basis(m, xyz(0, 0, 0), q, xyz(1, 1, 1));
      extract_euler(euler, u_get(m, "elements"), u_get(euler, "order"));
    }
    u_number(state, "dirty", -1);
  }
  if (u_length(args)) {
    zxv_set(data, key, u_at(args, 0));
    u_number(state, "dirty", 1 - side);
  }
  return zxv_get(data, key);
}

enum { OBJ_AXIS, OBJ_EULER, OBJ_QUAT, OBJ_APPLY, OBJ_LOCAL, OBJ_WORLD, OBJ_GET_WORLD };

static zx_value orientation_op(zx_value capture, zx_value args) {
  zx_value obj = u_at(capture, 0), q = u_get(obj, "quaternion"), arg = u_at(args, 0);
  int op = u_int(capture, 1);
  if (op == OBJ_GET_WORLD) {
    zxv_method2(obj, "updateWorldMatrix", zxv_boolean(1), zxv_boolean(0));
    split_basis(u_get(obj, "matrixWorld"), zxv_list(zxv_object(), arg, zxv_object()));
    return arg;
  }
  if (op == OBJ_AXIS) {
    zxv_method2(q, "setFromAxisAngle", arg, u_at(args, 1));
  }
  if (op == OBJ_EULER) {
    zxv_method1(q, "setFromEuler", arg);
  }
  if (op == OBJ_QUAT) {
    zxv_method1(q, "copy", arg);
  }
  if (op == OBJ_APPLY) {
    zxv_method1(q, "premultiply", arg);
  }
  if (op == OBJ_LOCAL || op == OBJ_WORLD) {
    double turn[4];
    zx_quat_axis_angle(turn, coord(arg), u_at_number(args, 1));
    zx_value r = zxv_record("x", zxv_number(turn[0]), "y", zxv_number(turn[1]), "z",
                            zxv_number(turn[2]), "w", zxv_number(turn[3]));
    if (op == OBJ_LOCAL) {
      zxv_method1(q, "multiply", r);
    } else {
      zxv_method1(q, "premultiply", r);
    }
  }
  return op >= OBJ_APPLY ? obj : zxv_undefined();
}

static zx_value empty_object_hook(zx_value self, zx_value args) {
  (void)self;
  (void)args;
  return zxv_undefined();
}

static void bind_orientation(zx_value obj, zx_value api) {
  zx_value e = zxv_call0(u_get(api, "Euler")), q = zxv_call0(u_get(api, "Quaternion"));
  zx_value state =
      zxv_record("euler", zxv_object(), "quat", zxv_object(), "dirty", zxv_number(-1));
  for (int side = 0; side < 2; side++) {
    zx_value view = side ? q : e, data = u_get(state, side ? "quat" : "euler");
    const char *keys[] = {"x", "y", "z", side ? "w" : "order"};
    for (int i = 0; i < 4; i++) {
      zx_value key = zxv_string(keys[i]);
      zxv_set(data, key, zxv_get(view, key));
      zx_value access =
          zxv_bind(orientation_component, zxv_list(state, key, zxv_number(side)));
      zxv_define_property(
          view, key,
          zxv_record("get", access, "set", access, "enumerable", zxv_boolean(1)));
    }
  }
  u_set(obj, "rotation", e);
  u_set(obj, "quaternion", q);
  const char *methods[] = {
      "setRotationFromAxisAngle", "setRotationFromEuler", "setRotationFromQuaternion",
      "applyQuaternion",          "rotateOnAxis",         "rotateOnWorldAxis",
      "getWorldQuaternion"};
  for (size_t i = 0; i < u_count(methods); i++) {
    u_set(obj, methods[i], u_bind(orientation_op, obj, i, 0));
  }
  const char *hooks[] = {"onBeforeRender", "onAfterRender", "onBeforeShadow",
                         "onAfterShadow", "raycast"};
  for (size_t i = 0; i < u_count(hooks); i++) {
    u_set(obj, hooks[i], zxv_bind(empty_object_hook, zxv_undefined()));
  }
  u_set(obj, "customDepthMaterial", zxv_undefined());
  u_set(obj, "customDistanceMaterial", zxv_undefined());
}
#endif
