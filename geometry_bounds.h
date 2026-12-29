#ifndef THREE_GEOMETRY_BOUNDS_H
#define THREE_GEOMETRY_BOUNDS_H

/* Bounding boxes include morph extrema. The radius is the largest actual
 * vertex distance from the box center, including each morphed position. */
static void geometry_box(zx_value box, zx_value pos, zx_value morph, int relative) {
  zxv_method1(box, "setFromBufferAttribute", pos);
  if (!zxv_truth(morph)) {
    return;
  }
  zx_value extents = spatial_item(BOX3, zxv_array());
  const char *edges[] = {"min", "max"};
  zx_value point = vec3(0, 0, 0);
  for (size_t i = 0; i < u_length(morph); i++) {
    zxv_method1(extents, "setFromBufferAttribute", u_at(morph, i));
    for (int j = 0; j < 2; j++) {
      XYZ v = field3(extents, edges[j]);
      if (relative) {
        v = plus3(v, field3(box, edges[j]));
      }
      expand_bounds(box, put3(point, v), 3);
    }
  }
}

static zx_value geometry_bounds(zx_value capture, zx_value args) {
  (void)args;
  zx_value node = u_at(capture, 0), pos = u_get(u_get(node, "attributes"), "position");
  int sphere = u_int(capture, 1),
      relative = zxv_truth(u_get(node, "morphTargetsRelative"));
  const char *key = sphere ? "boundingSphere" : "boundingBox";
  zx_value bounds = u_get(node, key);
  if (u_is_null(bounds)) {
    bounds = spatial_item(sphere ? BALL : BOX3, zxv_array());
    u_set(node, key, bounds);
  }
  if (u_is_undefined(pos)) {
    if (!sphere) {
      zxv_method0(bounds, "makeEmpty");
    }
    return zxv_undefined();
  }
  if (zxv_truth(u_get(pos, "isGLBufferAttribute"))) {
    if (sphere) {
      zxv_method2(bounds, "set", vec3(0, 0, 0), zxv_number(INFINITY));
    } else {
      zxv_method2(bounds, "set", vec3(-INFINITY, -INFINITY, -INFINITY),
                  vec3(INFINITY, INFINITY, INFINITY));
    }
    return zxv_undefined();
  }
  zx_value box = sphere ? spatial_item(BOX3, zxv_array()) : bounds;
  zx_value morph = u_get(u_get(node, "morphAttributes"), "position");
  geometry_box(box, pos, morph, relative);
  if (sphere) {
    zx_value center = zxv_method1(box, "getCenter", u_get(bounds, "center"));
    zx_value v = vec3(0, 0, 0), base = vec3(0, 0, 0);
    size_t count = zxv_truth(morph) ? u_length(morph) : 0;
    double max_sq = 0;
    for (size_t i = 0; i <= count; i++) {
      zx_value attr = i ? u_at(morph, i - 1) : pos;
      for (int j = 0; j < u_num(attr, "count"); j++) {
        zxv_method2(v, "fromBufferAttribute", attr, zxv_number(j));
        if (i && relative) {
          zxv_method2(base, "fromBufferAttribute", pos, zxv_number(j));
          zxv_method1(v, "add", base);
        }
        double sq = u_value_number(zxv_method1(center, "distanceToSquared", v));
        if (sq > max_sq || isnan(sq)) {
          max_sq = sq;
        }
      }
    }
    u_number(bounds, "radius", sqrt(max_sq));
  }
  return zxv_undefined();
}

enum {
  GEO_MATRIX,
  GEO_CENTER,
  GEO_TRANSLATE,
  GEO_SCALE,
  GEO_ROTATE_X,
  GEO_ROTATE_Y,
  GEO_ROTATE_Z,
  GEO_QUATERNION,
  GEO_LOOK_AT
};

static zx_value geometry_transform(zx_value capture, zx_value args) {
  int op = u_int(capture, 1);
  zx_value node = u_at(capture, 0), m = u_at(args, 0);
  if (op == GEO_CENTER) {
    zxv_method0(node, "computeBoundingBox");
    zx_value center =
        zxv_method1(u_get(node, "boundingBox"), "getCenter", vec3(0, 0, 0));
    zxv_method0(center, "negate");
    return zxv_method3(node, "translate", u_get(center, "x"), u_get(center, "y"),
                       u_get(center, "z"));
  }
  if (op == GEO_LOOK_AT) {
    XYZ x, y, z;
    world_look_axes(coord(m), xyz(0, 0, 0), xyz(0, 1, 0), &x, &y, &z);
    double q[4];
    basis_quaternion(q, x, y, z);
    m = matrix(4, zxv_array());
    compose_basis(m, xyz(0, 0, 0), q, xyz(1, 1, 1));
  } else if (op >= GEO_TRANSLATE) {
    const char *operations[] = {"makeTranslation", "makeScale",
                                "makeRotationX",   "makeRotationY",
                                "makeRotationZ",   "makeRotationFromQuaternion"};
    m = matrix(4, zxv_array());
    zxv_call(u_get(m, operations[op - GEO_TRANSLATE]), args);
  }
  zx_value attrs = u_get(node, "attributes");
  const char *names[] = {"position", "normal", "tangent"};
  const char *methods[] = {"applyMatrix4", "applyNormalMatrix", "transformDirection"};
  for (int i = 0; i < 3; i++) {
    zx_value attr = u_get(attrs, names[i]);
    if (!u_is_undefined(attr)) {
      zx_value transform =
          i == 1 ? zxv_method1(matrix(3, zxv_array()), "getNormalMatrix", m) : m;
      zxv_call1(u_get(attr, methods[i]), transform);
      u_set(attr, "needsUpdate", zxv_boolean(1));
    }
  }
  if (!u_is_null(u_get(node, "boundingBox"))) {
    zxv_method0(node, "computeBoundingBox");
  }
  if (!u_is_null(u_get(node, "boundingSphere"))) {
    zxv_method0(node, "computeBoundingSphere");
  }
  return node;
}

static zx_value attach_geometry(zx_value capture, zx_value args) {
  (void)capture;
  zx_value node = u_at(args, 0);
  const char *transforms[] = {"applyMatrix4", "center",          "translate",
                              "scale",        "rotateX",         "rotateY",
                              "rotateZ",      "applyQuaternion", "lookAt"};
  bind_ops(node, transforms, u_count(transforms), 0, geometry_transform);
  u_set(node, "computeBoundingBox", u_bind(geometry_bounds, node, 0, 0));
  u_set(node, "computeBoundingSphere", u_bind(geometry_bounds, node, 1, 0));
  return node;
}
#endif
