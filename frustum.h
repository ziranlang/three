#ifndef THREE_FRUSTUM_H
#define THREE_FRUSTUM_H

enum {
  FR_PROJECTION,
  FR_POINT,
  FR_SPHERE,
  FR_BOX,
  FR_OBJECT,
  FR_SPRITE,
  FR_CLONE,
  FR_SET,
  FR_COPY
};

/* Extract inward-facing half spaces from column-major clip matrices. */
static void projection_planes(zx_value planes, zx_value m, int system, int reverse) {
  for (int i = 0; i < 6; i++) {
    double a[4], sign = (i == 0 || i == 3 || i == 4) ? -1 : 1;
    int depthOnly = (i == 4 && reverse) || (i == 5 && !reverse && system == 2001);
    if (i == 5 && reverse) {
      sign = -1;
    }
    for (int j = 0; j < 4; j++) {
      double v = u_at_number(m, 4 * j + i / 2);
      a[j] = depthOnly ? v : u_at_number(m, 4 * j + 3) + sign * v;
    }
    XYZ n = xyz(a[0], a[1], a[2]);
    double size = len3(n);
    zx_value p = u_at(planes, i);
    put3(u_get(p, "normal"), unit3(n));
    u_number(p, "constant", a[3] / size);
  }
}

static int visible_in(zx_value planes, int op, zx_value item) {
  for (int i = 0; i < 6; i++) {
    zx_value p = u_at(planes, i);
    XYZ v;
    if (op == FR_POINT) {
      v = coord(item);
    } else if (op == FR_SPHERE) {
      v = field3(item, "center");
    } else {
      XYZ low = field3(item, "min"), high = field3(item, "max"),
          n = field3(p, "normal");
      v = xyz(n.x > 0 ? high.x : low.x, n.y > 0 ? high.y : low.y,
              n.z > 0 ? high.z : low.z);
    }
    if (plane_distance(p, v) < (op == FR_SPHERE ? -u_num(item, "radius") : 0)) {
      return 0;
    }
  }
  return 1;
}

/* Frusta test world-space bounds without changing the object's local sphere. */
static zx_value world_sphere(zx_value item, int sprite) {
  zx_value sphere = spatial_item(BALL, zxv_array());
  if (sprite) {
    zx_value center = u_get(item, "center");
    double offset = u_value_number(zxv_method1(center, "distanceTo", vec2(.5, .5)));
    u_number(sphere, "radius", .7071067811865476 + offset);
  } else {
    zx_value source =
        u_is_undefined(u_get(item, "boundingSphere")) ? u_get(item, "geometry") : item;
    if (u_is_null(u_get(source, "boundingSphere"))) {
      zxv_method0(source, "computeBoundingSphere");
    }
    zxv_method1(sphere, "copy", u_get(source, "boundingSphere"));
  }
  return zxv_method1(sphere, "applyMatrix4", u_get(item, "matrixWorld"));
}

static zx_value frustum_op(zx_value c, zx_value args) {
  zx_value self = u_at(c, 0), arg = u_at(args, 0), planes = u_get(self, "planes");
  int op = u_int(c, 1);
  if (!op) {
    projection_planes(planes, u_get(arg, "elements"), u_int(args, 1),
                      zxv_truth(u_at(args, 2)));
    return self;
  }
  int multiple = u_int(c, 2) == FRUSTUMS;
  if (op == FR_CLONE) {
    zx_value copy = spatial_item(u_int(c, 2), zxv_array());
    return multiple ? copy : zxv_method1(copy, "copy", self);
  }
  if (op == FR_SET || op == FR_COPY) {
    zx_value source = op == FR_COPY ? u_get(arg, "planes") : args;
    for (int i = 0; i < 6; i++) {
      zxv_method1(u_at(planes, i), "copy", u_at(source, i));
    }
    return self;
  }
  zx_value array = u_at(args, 1), cameras = zxv_undefined();
  if (multiple) {
    if (!u_is_object(array) ||
        (op == FR_OBJECT && !zxv_truth(u_get(array, "isArrayCamera")))) {
      return zxv_boolean(0);
    }
    cameras = u_get(array, "cameras");
    if (!zxv_truth(cameras) || !u_length(cameras)) {
      return zxv_boolean(0);
    }
  }
  if (op == FR_OBJECT || op == FR_SPRITE) {
    arg = world_sphere(arg, op == FR_SPRITE);
    op = FR_SPHERE;
  }
  if (!multiple) {
    return zxv_boolean(visible_in(planes, op, arg));
  }
  zx_value elements = zxv_array();
  for (size_t i = 0; i < u_length(cameras); i++) {
    zx_value cam = u_at(cameras, i);
    matrix_product(elements, u_get(u_get(cam, "projectionMatrix"), "elements"),
                   u_get(u_get(cam, "matrixWorldInverse"), "elements"), 4);
    projection_planes(planes, elements, (int)u_num(cam, "coordinateSystem"),
                      zxv_truth(u_get(cam, "reversedDepth")));
    if (visible_in(planes, op, arg)) {
      return zxv_boolean(1);
    }
  }
  return zxv_boolean(0);
}

#endif
