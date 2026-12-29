#ifndef THREE_DRAWABLE_H
#define THREE_DRAWABLE_H

static zx_value update_morphs(zx_value obj, zx_value args) {
  (void)args;
  zx_value attrs = u_get(u_get(obj, "geometry"), "morphAttributes");
  if (!u_is_object(attrs)) {
    return zxv_undefined();
  }
  zx_value keys = zxv_keys(attrs);
  if (!u_length(keys)) {
    return zxv_undefined();
  }
  zx_value data = zxv_get(attrs, u_at(keys, 0));
  if (u_is_undefined(data)) {
    return zxv_undefined();
  }
  zx_value weights = zxv_array(), lookup = zxv_object();
  for (size_t i = 0; i < u_length(data); i++) {
    zx_value name = u_get(u_at(data, i), "name");
    u_push(weights, zxv_number(0));
    zxv_set(lookup, zxv_truth(name) ? name : zxv_to_string(zxv_number(i)),
            zxv_number(i));
  }
  u_set(obj, "morphTargetInfluences", weights);
  u_set(obj, "morphTargetDictionary", lookup);
  return zxv_undefined();
}

static void bind_morphs(zx_value obj) {
  u_set(obj, "updateMorphTargets", zxv_bind(update_morphs, obj));
  update_morphs(obj, zxv_array());
}

static zx_value vertex_position(zx_value mesh, zx_value args) {
  zx_value geo = u_get(mesh, "geometry"), target = u_at(args, 1);
  int index = u_int(args, 0);
  XYZ base = read_point(node_attr(geo, "position"), index), delta = xyz(0, 0, 0);
  zx_value attrs = u_get(geo, "morphAttributes"),
           influences = u_get(mesh, "morphTargetInfluences");
  if (u_is_object(attrs) && zxv_is_array(influences)) {
    zx_value morphs = u_get(attrs, "position");
    if (zxv_is_array(morphs)) {
      for (size_t i = 0; i < u_length(morphs); i++) {
        double weight = u_at_number(influences, i);
        if (weight) {
          XYZ p = read_point(u_at(morphs, i), index);
          if (!zxv_truth(u_get(geo, "morphTargetsRelative"))) {
            p = minus3(p, base);
          }
          delta = plus3(delta, scale3(p, weight));
        }
      }
    }
  }
  return put3(target, plus3(base, delta));
}

static void replace_part(zx_value dest, zx_value src, const char *key) {
  zx_value children = u_get(dest, "children"), value = u_get(src, key);
  int index = three_index(children, u_get(dest, key));
  if (zxv_is_array(value)) {
    value = zxv_method0(value, "slice");
  }
  if (index >= 0) {
    zxv_set(children, zxv_number(index), value);
  }
  u_set(dest, key, value);
}

static zx_value drawable_copy(zx_value dest, zx_value args) {
  zx_value src = u_at(args, 0);
  copy_transform(dest, src, u_at(args, 1));
  if (zxv_truth(u_get(dest, "isSprite"))) {
    zxv_method1(u_get(dest, "center"), "copy", u_get(src, "center"));
  } else {
    replace_part(dest, src, "geometry");
  }
  replace_part(dest, src, "material");
  if (zxv_truth(u_get(dest, "isMesh"))) {
    zx_value weights = u_get(src, "morphTargetInfluences"),
             map = u_get(src, "morphTargetDictionary");
    if (zxv_is_array(weights)) {
      u_set(dest, "morphTargetInfluences", zxv_method0(weights, "slice"));
    }
    if (u_is_object(map)) {
      zx_value own = zxv_object(), keys = zxv_keys(map);
      for (size_t i = 0; i < u_length(keys); i++) {
        zx_value k = u_at(keys, i);
        zxv_set(own, k, zxv_get(map, k));
      }
      u_set(dest, "morphTargetDictionary", own);
    }
  }
  return dest;
}

static zx_value mesh_clone(zx_value src, zx_value args) {
  zx_value copy = three_mesh(u_get(src, "geometry"), u_get(src, "material"));
  return zxv_method2(copy, "copy", src, u_at(args, 0));
}

static void bind_mesh(zx_value obj) {
  u_set(obj, "raycast", zxv_bind(pick_mesh, obj));
  u_set(obj, "isMesh", zxv_boolean(1));
  u_number(obj, "count", 1);
  bind_morphs(obj);
  u_set(obj, "getVertexPosition", zxv_bind(vertex_position, obj));
  u_set(obj, "copy", zxv_bind(drawable_copy, obj));
  u_set(obj, "clone", zxv_bind(mesh_clone, obj));
}

/* All sprites in a module share one indexed quad with interleaved UVs. */
static zx_value sprite_geometry(zx_value api) {
  zx_value geo = u_get(api, "_spriteGeometry");
  if (u_is_object(geo)) {
    return geo;
  }
  geo = zxv_call0(u_get(api, "BufferGeometry"));
  const double points[] = {-.5, -.5, 0, 0, 0, .5,  -.5, 0, 1, 0,
                           .5,  .5,  0, 1, 1, -.5, .5,  0, 0, 1};
  const double indices[] = {0, 1, 2, 0, 2, 3};
  zx_value array = u_get(zxv_call2(u_get(api, "Float32BufferAttribute"),
                                   number_list(points, 20), zxv_number(5)),
                         "array");
  zx_value rows = zxv_call2(u_get(api, "InterleavedBuffer"), array, zxv_number(5));
  zxv_method1(geo, "setIndex", number_list(indices, 6));
  const char *names[] = {"position", "uv"};
  for (int i = 0; i < 2; i++) {
    zx_value attr =
        zxv_invoke(u_get(api, "InterleavedBufferAttribute"), rows,
                   zxv_number(i ? 2 : 3), zxv_number(i ? 3 : 0), zxv_boolean(0));
    zxv_method2(geo, "setAttribute", zxv_string(names[i]), attr);
  }
  u_set(api, "_spriteGeometry", geo);
  return geo;
}
#endif
