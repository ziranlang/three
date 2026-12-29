#ifndef THREE_BATCH_DRAW_H
#define THREE_BATCH_DRAW_H

static zx_value compare_batch_depth(zx_value transparent, zx_value args) {
  double delta = u_num(u_at(args, 0), "z") - u_num(u_at(args, 1), "z");
  return zxv_number(zxv_truth(transparent) ? -delta : delta);
}

/* The bounds and the sort axis are both expressed in batch-local space. */
static zx_value prepare_batch(zx_value obj, zx_value args) {
  zx_value camera = u_at(args, 2), material = u_at(args, 4), api = u_get(obj, "_api"),
           world = u_get(obj, "matrixWorld"),
           cameraWorld = u_get(camera, "matrixWorld");
  int cull = zxv_truth(u_get(obj, "perObjectFrustumCulled")),
      sort = zxv_truth(u_get(obj, "sortObjects")),
      array = zxv_truth(u_get(camera, "isArrayCamera"));
  zx_value frustum = zxv_undefined(), temp = matrix(4, zxv_array());
  if (cull) {
    frustum = zxv_call0(u_get(api, array ? "FrustumArray" : "Frustum"));
    if (!array) {
      zxv_method2(temp, "multiplyMatrices", u_get(camera, "projectionMatrix"),
                  u_get(camera, "matrixWorldInverse"));
      zxv_method1(temp, "multiply", world);
      zxv_method3(frustum, "setFromProjectionMatrix", temp,
                  u_get(camera, "coordinateSystem"), u_get(camera, "reversedDepth"));
    }
  }
  XYZ eye = xyz(0, 0, 0), forward = xyz(0, 0, -1);
  if (sort) {
    zxv_method0(zxv_method1(temp, "copy", world), "invert");
    eye = coord(
        zxv_method1(zxv_method1(vec3(0, 0, 0), "setFromMatrixPosition", cameraWorld),
                    "applyMatrix4", temp));
    forward = coord(
        zxv_method1(zxv_method1(vec3(0, 0, -1), "transformDirection", cameraWorld),
                    "transformDirection", temp));
  }
  zx_value list = zxv_array(), matrices = u_get(obj, "_matrices"),
           visible = u_get(obj, "_visible"), ids = u_get(obj, "_geometryIds"),
           sphere = zxv_call0(u_get(api, "Sphere"));
  for (size_t i = 0; i < u_length(matrices); i++) {
    if (!zxv_truth(u_at(visible, i))) {
      continue;
    }
    int id = u_int(ids, i);
    double z = 0;
    if (cull || sort) {
      zxv_method1(sphere, "copy", batch_bounds(obj, id, 1));
      zxv_method1(sphere, "applyMatrix4", u_at(matrices, i));
      if (cull &&
          !zxv_truth(zxv_method2(frustum, "intersectsSphere", sphere, camera))) {
        continue;
      }
      if (sort) {
        z = dot3(minus3(field3(sphere, "center"), eye), forward);
      }
    }
    zx_value range = u_at(u_get(obj, "_ranges"), id);
    u_push(list,
           zxv_record("start", u_get(range, "start"), "count", u_get(range, "count"),
                      "z", zxv_number(z), "index", zxv_number(i)));
  }
  if (sort) {
    zx_value fn = u_get(obj, "customSort");
    if (u_is_function(fn)) {
      zxv_call_this(fn, obj, zxv_list(list, camera));
    } else {
      zxv_method1(list, "sort",
                  zxv_bind(compare_batch_depth, u_get(material, "transparent")));
    }
  }
  zx_value order = zxv_array();
  for (size_t i = 0; i < u_length(list); i++) {
    u_push(order, u_get(u_at(list, i), "index"));
  }
  u_set(obj, "_drawOrder", order);
  return zxv_undefined();
}

static zx_value prepare_batch_shadow(zx_value obj, zx_value args) {
  return zxv_call_this(
      u_get(obj, "onBeforeRender"), obj,
      zxv_list(u_at(args, 0), zxv_null(), u_at(args, 3), u_at(args, 4), u_at(args, 5)));
}
#endif
