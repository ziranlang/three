#ifndef THREE_HELPER_LINES_H
#define THREE_HELPER_LINES_H

/* Camera and bone guides keep their attributes alive across updates so
 * existing renderer bindings and application references observe each edit. */
static void guide_point(zx_value attr, zx_value index, zx_value point) {
  zxv_invoke(u_get(attr, "setXYZ"), index, u_get(point, "x"), u_get(point, "y"),
             u_get(point, "z"));
}

static void guide_color(zx_value attr, int index, zx_value color) {
  zxv_invoke(u_get(attr, "setXYZ"), zxv_number(index), u_get(color, "r"),
             u_get(color, "g"), u_get(color, "b"));
}

static zx_value guide_colors(zx_value obj, zx_value args) {
  zx_value attr = node_attr(u_get(obj, "geometry"), "color");
  int bones = zxv_truth(u_get(obj, "isSkeletonHelper"));
  for (int i = 0; i < (int)u_num(attr, "count"); i++) {
    int k = bones ? i % 2 : i < 24 ? 0 : i < 32 ? 1 : i < 38 ? 2 : i < 40 ? 3 : 4;
    guide_color(attr, i, u_at(args, k));
  }
  u_set(attr, "needsUpdate", zxv_boolean(1));
  return obj;
}

static void guide_buffers(zx_value obj, int count, const int *palette, int length) {
  zx_value values = zxv_array(), colors = zxv_array();
  for (int i = 0; i < count * 3; i++) {
    u_push(values, zxv_number(0));
  }
  node_buffer(obj, "position", values, 3);
  node_buffer(obj, "color", zxv_method0(values, "slice"), 3);
  for (int i = 0; i < length; i++) {
    u_push(colors,
           zxv_call1(u_get(u_get(obj, "_api"), "Color"), zxv_number(palette[i])));
  }
  u_set(u_get(obj, "material"), "vertexColors", zxv_boolean(1));
  u_set(u_get(obj, "material"), "toneMapped", zxv_boolean(0));
  u_set(obj, "setColors", zxv_bind(guide_colors, obj));
  guide_colors(obj, colors);
}

static void skeleton_lines(zx_value obj) {
  zx_value root = u_get(obj, "root"), bones = u_get(obj, "bones");
  zx_value pos = node_attr(u_get(obj, "geometry"), "position");
  zx_value inverse = matrix(4, zxv_array()), relative = matrix(4, zxv_array());
  inverse4(inverse, u_get(root, "matrixWorld"));
  zx_value point = vec3(0, 0, 0);
  int index = 0;
  for (size_t i = 0; i < u_length(bones); i++) {
    zx_value bone = u_at(bones, i), parent = u_get(bone, "parent");
    if (u_is_object(parent) && zxv_truth(u_get(parent, "isBone"))) {
      for (int j = 0; j < 2; j++) {
        zxv_method2(relative, "multiplyMatrices", inverse,
                    u_get(j ? parent : bone, "matrixWorld"));
        zxv_method1(point, "setFromMatrixPosition", relative);
        guide_point(pos, zxv_number(index++), point);
      }
    }
  }
  u_set(pos, "needsUpdate", zxv_boolean(1));
}

static int collect_bones(zx_value node, zx_value list) {
  int count = 0;
  if (zxv_truth(u_get(node, "isBone"))) {
    u_push(list, node);
    zx_value parent = u_get(node, "parent");
    if (u_is_object(parent) && zxv_truth(u_get(parent, "isBone"))) {
      count += 2;
    }
  }
  zx_value children = u_get(node, "children");
  for (size_t i = 0; i < u_length(children); i++) {
    zx_value item = u_at(children, i);
    if (zxv_truth(u_get(item, "isObject3D"))) {
      count += collect_bones(item, list);
    }
  }
  return count;
}

static void camera_guide(zx_value obj, zx_value cam) {
  const char *vertices[] = {"n1",  "n2",  "n2",  "n4",  "n4", "n3", "n3",  "n1",  "f1",
                            "f2",  "f2",  "f4",  "f4",  "f3", "f3", "f1",  "n1",  "f1",
                            "n2",  "f2",  "n3",  "f3",  "n4", "f4", "p",   "n1",  "p",
                            "n2",  "p",   "n3",  "p",   "n4", "u1", "u2",  "u2",  "u3",
                            "u3",  "u1",  "c",   "t",   "p",  "c",  "cn1", "cn2", "cn3",
                            "cn4", "cf1", "cf2", "cf3", "cf4"};
  zx_value map = zxv_object();
  for (size_t i = 0; i < u_count(vertices); i++) {
    zx_value list = u_get(map, vertices[i]);
    if (u_is_undefined(list)) {
      list = zxv_array();
      u_set(map, vertices[i], list);
    }
    u_push(list, zxv_number(i));
  }
  u_set(obj, "pointMap", map);
  if (u_is_function(u_get(cam, "updateProjectionMatrix"))) {
    zxv_method0(cam, "updateProjectionMatrix");
  }
  const int palette[] = {0xffaa00, 0xff0000, 0x00aaff, 0xffffff, 0x333333};
  guide_buffers(obj, u_count(vertices), palette, u_count(palette));
}

static void camera_lines(zx_value obj, zx_value cam) {
  zx_value pos = node_attr(u_get(obj, "geometry"), "position"),
           map = u_get(obj, "pointMap"), point = vec3(0, 0, 0);
  int reversed = zxv_truth(u_get(cam, "reversedDepth"));
  double system = u_num(cam, "coordinateSystem");
  if (!reversed && system != 2000 && system != 2001) {
    zxv_throw(zxv_string("Invalid camera coordinate system"));
  }
  double near_z = reversed ? 1 : (system == 2001 ? 0 : -1), far_z = reversed ? 0 : 1;
  const char *names[] = {"n1",  "n2",  "n3",  "n4",  "f1",  "f2",  "f3",
                         "f4",  "u1",  "u2",  "u3",  "c",   "t",   "cn1",
                         "cn2", "cn3", "cn4", "cf1", "cf2", "cf3", "cf4"};
  const double x[] = {-1, 1, -1, 1, -1, 1, -1, 1, .7, -.7, 0,
                      0,  0, -1, 1, 0,  0, -1, 1, 0,  0};
  const double y[] = {-1, -1, 1, 1, -1, -1, 1, 1, 1.1, 1.1, 2,
                      0,  0,  0, 0, -1, 1,  0, 0, -1,  1};
  for (size_t i = 0; i < u_count(names); i++) {
    int far_plane = (i >= 4 && i < 8) || i == 12 || i >= 17;
    put3(point, xyz(x[i], y[i], far_plane ? far_z : near_z));
    zxv_method1(point, "applyMatrix4", u_get(cam, "projectionMatrixInverse"));
    zx_value slots = u_get(map, names[i]);
    for (size_t j = 0; j < u_length(slots); j++) {
      guide_point(pos, u_at(slots, j), point);
    }
  }
  u_set(pos, "needsUpdate", zxv_boolean(1));
}
#endif
