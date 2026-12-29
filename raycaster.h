#ifndef THREE_RAYCASTER_H
#define THREE_RAYCASTER_H

static zx_value controller_ray(zx_value caster, zx_value args) {
  zx_value matrix = u_get(u_at(args, 0), "matrixWorld"),
           elements = u_get(matrix, "elements"), ray = u_get(caster, "ray");
  put3(u_get(ray, "origin"), basis_column(elements, 12));
  put3(u_get(ray, "direction"), scale3(unit3(basis_column(elements, 8)), -1));
  return caster;
}

static void cast_tree(zx_value caster, zx_value obj, zx_value hits, int recursive) {
  if (!zxv_truth(u_get(obj, "isObject3D"))) {
    return;
  }
  if (zxv_truth(zxv_method1(u_get(obj, "layers"), "test", u_get(caster, "layers")))) {
    zx_value propagate = zxv_method2(obj, "raycast", caster, hits);
    if (zxv_equal(propagate, zxv_boolean(0))) {
      return;
    }
  }
  if (recursive) {
    zx_value children = u_get(obj, "children");
    for (size_t i = 0; i < u_length(children); i++) {
      cast_tree(caster, u_at(children, i), hits, 1);
    }
  }
}

static zx_value hit_order(zx_value unused, zx_value args) {
  (void)unused;
  return zxv_number(u_num(u_at(args, 0), "distance") -
                    u_num(u_at(args, 1), "distance"));
}

static zx_value cast_objects(zx_value capture, zx_value args) {
  zx_value caster = u_at(capture, 0), input = u_at(args, 0), hits = u_at(args, 2);
  if (u_is_undefined(hits)) {
    hits = zxv_array();
  }
  int recursive = u_is_undefined(u_at(args, 1)) || zxv_truth(u_at(args, 1));
  if (u_int(capture, 1)) {
    for (size_t i = 0; i < u_length(input); i++) {
      cast_tree(caster, u_at(input, i), hits, recursive);
    }
  } else {
    cast_tree(caster, input, hits, recursive);
  }
  zxv_method1(hits, "sort", zxv_bind(hit_order, zxv_undefined()));
  return hits;
}

static void bind_cast_queries(zx_value caster) {
  zx_value params =
      zxv_record("Mesh", zxv_object(), "Line", zxv_record("threshold", zxv_number(1)),
                 "LOD", zxv_object(), "Points", zxv_record("threshold", zxv_number(1)),
                 "Sprite", zxv_object());
  u_set(caster, "params", params);
  u_set(caster, "setFromXRController", zxv_bind(controller_ray, caster));
  u_set(caster, "intersectObject", u_bind(cast_objects, caster, 0, 0));
  u_set(caster, "intersectObjects", u_bind(cast_objects, caster, 1, 0));
}
#endif
