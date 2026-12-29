#ifndef THREE_DRAW_QUEUE_H
#define THREE_DRAW_QUEUE_H

static zx_value queue_mesh(zx_value cap, zx_value args) {
  zx_value node = u_at(args, 0), geometry = u_get(node, "geometry"),
           material = u_get(node, "material"), camera = u_at(cap, 2);
  if (!u_is_object(geometry) || !zxv_truth(u_get(node, "isMesh")) ||
      !zxv_truth(u_get(material, "visible")) ||
      !zxv_truth(zxv_method1(u_get(node, "layers"), "test", u_get(camera, "layers")))) {
    return zxv_undefined();
  }
  zx_value center = vec3(0, 0, 0);
  if (u_is_function(u_get(geometry, "computeBoundingSphere")) &&
      u_is_null(u_get(geometry, "boundingSphere"))) {
    zxv_method0(geometry, "computeBoundingSphere");
  }
  zx_value sphere = u_get(geometry, "boundingSphere");
  if (u_is_object(sphere)) {
    zxv_method1(center, "copy", u_get(sphere, "center"));
  }
  zxv_method1(center, "applyMatrix4", u_get(node, "matrixWorld"));
  zxv_method1(center, "project", camera);
  zx_value group = zxv_number(0);
  for (zx_value parent = u_get(node, "parent"); u_is_object(parent);
       parent = u_get(parent, "parent")) {
    if (zxv_truth(u_get(parent, "isGroup"))) {
      group = u_get(parent, "renderOrder");
      break;
    }
  }
  zx_value entry = zxv_record("object", node, "geometry", geometry, "material",
                              material, "id", u_get(node, "id"), "groupOrder", group,
                              "renderOrder", u_get(node, "renderOrder"), "z",
                              u_get(center, "z"), "group", zxv_null());
  u_push(u_at(cap, zxv_truth(u_get(material, "transparent")) ? 1 : 0), entry);
  return zxv_undefined();
}

static zx_value default_order(zx_value transparent, zx_value args) {
  zx_value a = u_at(args, 0), b = u_at(args, 1);
  double delta = u_num(a, "groupOrder") - u_num(b, "groupOrder");
  if (!delta) {
    delta = u_num(a, "renderOrder") - u_num(b, "renderOrder");
  }
  if (!delta && !zxv_truth(transparent)) {
    delta = u_num(u_get(a, "material"), "id") - u_num(u_get(b, "material"), "id");
  }
  if (!delta) {
    delta = (zxv_truth(transparent) ? -1 : 1) * (u_num(a, "z") - u_num(b, "z"));
  }
  if (!delta) {
    delta = u_num(a, "id") - u_num(b, "id");
  }
  return zxv_number(delta);
}

static void submit_queues(zx_value renderer, zx_value scene, zx_value camera,
                          zx_value stats) {
  if (zxv_truth(u_get(scene, "matrixWorldAutoUpdate"))) {
    zxv_method0(scene, "updateMatrixWorld");
  }
  if (u_is_null(u_get(camera, "parent")) &&
      zxv_truth(u_get(camera, "matrixWorldAutoUpdate"))) {
    zxv_method0(camera, "updateMatrixWorld");
  }
  zx_value lists = zxv_list(zxv_array(), zxv_array(), camera);
  zxv_method1(scene, "traverseVisible", zxv_bind(queue_mesh, lists));
  for (int pass = 0; pass < 2; pass++) {
    zx_value list = u_at(lists, pass),
             compare = u_get(renderer, pass ? "_transparentSort" : "_opaqueSort");
    if (zxv_truth(u_get(renderer, "sortObjects")) && u_length(list) > 1) {
      zxv_method1(list, "sort",
                  u_is_function(compare) ? compare
                                         : zxv_bind(default_order, zxv_boolean(pass)));
    }
    for (size_t i = 0; i < u_length(list); i++) {
      zx_value item = u_at(list, i), obj = u_get(item, "object"),
               args = zxv_list(renderer, scene, camera, u_get(item, "geometry"),
                               u_get(item, "material"), zxv_null());
      // Pass the resolved order to the host without reordering the scene graph.
      u_number(u_get(obj, "props"), "renderOrder", i);
      zxv_call_this(u_get(obj, "onBeforeRender"), obj, args);
      direct_triangles(renderer, camera, u_get(item, "geometry"),
                       u_get(item, "material"), obj, zxv_null());
      count_draw(stats, zxv_list(obj));
      zxv_call_this(u_get(obj, "onAfterRender"), obj, args);
    }
  }
}
#endif
