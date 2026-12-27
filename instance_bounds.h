#ifndef THREE_INSTANCE_BOUNDS_H
#define THREE_INSTANCE_BOUNDS_H

/* A batch owns the submitted attributes. Later edits to the source geometry
 * must not move either rendered instances or their cached bounds. */
static zx_value batch_snapshot(zx_value mesh, zx_value source) {
  zx_value geo = zxv_call0(u_get(u_get(mesh, "_api"), "BufferGeometry"));
  return zxv_method1(geo, "copy", source);
}

/* BatchedMesh measures only the referenced positions. A geometry with its
 * own precomputed bounds supplies those bounds instead. */
static zx_value batch_bounds(zx_value mesh, int id, int sphere) {
  zx_value geo = u_at(u_get(mesh, "_geometries"), id);
  const char *key = sphere ? "boundingSphere" : "boundingBox";
  zx_value bounds = u_get(geo, key);
  if (u_is_object(bounds)) {
    return bounds;
  }
  bounds = zxv_call0(u_get(u_get(mesh, "_api"), sphere ? "Sphere" : "Box3"));
  zx_value index = u_get(geo, "index"), pos = node_attr(geo, "position"),
           point = vec3(0, 0, 0), center = u_get(bounds, "center");
  int indexed = u_is_object(index);
  int count = (int)u_num(indexed ? index : pos, "count");
  double radius_sq = 0;
  if (sphere) {
    zxv_method1(batch_bounds(mesh, id, 0), "getCenter", center);
  }
  for (int i = 0; i < count; i++) {
    zx_value vertex =
        indexed ? zxv_method1(index, "getX", zxv_number(i)) : zxv_number(i);
    zxv_method2(point, "fromBufferAttribute", pos, vertex);
    if (sphere) {
      double d = u_value_number(zxv_method1(center, "distanceToSquared", point));
      if (d > radius_sq || isnan(d)) {
        radius_sq = d;
      }
    } else {
      zxv_method1(bounds, "expandByPoint", point);
    }
  }
  if (sphere) {
    u_number(bounds, "radius", sqrt(radius_sq));
  }
  u_set(geo, key, bounds);
  return bounds;
}

static zx_value batch_bounds_at(zx_value cap, zx_value args) {
  zx_value mesh = u_at(cap, 0), geos = u_get(mesh, "_geometries");
  int id = u_int(args, 0);
  if (id < 0 || id >= (int)u_length(geos) || !u_is_object(u_at(geos, id))) {
    return zxv_null();
  }
  return zxv_method1(u_at(args, 1), "copy", batch_bounds(mesh, id, u_int(cap, 1)));
}

static zx_value reset_mesh_bounds(zx_value mesh, int sphere) {
  const char *key = sphere ? "boundingSphere" : "boundingBox";
  zx_value bounds = u_get(mesh, key);
  if (!u_is_object(bounds)) {
    bounds = zxv_call0(u_get(u_get(mesh, "_api"), sphere ? "Sphere" : "Box3"));
    u_set(mesh, key, bounds);
  }
  return zxv_method0(bounds, "makeEmpty");
}

/* Hidden instances remain part of a batch. Deleted slots have no matrix. */
static zx_value instance_bounds(zx_value cap, zx_value args) {
  (void)args;
  zx_value mesh = u_at(cap, 0), geo = u_get(mesh, "geometry"),
           matrices = u_get(mesh, "_matrices");
  int sphere = u_int(cap, 1), batch = zxv_truth(u_get(mesh, "isBatchedMesh"));
  const char *key = sphere ? "boundingSphere" : "boundingBox";
  if (!batch && u_is_null(u_get(geo, key))) {
    zxv_call0(u_get(geo, sphere ? "computeBoundingSphere" : "computeBoundingBox"));
  }
  zx_value bounds = reset_mesh_bounds(mesh, sphere), local = matrix(4, zxv_array());
  zx_value piece = zxv_call0(u_get(u_get(mesh, "_api"), sphere ? "Sphere" : "Box3"));
  int count = batch ? (int)u_length(matrices) : (int)u_num(mesh, "count");
  for (int i = 0; i < count; i++) {
    if (batch && !u_is_object(u_at(matrices, i))) {
      continue;
    }
    zx_value source =
        batch ? batch_bounds(mesh, u_int(u_get(mesh, "_geometryIds"), i), sphere)
              : u_get(geo, key);
    zxv_method2(mesh, "getMatrixAt", zxv_number(i), local);
    zxv_method1(piece, "copy", source);
    zxv_method1(piece, "applyMatrix4", local);
    zxv_method1(bounds, "union", piece);
  }
  return zxv_undefined();
}

static zx_value copy_instances(zx_value dest, zx_value args) {
  zx_value src = u_at(args, 0);
  drawable_copy(dest, args);
  zxv_method1(u_get(dest, "instanceMatrix"), "copy", u_get(src, "instanceMatrix"));
  const char *fields[] = {"morphTexture", "instanceColor", "boundingBox",
                          "boundingSphere"};
  for (size_t i = 0; i < u_count(fields); i++) {
    zx_value value = u_get(src, fields[i]);
    if (u_is_object(value)) {
      u_set(dest, fields[i], zxv_method0(value, "clone"));
    }
  }
  u_set(dest, "count", u_get(src, "count"));
  return dest;
}
#endif
