#ifndef THREE_MESH_PICK_H
#define THREE_MESH_PICK_H

/* A batch stores separate snapshots, but Three reports vertex and face indices
 * in the packed geometry. Keep the offsets out of attribute lookups. */
static void pick_geometry(zx_value obj, zx_value args, zx_value geo, zx_value world,
                          int instance, zx_value range) {
  zx_value pos = node_attr(geo, "position"), material = u_get(obj, "material");
  if (!u_is_object(pos) || u_is_undefined(material)) {
    return;
  }
  zx_value caster = u_at(args, 0), hits = u_at(args, 1), source = u_get(caster, "ray"),
           ray = zxv_method0(source, "clone");
  zxv_method1(ray, "applyMatrix4", zxv_method0(zxv_method0(world, "clone"), "invert"));
  int batch = u_is_object(range), multi = zxv_is_array(material);
  zx_value index = u_get(geo, "index"), draw = u_get(geo, "drawRange"),
           groups = u_get(geo, "groups");
  int indexed = u_is_object(index), count = (int)u_num(indexed ? index : pos, "count");
  double first = batch ? 0 : u_num(draw, "start"),
         last = batch ? count : first + u_num(draw, "count");
  int vertexBase = batch ? (int)u_num(range, "vertexStart") : 0,
      faceBase = batch ? (int)u_num(range, "start") : 0;
  zx_value tri = u_get(u_get(object_class(), "_numerics"), "Triangle");
  zx_value vertices[] = {vec3(0, 0, 0), vec3(0, 0, 0), vec3(0, 0, 0)},
           point = vec3(0, 0, 0), ids[3];
  int groupCount = multi ? (int)u_length(groups) : 1;
  for (int g = 0; g < groupCount; g++) {
    zx_value group = multi ? u_at(groups, g) : zxv_undefined();
    int slot = multi ? (int)u_num(group, "materialIndex") : 0;
    int side = (int)u_num(multi ? u_at(material, slot) : material, "side");
    double low = multi ? u_num(group, "start") : 0,
           high = multi ? low + u_num(group, "count") : count;
    int start = (int)fmin(count, fmax(low, first)),
        end = (int)fmin(count, fmin(high, last));
    for (int i = start; i + 2 < end; i += 3) {
      for (int j = 0; j < 3; j++) {
        ids[j] =
            indexed ? zxv_method1(index, "getX", zxv_number(i + j)) : zxv_number(i + j);
        if (instance < 0) {
          zxv_method2(obj, "getVertexPosition", ids[j], vertices[j]);
        } else {
          zxv_method2(vertices[j], "fromBufferAttribute", pos, ids[j]);
        }
      }
      zx_value a = vertices[0], b = vertices[1], c = vertices[2];
      if (u_is_null(zxv_invoke(u_get(ray, "intersectTriangle"), side == 1 ? c : a, b,
                               side == 1 ? a : c, zxv_boolean(side != 2), point))) {
        continue;
      }
      zx_value wp = zxv_method1(zxv_method0(point, "clone"), "applyMatrix4", world);
      double distance =
          u_value_number(zxv_method1(u_get(source, "origin"), "distanceTo", wp));
      if (distance < u_num(caster, "near") || distance > u_num(caster, "far")) {
        continue;
      }
      zx_value bary =
          zxv_invoke(u_get(tri, "getBarycoord"), point, a, b, c, vec3(0, 0, 0));
      zx_value normal = zxv_invoke(u_get(tri, "getNormal"), a, b, c, vec3(0, 0, 0));
      zx_value face =
          zxv_record("a", zxv_number(vertexBase + (int)u_value_number(ids[0])), "b",
                     zxv_number(vertexBase + (int)u_value_number(ids[1])), "c",
                     zxv_number(vertexBase + (int)u_value_number(ids[2])), "normal",
                     normal, "materialIndex", zxv_number(slot));
      zx_value hit = zxv_record("distance", zxv_number(distance), "point", wp, "object",
                                obj, "face", face, "faceIndex",
                                zxv_number((faceBase + i) / 3), "barycoord", bary);
      const char *attrs[] = {"uv", "uv1", "normal"};
      for (int k = 0; k < 3; k++) {
        zx_value attr = node_attr(geo, attrs[k]);
        if (!u_is_object(attr)) {
          continue;
        }
        zx_value dest = k == 2 ? vec3(0, 0, 0) : vec2(0, 0);
        zxv_invoke(u_get(tri, "getInterpolatedAttribute"), attr, ids[0], ids[1], ids[2],
                   bary, dest);
        if (k == 2 && dot3(coord(dest), field3(ray, "direction")) > 0) {
          zxv_method1(dest, "multiplyScalar", zxv_number(-1));
        }
        u_set(hit, attrs[k], dest);
      }
      if (instance >= 0) {
        u_number(hit, batch ? "batchId" : "instanceId", instance);
      }
      u_push(hits, hit);
    }
  }
}

static zx_value pick_mesh(zx_value obj, zx_value args) {
  zx_value geo = u_get(obj, "geometry"), world = u_get(obj, "matrixWorld");
  int batch = zxv_truth(u_get(obj, "isBatchedMesh"));
  if (!batch && !zxv_truth(u_get(obj, "isInstancedMesh"))) {
    pick_geometry(obj, args, geo, world, -1, zxv_undefined());
  } else {
    int count =
        batch ? (int)u_length(u_get(obj, "_matrices")) : (int)u_num(obj, "count");
    zx_value local = matrix(4, zxv_array()), range = zxv_undefined();
    for (int i = 0; i < count; i++) {
      if (batch) {
        if (!zxv_truth(u_at(u_get(obj, "_visible"), i))) {
          continue;
        }
        int id = u_int(u_get(obj, "_geometryIds"), i);
        geo = u_at(u_get(obj, "_geometries"), id);
        range = u_at(u_get(obj, "_ranges"), id);
      }
      zxv_method2(obj, "getMatrixAt", zxv_number(i), local);
      zxv_method1(local, "premultiply", world);
      pick_geometry(obj, args, geo, local, i, range);
    }
  }
  return zxv_undefined();
}

static zx_value pick_sprite(zx_value obj, zx_value args) {
  zx_value caster = u_at(args, 0), camera = u_get(caster, "camera"),
           ray = u_get(caster, "ray");
  if (!u_is_object(camera)) {
    zxv_throw(zxv_error(zxv_string("Sprite picking requires a camera")));
  }
  zx_value world = u_get(obj, "matrixWorld"), view = u_get(obj, "modelViewMatrix"),
           material = u_get(obj, "material"), center = u_get(obj, "center");
  zxv_method2(view, "multiplyMatrices", u_get(camera, "matrixWorldInverse"), world);
  XYZ origin = coord(zxv_method1(vec3(0, 0, 0), "setFromMatrixPosition", view));
  XYZ scale = coord(zxv_method1(vec3(0, 0, 0), "setFromMatrixScale", world));
  if (zxv_truth(u_get(camera, "isPerspectiveCamera")) &&
      zxv_equal(u_get(material, "sizeAttenuation"), zxv_boolean(0))) {
    scale = scale3(scale, -origin.z);
  }
  double angle = u_num(material, "rotation"), cs = cos(angle), sn = sin(angle);
  zx_value point = vec3(0, 0, 0), vertices[4], uv[4];
  for (int i = 0; i < 4; i++) {
    double u = i == 1 || i == 2, v = i >= 2, x = (u - u_num(center, "x")) * scale.x,
           y = (v - u_num(center, "y")) * scale.y;
    uv[i] = vec2(u, v);
    vertices[i] = zxv_method1(
        vec3(origin.x + (cs * x - sn * y), origin.y + (sn * x + cs * y), origin.z),
        "applyMatrix4", u_get(camera, "matrixWorld"));
  }
  for (int i = 1; i <= 2; i++) {
    if (u_is_null(zxv_invoke(u_get(ray, "intersectTriangle"), vertices[0], vertices[i],
                             vertices[i + 1], zxv_boolean(0), point))) {
      continue;
    }
    double distance =
        u_value_number(zxv_method1(u_get(ray, "origin"), "distanceTo", point));
    if (distance >= u_num(caster, "near") && distance <= u_num(caster, "far")) {
      zx_value tri = u_get(u_get(object_class(), "_numerics"), "Triangle");
      zx_value tex =
          zxv_invoke(u_get(tri, "getInterpolation"), point, vertices[0], vertices[1],
                     vertices[2], uv[0], uv[1], uv[2], vec2(0, 0));
      u_push(u_at(args, 1), zxv_record("distance", zxv_number(distance), "point", point,
                                       "uv", tex, "object", obj, "face", zxv_null()));
    }
    break;
  }
  return zxv_undefined();
}
#endif
