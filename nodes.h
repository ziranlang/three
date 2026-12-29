#ifndef THREE_NODES_H
#define THREE_NODES_H
#include "views.h"
#include "precision.h"
#include "world.h"

enum {
  LINE_PATH,
  LINE_LOOP,
  LINE_PAIRS,
  DOTS,
  BILLBOARD,
  INSTANCES,
  BATCH,
  SKIN,
  SKELETON,
  AXES,
  GRID,
  POLAR,
  ARROW,
  BOX_BOUNDS,
  BOX_OBJECT,
  PLANE_GUIDE,
  CAMERA_GUIDE,
  BONES_GUIDE,
  DIR_GUIDE,
  HEMI_GUIDE,
  POINT_GUIDE,
  SPOT_GUIDE
};

static const char *node_name(int k) {
  const char *names[] = {"Line",
                         "LineLoop",
                         "LineSegments",
                         "Points",
                         "Sprite",
                         "InstancedMesh",
                         "BatchedMesh",
                         "SkinnedMesh",
                         "Skeleton",
                         "AxesHelper",
                         "GridHelper",
                         "PolarGridHelper",
                         "ArrowHelper",
                         "Box3Helper",
                         "BoxHelper",
                         "PlaneHelper",
                         "CameraHelper",
                         "SkeletonHelper",
                         "DirectionalLightHelper",
                         "HemisphereLightHelper",
                         "PointLightHelper",
                         "SpotLightHelper"};
  return names[k];
}

static void set_node_ops(zx_value o, const char **keys, int count,
                         zx_value (*fn)(zx_value, zx_value)) {
  for (int i = 0; i < count; i++) {
    u_set(o, keys[i], u_bind(fn, o, i, 0));
  }
}

static zx_value node_construct(zx_value cap, zx_value args);

static zx_value new_node(zx_value api, int kind, zx_value args) {
  return node_construct(zxv_list(api, zxv_number(kind)), args);
}

static zx_value node_attr(zx_value geo, const char *name) {
  return u_get(u_get(geo, "attributes"), name);
}

static void node_buffer(zx_value obj, const char *name, zx_value values, int size) {
  zx_value attr = zxv_call2(u_get(u_get(obj, "_api"), "Float32BufferAttribute"), values,
                            zxv_number(size));
  zxv_call2(u_get(u_get(obj, "geometry"), "setAttribute"), zxv_string(name), attr);
}

static XYZ read_point(zx_value pos, int i) {
  zx_value index = zxv_number(i);
  return xyz(u_value_number(zxv_call1(u_get(pos, "getX"), index)),
             u_value_number(zxv_call1(u_get(pos, "getY"), index)),
             u_value_number(zxv_call1(u_get(pos, "getZ"), index)));
}

static void append_point(zx_value a, XYZ p) {
  u_push(a, zxv_number(p.x));
  u_push(a, zxv_number(p.y));
  u_push(a, zxv_number(p.z));
}

static zx_value line_distance(zx_value obj, zx_value args) {
  (void)args;
  zx_value geo = u_get(obj, "geometry"), pos = node_attr(geo, "position"),
           distances = zxv_array();
  if (!u_is_null(u_get(geo, "index"))) {
    return obj;
  }
  double distance = 0;
  XYZ last = xyz(0, 0, 0);
  for (int i = 0; i < (int)u_num(pos, "count"); i++) {
    XYZ p = read_point(pos, i);
    if (i && (!zxv_truth(u_get(obj, "isLineSegments")) || i % 2)) {
      distance += len3(minus3(p, last));
    }
    u_push(distances, zxv_number(distance));
    last = p;
  }
  node_buffer(obj, "lineDistance", distances, 1);
  return obj;
}

static zx_value number_list(const double *values, int count);
#include "mesh_pick.h"
#include "drawable.h"
#include "instance_bounds.h"

static zx_value clone_node(zx_value obj, zx_value args) {
  int k = (int)u_num(obj, "_kind");
  zx_value copy = new_node(
      u_get(obj, "_api"), k,
      k == BILLBOARD ? zxv_list(u_get(obj, "material"))
                     : zxv_list(u_get(obj, "geometry"), u_get(obj, "material")));
  return zxv_method2(copy, "copy", obj, u_at(args, 0));
}

/* Each mesh and its renderer read the same packed storage. The color buffer
 * is allocated on first use, at full capacity even if count has been reduced. */
static zx_value instance_buffer(zx_value obj, int count, int width) {
  zx_value data = zxv_array();
  for (int i = 0; i < count; i++) {
    for (int j = 0; j < width; j++) {
      u_push(data, zxv_number(width == 3 || j % 5 == 0));
    }
  }
  return zxv_call2(u_get(u_get(obj, "_api"), "InstancedBufferAttribute"), data,
                   zxv_number(width));
}

static zx_value morph_weights(zx_value obj, int index, zx_value mesh, int write) {
  zx_value weights = u_get(mesh, "morphTargetInfluences"),
           tex = u_get(obj, "morphTexture");
  size_t stride = u_length(weights) + 1;
  if (write && !u_is_object(tex)) {
    zx_value api = u_get(obj, "_api"), data = zxv_array(), count = u_get(obj, "count");
    double rows = u_value_number(count);
    if (!isfinite(rows) || rows < 0 || rows > 2147483647.0 / stride) {
      zxv_throw(zxv_string("Invalid morph texture size"));
    }
    size_t total = (size_t)rows * stride;
    for (size_t j = 0; j < total; ++j) {
      u_push(data, zxv_number(0));
    }
    tex = zxv_invoke(u_get(api, "DataTexture"), data, zxv_number(stride), count,
                     u_get(api, "RedFormat"), u_get(api, "FloatType"));
    u_set(obj, "morphTexture", tex);
  }
  if (!u_is_object(tex)) {
    zxv_throw(zxv_string("No morph texture"));
  }
  zx_value data = u_get(u_get(tex, "image"), "data");
  size_t start = index * stride;
  if (start + stride > u_length(data)) {
    zxv_throw(zxv_string("Morph weights exceed texture capacity"));
  }
  double sum = 0;
  for (size_t j = 0; j < stride - 1; j++) {
    if (write) {
      double v = u_at_number(weights, j);
      sum += v;
      zxv_set(data, zxv_number(start + 1 + j), zxv_number(single_precision(v)));
    } else {
      zxv_set(weights, zxv_number(j), u_at(data, start + 1 + j));
    }
  }
  if (write) {
    int relative = zxv_truth(u_get(u_get(obj, "geometry"), "morphTargetsRelative"));
    zxv_set(data, zxv_number(start),
            zxv_number(relative ? 1 : single_precision(1 - sum)));
  }
  return zxv_undefined();
}

static zx_value instance_dispose(zx_value obj, zx_value args) {
  (void)args;
  zxv_method1(obj, "dispatchEvent", zxv_record("type", zxv_string("dispose")));
  zx_value texture = u_get(obj, "morphTexture");
  if (u_is_object(texture)) {
    zxv_method0(texture, "dispose");
    u_set(obj, "morphTexture", zxv_null());
  }
  return zxv_undefined();
}

enum {
  SET_MATRIX_AT,
  GET_MATRIX_AT,
  SET_COLOR_AT,
  GET_COLOR_AT,
  SET_MORPH_AT,
  GET_MORPH_AT
};

static zx_value instance_op(zx_value cap, zx_value args) {
  zx_value obj = u_at(cap, 0), value = u_at(args, 1),
           attr = u_get(obj, "instanceMatrix");
  int op = u_int(cap, 1), index = u_int(args, 0), count = (int)u_num(attr, "count");
  if (index < 0 || index >= count) {
    zxv_throw(zxv_string("Invalid mesh instance index"));
  }
  if (op >= SET_MORPH_AT) {
    return morph_weights(obj, index, value, op == SET_MORPH_AT);
  }
  if (op >= SET_COLOR_AT) {
    attr = u_get(obj, "instanceColor");
    if (!u_is_object(attr)) {
      if (op == GET_COLOR_AT) {
        zxv_throw(zxv_string("No instance colors"));
      }
      attr = instance_buffer(obj, count, 3);
      u_set(obj, "instanceColor", attr);
    }
  }
  zx_value data = u_get(attr, "array");
  int width = op >= SET_COLOR_AT ? 3 : 16;
  if (op == GET_COLOR_AT || op == GET_MATRIX_AT) {
    zxv_method2(value, "fromArray", data, zxv_number(index * width));
  } else {
    zx_value src =
        op == SET_MATRIX_AT ? u_get(value, "elements") : zxv_method0(value, "toArray");
    for (int j = 0; j < width; j++) {
      zxv_set(data, zxv_number(index * width + j),
              zxv_number(single_precision(u_at_number(src, j))));
    }
  }
  return zxv_undefined();
}

enum {
  ADD_GEOMETRY = GET_COLOR_AT + 1,
  ADD_INSTANCE,
  SET_VISIBLE_AT,
  GET_VISIBLE_AT,
  GET_GEOMETRY_ID,
  SET_GEOMETRY_ID,
  VALIDATE_INSTANCE,
  VALIDATE_GEOMETRY,
  GET_GEOMETRY_RANGE,
  SET_CUSTOM_SORT,
  DELETE_INSTANCE,
  DELETE_GEOMETRY,
  OPTIMIZE_BATCH,
  REPLACE_GEOMETRY
};

static void require_batch_id(zx_value obj, int index, int geometry) {
  zx_value list = u_get(obj, geometry ? "_geometries" : "_matrices");
  if (index < 0 || index >= (int)u_length(list) || !u_is_object(u_at(list, index))) {
    zxv_throw(zxv_string(geometry ? "Invalid batch geometry index"
                                  : "Invalid batch instance index"));
  }
}

/* Ids are reused in increasing order. Allocation order is separate so
 * compaction preserves draw ranges when a low numbered slot is reused. */
static size_t vacant_slot(zx_value list, size_t occupied) {
  if (occupied == u_length(list)) {
    return occupied;
  }
  size_t i = 0;
  while (i < u_length(list) && u_is_object(u_at(list, i))) {
    ++i;
  }
  return i;
}

static void remove_instance(zx_value obj, zx_value index) {
  zxv_set(u_get(obj, "_visible"), index, zxv_boolean(0));
  zxv_set(u_get(obj, "_matrices"), index, zxv_null());
  zxv_set(u_get(obj, "_geometryIds"), index, zxv_number(-1));
  zx_value colors = u_get(obj, "_colors");
  if (u_length(colors)) {
    zxv_set(colors, index, zxv_null());
  }
  u_number(obj, "instanceCount", u_num(obj, "instanceCount") - 1);
}

static void compact_batch(zx_value obj) {
  zx_value order = u_get(obj, "_order"), ranges = u_get(obj, "_ranges");
  int vertices = 0, indices = 0;
  for (size_t i = 0; i < u_length(order); i++) {
    zx_value range = zxv_get(ranges, u_at(order, i));
    int indexed = u_num(range, "indexStart") >= 0;
    u_number(range, "start", indexed ? indices : vertices);
    u_number(range, "vertexStart", vertices);
    vertices += (int)u_num(range, "reservedVertexCount");
    if (indexed) {
      u_number(range, "indexStart", indices);
      indices += (int)u_num(range, "reservedIndexCount");
    }
  }
  u_number(obj, "unusedVertexCount", u_num(obj, "_vertexCapacity") - vertices);
  u_number(obj, "unusedIndexCount", u_num(obj, "_indexCapacity") - indices);
}

static zx_value batch_geometry(zx_value obj, zx_value args) {
  zx_value geo = u_at(args, 0), geos = u_get(obj, "_geometries"),
           index = u_get(geo, "index"), pos = node_attr(geo, "position");
  int indexed = u_is_object(index);
  if (!u_is_object(pos) ||
      (u_length(geos) && indexed != zxv_truth(u_get(obj, "_indexed")))) {
    zxv_throw(zxv_string("Incompatible batch geometry"));
  }
  int vertices = (int)u_num(pos, "count"),
      indices = indexed ? (int)u_num(index, "count") : -1;
  int rv = u_length(args) > 1 && !u_is_undefined(u_at(args, 1)) ? u_int(args, 1) : -1;
  int ri = indexed && u_length(args) > 2 && !u_is_undefined(u_at(args, 2))
               ? u_int(args, 2)
               : -1;
  if (rv == -1) {
    rv = vertices;
  }
  if (ri == -1) {
    ri = indices;
  }
  if (rv < vertices || ri < indices || rv > u_num(obj, "unusedVertexCount") ||
      ri > u_num(obj, "unusedIndexCount")) {
    zxv_throw(zxv_string("BatchedMesh geometry exceeds storage"));
  }
  int start = (int)(u_num(obj, "_vertexCapacity") - u_num(obj, "unusedVertexCount"));
  int offset =
      indexed ? (int)(u_num(obj, "_indexCapacity") - u_num(obj, "unusedIndexCount"))
              : -1;
  zx_value range = zxv_record(
      "vertexStart", zxv_number(start), "vertexCount", zxv_number(vertices),
      "reservedVertexCount", zxv_number(rv), "indexStart", zxv_number(offset),
      "indexCount", zxv_number(indices), "reservedIndexCount", zxv_number(ri), "start",
      zxv_number(indexed ? offset : start), "count",
      zxv_number(indexed ? indices : vertices));
  u_number(obj, "unusedVertexCount", u_num(obj, "unusedVertexCount") - rv);
  if (indexed) {
    u_number(obj, "unusedIndexCount", u_num(obj, "unusedIndexCount") - ri);
  }
  u_set(obj, "_indexed", zxv_boolean(indexed));
  zx_value id = zxv_number(vacant_slot(geos, u_length(u_get(obj, "_order"))));
  zxv_set(u_get(obj, "_ranges"), id, range);
  zxv_set(geos, id, batch_snapshot(obj, geo));
  u_push(u_get(obj, "_order"), id);
  return id;
}

static zx_value resize_batch(zx_value cap, zx_value args) {
  zx_value obj = u_at(cap, 0);
  int n = u_int(args, 0);
  if (!u_int(cap, 1)) {
    zx_value matrices = u_get(obj, "_matrices");
    size_t used = u_length(matrices);
    while (used && !u_is_object(u_at(matrices, used - 1))) {
      --used;
    }
    if (n < (int)used) {
      zxv_throw(zxv_string("Instance id outside new capacity"));
    }
    const char *fields[] = {"_matrices", "_colors", "_visible", "_geometryIds"};
    for (size_t i = 0; i < u_count(fields); i++) {
      zx_value list = u_get(obj, fields[i]);
      if (u_length(list) > used) {
        zxv_method2(list, "splice", zxv_number(used),
                    zxv_number(u_length(list) - used));
      }
    }
    u_number(obj, "maxInstanceCount", n);
  } else {
    int m = u_int(args, 1);
    zx_value ranges = u_get(obj, "_ranges");
    for (size_t i = 0; i < u_length(ranges); i++) {
      zx_value r = u_at(ranges, i);
      if (u_is_object(r) &&
          (u_num(r, "vertexStart") + u_num(r, "reservedVertexCount") > n ||
           (u_num(r, "indexStart") >= 0 &&
            u_num(r, "indexStart") + u_num(r, "reservedIndexCount") > m))) {
        zxv_throw(zxv_string("Reserved geometry outside new capacity"));
      }
    }
    zx_value old = u_get(obj, "geometry");
    zxv_method0(old, "dispose");
    if (u_length(ranges)) {
      u_set(obj, "geometry", batch_snapshot(obj, old));
    }
    u_number(obj, "unusedVertexCount",
             u_num(obj, "unusedVertexCount") + n - u_num(obj, "_vertexCapacity"));
    u_number(obj, "unusedIndexCount",
             u_num(obj, "unusedIndexCount") + m - u_num(obj, "_indexCapacity"));
    u_number(obj, "_vertexCapacity", n);
    u_number(obj, "_indexCapacity", m);
  }
  return zxv_undefined();
}

/* Work in object space for the threshold, then clip the closest point on
 * the ray in world units. Lines report the segment point, points the ray point. */
static zx_value cast_primitives(zx_value cap, zx_value args) {
  zx_value obj = u_at(cap, 0), caster = u_at(args, 0), hits = u_at(args, 1),
           world = u_get(obj, "matrixWorld"), geo = u_get(obj, "geometry"),
           pos = node_attr(geo, "position"), index = u_get(geo, "index"),
           range = u_get(geo, "drawRange");
  int kind = u_int(cap, 1), dots = kind == DOTS, indexed = u_is_object(index);
  if (!u_is_object(pos)) {
    return zxv_undefined();
  }
  double offset = u_num(range, "start"), count = u_num(indexed ? index : pos, "count");
  int start = (int)fmin(count, fmax(0, offset)),
      end = (int)fmax(0, fmin(count, offset + u_num(range, "count")));
  if (start >= end) {
    return zxv_undefined();
  }
  zx_value scale = u_get(obj, "scale"),
           params = u_get(u_get(caster, "params"), dots ? "Points" : "Line");
  double threshold = u_num(params, "threshold") /
                     ((u_num(scale, "x") + u_num(scale, "y") + u_num(scale, "z")) / 3);
  zx_value ray = zxv_method0(u_get(caster, "ray"), "clone"),
           origin = u_get(u_get(caster, "ray"), "origin");
  zxv_method1(ray, "applyMatrix4", zxv_method0(zxv_method0(world, "clone"), "invert"));
  zx_value a = vec3(0, 0, 0), b = vec3(0, 0, 0), onRay = vec3(0, 0, 0),
           onLine = vec3(0, 0, 0);
  int limit = dots || kind == LINE_LOOP ? end : end - 1;
  for (int i = start; i < limit; i += kind == LINE_PAIRS ? 2 : 1) {
    zx_value id = indexed ? zxv_method1(index, "getX", zxv_number(i)) : zxv_number(i);
    zxv_method2(a, "fromBufferAttribute", pos, id);
    double sq;
    if (dots) {
      sq = u_value_number(zxv_method1(ray, "distanceSqToPoint", a));
      if (!(sq < threshold * threshold)) {
        continue;
      }
      zxv_method2(ray, "closestPointToPoint", a, onRay);
    } else {
      zx_value next = zxv_number(i + 1 == end ? start : i + 1);
      zxv_method2(b, "fromBufferAttribute", pos,
                  indexed ? zxv_method1(index, "getX", next) : next);
      sq = u_value_number(
          zxv_call(u_get(ray, "distanceSqToSegment"), zxv_list(a, b, onRay, onLine)));
      if (sq > threshold * threshold) {
        continue;
      }
    }
    zxv_method1(onRay, "applyMatrix4", world);
    double d = u_value_number(zxv_method1(origin, "distanceTo", onRay));
    if (d < u_num(caster, "near") || d > u_num(caster, "far")) {
      continue;
    }
    zx_value point = zxv_method0(dots ? onRay : onLine, "clone");
    if (!dots) {
      zxv_method1(point, "applyMatrix4", world);
    }
    zx_value hit =
        zxv_record("distance", zxv_number(d), "point", point, "index",
                   dots ? id : zxv_number(i), "face", zxv_null(), "faceIndex",
                   zxv_null(), "barycoord", zxv_null(), "object", obj);
    if (dots) {
      u_number(hit, "distanceToRay", sqrt(sq));
    }
    u_push(hits, hit);
  }
  return zxv_undefined();
}

static zx_value copy_skin(zx_value dest, zx_value args) {
  zx_value src = u_at(args, 0);
  drawable_copy(dest, args);
  u_set(dest, "bindMode", u_get(src, "bindMode"));
  u_set(dest, "skeleton", u_get(src, "skeleton"));
  const char *matrices[] = {"bindMatrix", "bindMatrixInverse"};
  for (size_t i = 0; i < u_count(matrices); i++) {
    zxv_method1(u_get(dest, matrices[i]), "copy", u_get(src, matrices[i]));
  }
  const char *bounds[] = {"boundingBox", "boundingSphere"};
  for (size_t i = 0; i < u_count(bounds); i++) {
    zx_value v = u_get(src, bounds[i]);
    if (u_is_object(v)) {
      u_set(dest, bounds[i], zxv_method0(v, "clone"));
    }
  }
  return dest;
}

static zx_value copy_batch(zx_value dest, zx_value args) {
  zx_value src = u_at(args, 0);
  copy_transform(dest, src, zxv_boolean(0));
  const char *props[] = {"material",         "perObjectFrustumCulled",
                         "sortObjects",      "maxInstanceCount",
                         "instanceCount",    "_vertexCapacity",
                         "_indexCapacity",   "unusedVertexCount",
                         "unusedIndexCount", "_indexed"};
  for (size_t i = 0; i < u_count(props); i++) {
    u_set(dest, props[i], u_get(src, props[i]));
  }
  const char *bounds[] = {"boundingBox", "boundingSphere"};
  for (size_t i = 0; i < u_count(bounds); i++) {
    zx_value v = u_get(src, bounds[i]);
    u_set(dest, bounds[i], u_is_object(v) ? zxv_method0(v, "clone") : zxv_null());
  }
  u_set(dest, "geometry", batch_snapshot(dest, u_get(src, "geometry")));
  const char *lists[] = {"_matrices", "_colors", "_visible",   "_geometryIds",
                         "_order",    "_ranges", "_geometries"};
  for (size_t i = 0; i < u_count(lists); i++) {
    zx_value list = u_get(src, lists[i]), out = zxv_array();
    for (size_t j = 0; j < u_length(list); j++) {
      zx_value v = u_at(list, j);
      if (u_is_object(v)) {
        if (!strcmp(lists[i], "_ranges")) {
          v = zxv_method1(src, "getGeometryRangeAt", zxv_number(j));
        } else if (!strcmp(lists[i], "_geometries")) {
          v = batch_snapshot(dest, v);
        } else {
          v = zxv_method0(v, "clone");
        }
      }
      u_push(out, v);
    }
    u_set(dest, lists[i], out);
  }
  u_set(dest, "_drawOrder", zxv_null());
  u_set(dest, "_parts", zxv_array());
  return dest;
}

static zx_value dispose_batch(zx_value obj, zx_value args) {
  (void)args;
  zxv_method0(u_get(obj, "geometry"), "dispose");
  zx_value geos = u_get(obj, "_geometries");
  for (size_t i = 0; i < u_length(geos); i++) {
    if (u_is_object(u_at(geos, i))) {
      zxv_method0(u_at(geos, i), "dispose");
    }
  }
  u_set(obj, "_parts", zxv_array());
  return zxv_undefined();
}

static zx_value batch_op(zx_value cap, zx_value args) {
  zx_value obj = u_at(cap, 0), index = u_at(args, 0), value = u_at(args, 1),
           matrices = u_get(obj, "_matrices"), colors = u_get(obj, "_colors"),
           active = u_get(obj, "_visible"), ids = u_get(obj, "_geometryIds");
  int op = u_int(cap, 1);
  if (op == ADD_GEOMETRY || op == ADD_INSTANCE || op == SET_VISIBLE_AT ||
      op == SET_GEOMETRY_ID || op == DELETE_GEOMETRY || op == DELETE_INSTANCE ||
      op == REPLACE_GEOMETRY || op == SET_MATRIX_AT) {
    u_set(obj, "_drawOrder", zxv_null());
  }
  if (op == ADD_GEOMETRY) {
    return batch_geometry(obj, args);
  }
  if (op == SET_CUSTOM_SORT) {
    u_set(obj, "customSort", index);
    return obj;
  }
  if (op == OPTIMIZE_BATCH) {
    compact_batch(obj);
    return obj;
  }
  int i = u_int(args, 0);
  if (op == DELETE_GEOMETRY) {
    zx_value geos = u_get(obj, "_geometries"), order = u_get(obj, "_order");
    if (i < 0 || i >= (int)u_length(geos) || !u_is_object(u_at(geos, i))) {
      return obj;
    }
    for (size_t j = 0; j < u_length(ids); j++) {
      if (u_int(ids, j) == i) {
        remove_instance(obj, zxv_number(j));
      }
    }
    for (size_t j = 0; j < u_length(order); j++) {
      if (u_int(order, j) == i) {
        zxv_method2(order, "splice", zxv_number(j), zxv_number(1));
        break;
      }
    }
    zxv_set(geos, index, zxv_null());
    zxv_set(u_get(obj, "_ranges"), index, zxv_null());
    u_set(obj, "_parts", zxv_array());
    return obj;
  }
  require_batch_id(obj, i,
                   op == ADD_INSTANCE || op == VALIDATE_GEOMETRY ||
                       op == GET_GEOMETRY_RANGE || op == REPLACE_GEOMETRY);
  if (op == DELETE_INSTANCE) {
    remove_instance(obj, index);
    return obj;
  }
  if (op == REPLACE_GEOMETRY) {
    zx_value range = u_at(u_get(obj, "_ranges"), i), pos = node_attr(value, "position"),
             indices = u_get(value, "index");
    int indexed = u_is_object(indices);
    if (!u_is_object(pos) || indexed != zxv_truth(u_get(obj, "_indexed")) ||
        u_num(pos, "count") > u_num(range, "reservedVertexCount") ||
        (indexed && u_num(indices, "count") > u_num(range, "reservedIndexCount"))) {
      zxv_throw(
          zxv_string("Incompatible batch geometry or insufficient reserved space"));
    }
    u_set(range, "vertexCount", u_get(pos, "count"));
    if (indexed) {
      u_set(range, "indexCount", u_get(indices, "count"));
    }
    u_set(range, "count", u_get(indexed ? indices : pos, "count"));
    zxv_set(u_get(obj, "_geometries"), index, batch_snapshot(obj, value));
    u_set(obj, "_parts", zxv_array());
    return index;
  }
  if (op == VALIDATE_GEOMETRY || op == VALIDATE_INSTANCE) {
    return zxv_undefined();
  }
  if (op == GET_GEOMETRY_RANGE) {
    zx_value range = u_at(u_get(obj, "_ranges"), i), keys = zxv_keys(range);
    if (u_is_undefined(value)) {
      value = zxv_object();
    }
    for (size_t j = 0; j < u_length(keys); j++) {
      zx_value key = u_at(keys, j);
      zxv_set(value, key, zxv_get(range, key));
    }
    return value;
  }
  if (op == ADD_INSTANCE) {
    if (u_num(obj, "instanceCount") >= u_num(obj, "maxInstanceCount")) {
      zxv_throw(zxv_string("Batch instance capacity exceeded"));
    }
    zx_value id =
        zxv_number(vacant_slot(matrices, (size_t)u_num(obj, "instanceCount")));
    zxv_set(matrices, id, matrix(4, zxv_array()));
    zxv_set(active, id, zxv_boolean(1));
    zxv_set(ids, id, index);
    u_number(obj, "instanceCount", u_num(obj, "instanceCount") + 1);
    return id;
  }
  if (op == SET_VISIBLE_AT) {
    zxv_set(active, index, value);
  }
  if (op == GET_VISIBLE_AT) {
    return u_at(active, i);
  }
  if (op == GET_GEOMETRY_ID) {
    return u_at(ids, i);
  }
  if (op == SET_GEOMETRY_ID) {
    require_batch_id(obj, u_int(args, 1), 1);
    zxv_set(ids, index, value);
  }
  if (op <= GET_COLOR_AT) {
    switch (op) {
    case SET_MATRIX_AT: {
      zx_value elements = u_get(u_at(matrices, i), "elements"),
               src = u_get(value, "elements");
      for (int j = 0; j < 16; j++) {
        zxv_set(elements, zxv_number(j),
                zxv_number(single_precision(u_at_number(src, j))));
      }
      break;
    }
    case GET_MATRIX_AT:
      return zxv_method1(value, "copy", u_at(matrices, i));
    case SET_COLOR_AT: {
      zx_value color = zxv_method0(value, "clone");
      const char *keys[] = {"r", "g", "b"};
      for (int j = 0; j < 3; j++) {
        u_number(color, keys[j], single_precision(u_num(color, keys[j])));
      }
      zxv_set(colors, index, color);
      break;
    }
    case GET_COLOR_AT:
      if (!u_length(colors)) {
        zxv_throw(zxv_string("No batch colors"));
      }
      if (u_is_object(u_at(colors, i))) {
        zxv_method1(value, "copy", u_at(colors, i));
      } else {
        zxv_method1(value, "set", zxv_number(0xffffff));
      }
      return value;
    }
  }
  return obj;
}

static zx_value normalize_weights(zx_value obj, zx_value args) {
  (void)args;
  zx_value attr = node_attr(u_get(obj, "geometry"), "skinWeight");
  const char *keys[] = {"getX", "getY", "getZ", "getW"};
  for (int i = 0; i < (int)u_num(attr, "count"); i++) {
    double w[4], length = 0;
    for (int j = 0; j < 4; j++) {
      w[j] = u_value_number(zxv_call1(u_get(attr, keys[j]), zxv_number(i)));
      length += fabs(w[j]);
    }
    for (int j = 0; j < 4; j++) {
      w[j] = length ? w[j] / length : j == 0;
    }
    zxv_invoke(u_get(attr, "setXYZW"), zxv_number(i), zxv_number(w[0]),
               zxv_number(w[1]), zxv_number(w[2]), zxv_number(w[3]));
  }
  return zxv_undefined();
}

static void bone_world(zx_value bone) {
  if (!u_is_object(u_get(bone, "matrixWorld"))) {
    u_set(bone, "matrixWorld", matrix(4, zxv_array()));
  }
  if (!u_is_object(u_get(bone, "matrixWorldInverse"))) {
    u_set(bone, "matrixWorldInverse", matrix(4, zxv_array()));
  }
  double world[16];
  world_matrix(bone, world);
  fill4(u_get(bone, "matrixWorld"), world);
  inverse4(u_get(bone, "matrixWorldInverse"), u_get(bone, "matrixWorld"));
}

static zx_value skeleton_init(zx_value obj, zx_value args) {
  (void)args;
  zx_value inv = u_get(obj, "boneInverses"), storage = zxv_array();
  size_t count = u_length(u_get(obj, "bones"));
  for (size_t i = 0; i < count * 16; i++) {
    u_push(storage, zxv_number(0));
  }
  u_set(obj, "boneMatrices", storage);
  if (!u_length(inv)) {
    zxv_method0(obj, "calculateInverses");
  } else if (u_length(inv) != count) {
    inv = zxv_array();
    for (size_t i = 0; i < count; i++) {
      u_push(inv, matrix(4, zxv_array()));
    }
    u_set(obj, "boneInverses", inv);
  }
  return zxv_undefined();
}

static zx_value skeleton_read(zx_value obj, zx_value args) {
  zx_value data = u_at(args, 0), lookup = u_at(args, 1), ids = u_get(data, "bones"),
           inverse = u_get(data, "boneInverses");
  u_set(obj, "uuid", u_get(data, "uuid"));
  for (size_t i = 0; i < u_length(ids); i++) {
    zx_value bone = zxv_get(lookup, u_at(ids, i));
    if (!u_is_object(bone)) {
      bone = make_scene_item(zxv_number(BONE_NODE), zxv_array());
    }
    u_push(u_get(obj, "bones"), bone);
    u_push(u_get(obj, "boneInverses"),
           zxv_method1(matrix(4, zxv_array()), "fromArray", u_at(inverse, i)));
  }
  skeleton_init(obj, args);
  return obj;
}

static zx_value skeleton_json(zx_value obj, zx_value args) {
  (void)args;
  zx_value metadata =
      zxv_record("version", zxv_number(4.7), "type", zxv_string("Skeleton"),
                 "generator", zxv_string("Skeleton.toJSON"));
  zx_value names = zxv_array(), matrices = zxv_array(), bones = u_get(obj, "bones");
  for (size_t i = 0; i < u_length(bones); i++) {
    u_push(names, u_get(u_at(bones, i), "uuid"));
    u_push(matrices, zxv_method0(u_at(u_get(obj, "boneInverses"), i), "toArray"));
  }
  return zxv_record("metadata", metadata, "bones", names, "boneInverses", matrices,
                    "uuid", u_get(obj, "uuid"));
}

static zx_value skeleton_texture(zx_value obj, zx_value args) {
  (void)args;
  zx_value api = u_get(obj, "_api"),
           data = zxv_method0(u_get(obj, "boneMatrices"), "slice");
  /* Four RGBA texels per bone, square rows aligned to a whole matrix. */
  size_t side = 4;
  while (side * side < 4 * u_length(u_get(obj, "bones"))) {
    side += 4;
  }
  while (u_length(data) < 4 * side * side) {
    u_push(data, zxv_number(0));
  }
  zx_value tex =
      zxv_invoke(u_get(api, "DataTexture"), data, zxv_number(side), zxv_number(side),
                 u_get(api, "RGBAFormat"), u_get(api, "FloatType"));
  u_set(tex, "needsUpdate", zxv_boolean(1));
  u_set(obj, "boneMatrices", data);
  u_set(obj, "boneTexture", tex);
  return obj;
}

static zx_value skeleton_dispose(zx_value obj, zx_value args) {
  (void)args;
  zx_value tex = u_get(obj, "boneTexture");
  if (u_is_object(tex)) {
    zxv_method0(tex, "dispose");
    u_set(obj, "boneTexture", zxv_null());
  }
  return zxv_undefined();
}

static zx_value skeleton_op(zx_value cap, zx_value args) {
  zx_value obj = u_at(cap, 0), bones = u_get(obj, "bones"),
           inv = u_get(obj, "boneInverses"), storage = u_get(obj, "boneMatrices");
  int op = u_int(cap, 1);
  if (op == 3) {
    return new_node(u_get(obj, "_api"), SKELETON, zxv_list(bones, inv));
  }
  if (op == 1) {
    zxv_method2(inv, "splice", zxv_number(0), zxv_number(u_length(inv)));
  }
  for (size_t i = 0; i < u_length(bones); i++) {
    zx_value bone = u_at(bones, i);
    if (op == 0) {
      if (zxv_equal(u_get(bone, "name"), u_at(args, 0))) {
        return bone;
      }
      continue;
    }
    zx_value world;
    if (u_is_object(bone)) {
      bone_world(bone);
      world = u_get(bone, "matrixWorld");
    } else {
      world = matrix(4, zxv_array());
    }
    if (op == 1) {
      zx_value m = matrix(4, zxv_array());
      inverse4(m, world);
      zxv_set(inv, zxv_number(i), m);
    } else {
      zx_value elements = zxv_array();
      matrix_product(elements, u_get(world, "elements"),
                     u_get(u_at(inv, i), "elements"), 4);
      for (int j = 0; j < 16; j++) {
        zxv_set(storage, zxv_number(i * 16 + j),
                zxv_number(single_precision(u_at_number(elements, j))));
      }
    }
  }
  if (op == 2 && u_is_object(u_get(obj, "boneTexture"))) {
    u_set(u_get(obj, "boneTexture"), "needsUpdate", zxv_boolean(1));
  }
  return zxv_undefined();
}

static zx_value bind_skin(zx_value mesh, zx_value args) {
  zx_value skeleton = u_at(args, 0), bind = u_get(mesh, "bindMatrix"),
           supplied = u_at(args, 1);
  if (u_is_undefined(supplied)) {
    double world[16];
    world_matrix(mesh, world);
    fill4(bind, world);
    fill4(u_get(mesh, "matrixWorld"), world);
    zxv_call0(u_get(skeleton, "calculateInverses"));
  } else {
    zxv_call1(u_get(bind, "copy"), supplied);
  }
  inverse4(u_get(mesh, "bindMatrixInverse"), bind);
  u_set(mesh, "skeleton", skeleton);
  return zxv_undefined();
}

/* Restore every world matrix before deriving local transforms. A skeleton's
 * bone list need not place a parent before its children. */
static zx_value skeleton_pose(zx_value obj, zx_value args) {
  (void)args;
  zx_value bones = u_get(obj, "bones"), inv = u_get(obj, "boneInverses");
  for (size_t i = 0; i < u_length(bones); i++) {
    zx_value bone = u_at(bones, i);
    if (u_is_object(bone)) {
      if (!u_is_object(u_get(bone, "matrixWorldInverse"))) {
        bone_world(bone);
      }
      inverse4(u_get(bone, "matrixWorld"), u_at(inv, i));
      zxv_method1(u_get(bone, "matrixWorldInverse"), "copy", u_at(inv, i));
    }
  }
  for (size_t i = 0; i < u_length(bones); i++) {
    zx_value bone = u_at(bones, i);
    if (!u_is_object(bone)) {
      continue;
    }
    double m[16];
    read_matrix4(u_get(u_get(bone, "matrixWorld"), "elements"), 0, m);
    zx_value parent = u_get(bone, "parent");
    if (u_is_object(parent) && zxv_truth(u_get(parent, "isBone"))) {
      double parent_inverse[16];
      if (!u_is_object(u_get(parent, "matrixWorldInverse"))) {
        bone_world(parent);
      }
      read_matrix4(u_get(u_get(parent, "matrixWorldInverse"), "elements"), 0,
                   parent_inverse);
      world_multiply(m, parent_inverse, m);
    }
    world_decompose(bone, m);
  }
  return zxv_undefined();
}

static zx_value skin_pose(zx_value mesh, zx_value args) {
  (void)args;
  return zxv_method0(u_get(mesh, "skeleton"), "pose");
}

static zx_value skin_world(zx_value mesh, zx_value args) {
  update_object_world(mesh, 1, zxv_truth(u_at(args, 0)), 0, 1);
  if (u_is(u_get(mesh, "bindMode"), "attached")) {
    inverse4(u_get(mesh, "bindMatrixInverse"), u_get(mesh, "matrixWorld"));
  } else if (u_is(u_get(mesh, "bindMode"), "detached")) {
    inverse4(u_get(mesh, "bindMatrixInverse"), u_get(mesh, "bindMatrix"));
  } else {
    zxv_throw(zxv_string("Unknown SkinnedMesh bindMode"));
  }
  return zxv_undefined();
}

/* Sample joint matrices before Float32 palette packing so CPU vertex queries
 * retain the precision of the scene matrices, including under nonuniform scale. */
static zx_value bone_transform(zx_value mesh, zx_value args) {
  zx_value index = u_at(args, 0), target = u_at(args, 1), geo = u_get(mesh, "geometry");
  zx_value skeleton = u_get(mesh, "skeleton"), weights = node_attr(geo, "skinWeight"),
           joints = node_attr(geo, "skinIndex");
  const char *get[] = {"getX", "getY", "getZ", "getW"};
  double m[16], inv[16];
  read_matrix4(u_get(u_get(mesh, "bindMatrix"), "elements"), 0, m);
  XYZ point = world_point(m, coord(target)), sum = xyz(0, 0, 0);
  for (int i = 0; i < 4; ++i) {
    double w = u_value_number(zxv_call1(u_get(weights, get[i]), index));
    if (w != 0) {
      int joint = (int)u_value_number(zxv_call1(u_get(joints, get[i]), index));
      zx_value bone = u_at(u_get(skeleton, "bones"), joint);
      if (!u_is_object(bone)) {
        zxv_throw(zxv_string("Invalid skin joint index"));
      }
      if (!u_is_object(u_get(bone, "matrixWorld"))) {
        bone_world(bone);
      }
      read_matrix4(u_get(u_get(bone, "matrixWorld"), "elements"), 0, m);
      read_matrix4(u_get(u_at(u_get(skeleton, "boneInverses"), joint), "elements"), 0,
                   inv);
      world_multiply(m, m, inv);
      sum = plus3(sum, scale3(world_point(m, point), w));
    }
  }
  read_matrix4(u_get(u_get(mesh, "bindMatrixInverse"), "elements"), 0, inv);
  return put3(target, world_point(inv, sum));
}

static zx_value skin_vertex(zx_value mesh, zx_value args) {
  vertex_position(mesh, args);
  return bone_transform(mesh, args);
}

static zx_value skin_bounds(zx_value cap, zx_value args) {
  (void)args;
  zx_value mesh = u_at(cap, 0), point = vec3(0, 0, 0);
  zx_value bounds = reset_mesh_bounds(mesh, u_int(cap, 1));
  zx_value pos = node_attr(u_get(mesh, "geometry"), "position");
  for (int i = 0; i < (int)u_num(pos, "count"); i++) {
    zxv_method2(mesh, "getVertexPosition", zxv_number(i), point);
    zxv_method1(bounds, "expandByPoint", point);
  }
  return zxv_undefined();
}

/* Convert world-space joint offsets to mesh-local matrices once per pose.
 * An attached skeleton follows the mesh, a detached one keeps its bind frame. */
static zx_value skin_palette(zx_value mesh, zx_value args) {
  zx_value skeleton = u_get(mesh, "skeleton"), bind = u_get(mesh, "bindMatrix"),
           inverse = u_get(mesh, "bindMatrixInverse"), out = zxv_array();
  if (!u_is_object(skeleton)) {
    zxv_throw(zxv_string("SkinnedMesh needs a bound skeleton"));
  }
  if (u_is_undefined(u_get(u_get(mesh, "material"), "tag"))) {
    zxv_throw(zxv_string("SkinnedMesh needs a drawable mesh material"));
  }
  double from_bind[16], to_bind[16];
  read_matrix4(u_get(bind, "elements"), 0, to_bind);
  skin_world(mesh, args);
  read_matrix4(u_get(inverse, "elements"), 0, from_bind);
  zxv_call0(u_get(skeleton, "update"));
  zx_value matrices = u_get(skeleton, "boneMatrices");
  for (size_t i = 0; i < u_length(u_get(skeleton, "bones")) * 16; i += 16) {
    double pose[16];
    read_matrix4(matrices, i, pose);
    world_multiply(pose, pose, to_bind);
    world_multiply(pose, from_bind, pose);
    for (int j = 0; j < 16; j++) {
      u_push(out, zxv_number(pose[j]));
    }
  }
  return out;
}

static double node_number(zx_value args, int i, double initial) {
  return u_value_number(three_option(u_at(args, i), initial));
}

static void line_pair(zx_value out, XYZ a, XYZ b) {
  append_point(out, a);
  append_point(out, b);
}

static zx_value arrow_op(zx_value cap, zx_value args) {
  zx_value obj = u_at(cap, 0), arg = u_at(args, 0), shaft = u_get(obj, "line"),
           cone = u_get(obj, "cone");
  int op = u_int(cap, 1);
  if (op == 0) {
    double length = u_value_number(arg), head = node_number(args, 1, length * .2),
           width = node_number(args, 2, head * .2);
    put3(u_get(shaft, "scale"), xyz(1, fmax(.0001, length - head), 1));
    put3(u_get(cone, "scale"), xyz(width, head, width));
    u_number(u_get(cone, "position"), "y", length);
    zxv_method0(shaft, "updateMatrix");
    zxv_method0(cone, "updateMatrix");
  }
  if (op == 1) {
    XYZ dir = coord(arg);
    zx_value q = u_get(obj, "quaternion");
    if (dir.y > .99999 || dir.y < -.99999) {
      zxv_call(u_get(q, "set"), zxv_list(zxv_number(dir.y < 0), zxv_number(0),
                                         zxv_number(0), zxv_number(dir.y > 0)));
    } else {
      XYZ axis = unit3(xyz(dir.z, 0, -dir.x));
      zxv_method2(q, "setFromAxisAngle", vec3(axis.x, 0, axis.z),
                  zxv_number(acos(dir.y)));
    }
  }
  if (op == 2) {
    zxv_call1(u_get(u_get(u_get(shaft, "material"), "color"), "set"), arg);
    zxv_call1(u_get(u_get(u_get(cone, "material"), "color"), "set"), arg);
  }
  if (op == 3) {
    copy_transform(obj, arg, zxv_boolean(0));
    zxv_method1(shaft, "copy", u_get(arg, "line"));
    zxv_method1(cone, "copy", u_get(arg, "cone"));
    return obj;
  }
  return zxv_undefined();
}

static void create_grid(zx_value obj, zx_value args, int kind) {
  double size = node_number(args, 0, kind == AXES ? 1 : 10);
  int sections = (int)node_number(args, 1, kind == GRID ? 10 : 16);
  zx_value out = zxv_array(), colors = zxv_array();
  XYZ zero = xyz(0, 0, 0);
  if (kind == AXES) {
    line_pair(out, zero, xyz(size, 0, 0));
    line_pair(out, zero, xyz(0, size, 0));
    line_pair(out, zero, xyz(0, 0, size));
    line_pair(colors, xyz(1, 0, 0), xyz(1, .6, 0));
    line_pair(colors, xyz(0, 1, 0), xyz(.6, 1, 0));
    line_pair(colors, xyz(0, 0, 1), xyz(0, .6, 1));
  } else {
    int rings = (int)node_number(args, 2, 8), div = (int)node_number(args, 3, 64);
    int first = kind == GRID ? 2 : 4;
    XYZ palette[2];
    for (int i = 0; i < 2; i++) {
      zx_value color =
          zxv_call1(u_get(u_get(obj, "_api"), "Color"),
                    three_option(u_at(args, first + i), i ? 0x888888 : 0x444444));
      palette[i] = xyz(u_num(color, "r"), u_num(color, "g"), u_num(color, "b"));
    }
    if (kind == GRID) {
      double h = size / 2;
      for (int i = 0; i <= sections; i++) {
        double x = -h + i * size / sections;
        line_pair(out, xyz(-h, 0, x), xyz(h, 0, x));
        line_pair(out, xyz(x, 0, -h), xyz(x, 0, h));
        for (int j = 0; j < 4; j++) {
          append_point(colors, palette[2 * i == sections ? 0 : 1]);
        }
      }
    } else {
      for (int i = 0; i < sections; i++) {
        double v = 6.283185307179586 * i / sections;
        line_pair(out, zero, xyz(sin(v) * size, 0, cos(v) * size));
        line_pair(colors, palette[i % 2], palette[i % 2]);
      }
      for (int i = 0; i < rings; i++) {
        double radius = size * (1 - (double)i / rings);
        for (int j = 0; j < div; j++) {
          double a = 6.283185307179586 * j / div, b = 6.283185307179586 * (j + 1) / div;
          line_pair(out, xyz(radius * sin(a), 0, radius * cos(a)),
                    xyz(radius * sin(b), 0, radius * cos(b)));
          line_pair(colors, palette[i % 2], palette[i % 2]);
        }
      }
    }
  }
  node_buffer(obj, "position", out, 3);
  node_buffer(obj, "color", colors, 3);
}

#include "helper_lines.h"

static zx_value axes_colors(zx_value obj, zx_value args) {
  zx_value attr = node_attr(u_get(obj, "geometry"), "color");
  zx_value color = zxv_call0(u_get(u_get(obj, "_api"), "Color"));
  for (int i = 0; i < 3; i++) {
    zxv_method1(color, "set", u_at(args, i));
    guide_color(attr, i * 2, color);
    guide_color(attr, i * 2 + 1, color);
  }
  u_set(attr, "needsUpdate", zxv_boolean(1));
  return obj;
}

static void box_points(zx_value obj) {
  zx_value box = zxv_call0(u_get(u_get(obj, "_api"), "Box3"));
  zx_value root = u_get(obj, "object");
  if (!u_is_object(root)) {
    return;
  }
  zxv_method1(box, "setFromObject", root);
  if (zxv_truth(zxv_method0(box, "isEmpty"))) {
    return;
  }
  zx_value geo = u_get(obj, "geometry"), pos = node_attr(geo, "position");
  XYZ low = field3(box, "min"), high = field3(box, "max");
  for (int i = 0; i < 8; i++) {
    zxv_invoke(u_get(pos, "setXYZ"), zxv_number(i),
               zxv_number(i % 4 == 1 || i % 4 == 2 ? low.x : high.x),
               zxv_number(i % 4 < 2 ? high.y : low.y),
               zxv_number(i < 4 ? high.z : low.z));
  }
  u_set(pos, "needsUpdate", zxv_boolean(1));
  zxv_method0(geo, "computeBoundingSphere");
}

static zx_value box_source(zx_value obj, zx_value args) {
  u_set(obj, "object", u_at(args, 0));
  box_points(obj);
  return obj;
}

static zx_value copy_box_helper(zx_value obj, zx_value args) {
  drawable_copy(obj, args);
  u_set(obj, "object", u_get(u_at(args, 0), "object"));
  return obj;
}

/* Twelve edges of an octahedron: four from each pole and the ring between. */
static zx_value octahedron_edges(double radius) {
  XYZ top = xyz(0, radius, 0), bottom = xyz(0, -radius, 0);
  XYZ ring[4] = {xyz(radius, 0, 0), xyz(0, 0, radius), xyz(-radius, 0, 0),
                 xyz(0, 0, -radius)};
  zx_value out = zxv_array();
  for (int i = 0; i < 4; i++) {
    line_pair(out, top, ring[i]);
    line_pair(out, ring[i], ring[(i + 1) % 4]);
    line_pair(out, ring[i], bottom);
  }
  return out;
}

static XYZ linear_color(zx_value api, zx_value value) {
  zx_value color = zxv_call1(u_get(api, "Color"), value);
  return xyz(u_num(color, "r"), u_num(color, "g"), u_num(color, "b"));
}

/* Without a color of its own, a hemisphere helper shows the sky color above
 * and the ground color at its lower pole. */
static void hemisphere_colors(zx_value obj, zx_value light) {
  zx_value api = u_get(obj, "_api"), colors = zxv_array();
  XYZ sky = linear_color(api, u_get(light, "color")),
      ground = linear_color(api, u_get(light, "groundColor"));
  for (int i = 0; i < 24; i++) {
    append_point(colors, i < 12 ? sky : ground);
  }
  node_buffer(obj, "color", colors, 3);
}

/* A light helper is drawn where its light is, including parent transforms. */
static zx_value source_position(zx_value obj, zx_value args) {
  (void)args;
  double world[16];
  world_matrix(u_get(obj, "_source"), world);
  XYZ p = world_column(world, 3);
  return zxv_list(zxv_number(p.x), zxv_number(p.y), zxv_number(p.z));
}

static void aim_part(zx_value part, XYZ target) {
  zxv_call3(u_get(part, "lookAt"), zxv_number(target.x), zxv_number(target.y),
            zxv_number(target.z));
}

#include "helper_resources.h"

static zx_value helper_update(zx_value obj, zx_value args) {
  int kind = (int)u_num(obj, "_kind");
  zx_value src = u_get(obj, "_source");
  if (kind == BOX_BOUNDS) {
    src = u_get(obj, "box");
    if (!zxv_truth(zxv_call0(u_get(src, "isEmpty")))) {
      zxv_call1(u_get(src, "getCenter"), u_get(obj, "position"));
      zxv_call1(u_get(src, "getSize"), u_get(obj, "scale"));
      zxv_call1(u_get(u_get(obj, "scale"), "multiplyScalar"), zxv_number(.5));
      update_object_world(obj, 1, zxv_truth(u_at(args, 0)), 0, 1);
    }
  }
  if (kind == BOX_OBJECT) {
    box_points(obj);
  }
  if (kind == PLANE_GUIDE) {
    src = u_get(obj, "plane");
    double half = u_num(obj, "size") * .5;
    put3(u_get(obj, "scale"), xyz(half, half, 1));
    put3(u_get(obj, "position"), xyz(0, 0, 0));
    zxv_method1(obj, "lookAt", u_get(src, "normal"));
    zxv_method1(obj, "translateZ", zxv_number(-u_num(src, "constant")));
    update_object_world(obj, 1, zxv_truth(u_at(args, 0)), 0, 1);
  }
  if (kind == CAMERA_GUIDE) {
    camera_lines(obj, src);
  }
  if (kind == BONES_GUIDE) {
    skeleton_lines(obj);
    update_object_world(obj, 1, zxv_truth(u_at(args, 0)), 0, 1);
  }
  if (kind >= DIR_GUIDE) {
    zx_value color = u_get(obj, "color");
    if (u_is_undefined(color)) {
      color = u_get(src, "color");
    }
    zx_value material = u_get(obj, "material");
    int own_color = !u_is_undefined(u_get(obj, "color"));
    if (kind == HEMI_GUIDE && !own_color) {
      color = zxv_number(0xffffff);
      hemisphere_colors(obj, src);
    }
    if (kind == HEMI_GUIDE) {
      u_set(material, "vertexColors", zxv_boolean(!own_color));
    }
    zxv_call1(u_get(u_get(material, "color"), "set"), color);
    XYZ point = light_target(obj, src, kind);
    if (kind == DIR_GUIDE) {
      zx_value origin = zxv_method1(vec3(0, 0, 0), "setFromMatrixPosition",
                                    u_get(src, "matrixWorld"));
      u_number(u_get(u_get(obj, "targetLine"), "scale"), "z",
               len3(minus3(point, coord(origin))));
      aim_part(u_get(obj, "lightPlane"), point);
      aim_part(u_get(obj, "targetLine"), point);
    }
    if (kind == SPOT_GUIDE) {
      double d = u_num(src, "distance");
      if (!d) {
        d = 1000;
      }
      double r = d * tan(u_num(src, "angle"));
      put3(u_get(u_get(obj, "cone"), "scale"), xyz(r, r, d));
      aim_part(u_get(obj, "cone"), point);
    }
  }
  return zxv_undefined();
}

/* The element each kind draws through. Helpers built from line segments use
 * the same element as LineSegments. Other kinds are groups. */
static const char *node_tag(int k) {
  if (k == LINE_PATH) {
    return "threeLine";
  }
  if (k == LINE_LOOP) {
    return "lineLoop";
  }
  if (k == DOTS) {
    return "points";
  }
  if (k == BILLBOARD) {
    return "sprite";
  }
  if (k == INSTANCES) {
    return "instancedMesh";
  }
  if (k == SKIN) {
    return "skinnedMesh";
  }
  if (k == PLANE_GUIDE) {
    return "threeLine";
  }
  int segments = k == LINE_PAIRS || k == AXES || k == GRID || k == POLAR ||
                 k == BOX_BOUNDS || k == BOX_OBJECT || k == CAMERA_GUIDE ||
                 k == BONES_GUIDE || k == POINT_GUIDE;
  return segments ? "lineSegments" : "group";
}

enum {
  DRAWN_COLOR,
  DRAWN_OPACITY,
  DRAWN_TRANSPARENT,
  DRAWN_VERTEX_COLORS,
  DRAWN_DEPTH_TEST,
  DRAWN_DEPTH_WRITE,
  DRAWN_FOG,
  DRAWN_TONE_MAPPED,
  DRAWN_ALPHA_TEST,
  DRAWN_SHARED,
  DRAWN_SIZE = DRAWN_SHARED,
  DRAWN_ATTENUATION,
  DRAWN_WIDTH,
  DRAWN_ROTATION,
  DRAWN_MAP,
  DRAWN_DASH_SCALE,
  DRAWN_DASH_SIZE,
  DRAWN_GAP_SIZE
};

enum { DRAWN_LINE, DRAWN_POINTS, DRAWN_SPRITE };

static const char *drawn_key(int property) {
  const char *keys[] = {
      "color",           "opacity",   "transparent", "vertexColors", "depthTest",
      "depthWrite",      "fog",       "toneMapped",  "alphaTest",    "size",
      "sizeAttenuation", "linewidth", "rotation",    "map",          "scale",
      "dashSize",        "gapSize"};
  return keys[property];
}

/* Read the owner's current material, so edits and replacements are drawn. */
static zx_value drawn_property(zx_value cap, zx_value args) {
  (void)args;
  int property = u_int(cap, 1);
  zx_value value = u_get(u_get(u_at(cap, 0), "material"), drawn_key(property));
  if (property == DRAWN_MAP) {
    /* A texture draws the image it was given. */
    zx_value image = u_is_object(value) ? u_get(value, "image") : value;
    return u_is_undefined(image) ? value : image;
  }
  if (property != DRAWN_COLOR) {
    return value;
  }
  if (!u_is_object(value) || !u_is_function(u_get(value, "getHexString"))) {
    return zxv_string("#ffffff");
  }
  return zxv_concat(zxv_string("#"), zxv_call0(u_get(value, "getHexString")));
}

static void bind_drawn(zx_value element, zx_value obj, int property) {
  u_attr(element, drawn_key(property), u_bind(drawn_property, obj, property, 0));
}

/* Lines, points and sprites draw through an unlit material element. A
 * material that already is an element, such as a ShaderMaterial, draws as it
 * is. */
static zx_value drawn_material(zx_value obj, int kind) {
  zx_value material = u_get(obj, "material");
  if (!u_is_undefined(u_get(material, "tag"))) {
    return material;
  }
  const char *tags[] = {"lineBasicMaterial", "pointsMaterial", "spriteMaterial"};
  int dashed = kind == DRAWN_LINE && zxv_truth(u_get(material, "isLineDashedMaterial"));
  zx_value element = u_element(zxv_string(dashed ? "lineDashedMaterial" : tags[kind]),
                               zxv_object(), zxv_array());
  for (int i = DRAWN_COLOR; i < DRAWN_SHARED; i++) {
    if (kind != DRAWN_SPRITE || i != DRAWN_VERTEX_COLORS) {
      bind_drawn(element, obj, i);
    }
  }
  if (kind == DRAWN_LINE) {
    bind_drawn(element, obj, DRAWN_WIDTH);
    if (dashed) {
      bind_drawn(element, obj, DRAWN_DASH_SCALE);
      bind_drawn(element, obj, DRAWN_DASH_SIZE);
      bind_drawn(element, obj, DRAWN_GAP_SIZE);
    }
    return element;
  }
  bind_drawn(element, obj, DRAWN_ATTENUATION);
  if (kind == DRAWN_POINTS) {
    bind_drawn(element, obj, DRAWN_SIZE);
  } else {
    bind_drawn(element, obj, DRAWN_ROTATION);
  }
  bind_drawn(element, obj, DRAWN_MAP);
  return element;
}

/* The point of a sprite's quad that sits on its position. */
static zx_value sprite_center(zx_value obj, zx_value args) {
  (void)args;
  zx_value center = u_get(obj, "center");
  return zxv_list(u_get(center, "x"), u_get(center, "y"));
}

static zx_value instance_values(zx_value cap, zx_value args) {
  (void)args;
  zx_value attr =
      u_get(u_at(cap, 0), u_int(cap, 1) ? "instanceColor" : "instanceMatrix");
  return u_is_object(attr) ? u_get(attr, "array") : zxv_array();
}

#include "batch_draw.h"

/* Matrices, or colors, of the visible batch instances that use one geometry. */
static zx_value batch_values(zx_value cap, zx_value args) {
  (void)args;
  zx_value obj = u_at(cap, 0), matrices = u_get(obj, "_matrices"),
           colors = u_get(obj, "_colors"), active = u_get(obj, "_visible"),
           ids = u_get(obj, "_geometryIds"), out = zxv_array();
  int geometry = u_int(cap, 1), as_colors = u_int(cap, 2);
  if (as_colors && !u_length(colors)) {
    return out;
  }
  zx_value order = u_get(obj, "_drawOrder");
  int prepared = zxv_is_array(order);
  size_t n = u_length(prepared ? order : matrices);
  for (size_t slot = 0; slot < n; slot++) {
    size_t i = prepared ? (size_t)u_int(order, slot) : slot;
    if (u_int(ids, i) != geometry || !zxv_truth(u_at(active, i))) {
      continue;
    }
    if (as_colors) {
      zx_value color = u_at(colors, i);
      int set = u_is_object(color);
      u_push(out, zxv_number(set ? u_num(color, "r") : 1));
      u_push(out, zxv_number(set ? u_num(color, "g") : 1));
      u_push(out, zxv_number(set ? u_num(color, "b") : 1));
      continue;
    }
    zx_value elements = u_get(u_at(matrices, i), "elements");
    for (int j = 0; j < 16; j++) {
      u_push(out, u_at(elements, j));
    }
  }
  return out;
}

/* A batch draws one instanced element per geometry. The elements are kept,
 * so only their instance data is read again on later frames. */
static zx_value batch_parts(zx_value obj, zx_value args) {
  (void)args;
  zx_value parts = u_get(obj, "_parts"), geometries = u_get(obj, "_geometries"),
           material = u_get(obj, "material");
  zx_value order = u_get(obj, "_order");
  for (size_t slot = u_length(parts); slot < u_length(order); slot++) {
    int i = u_int(order, slot);
    zx_value part = u_element(zxv_string("instancedMesh"), zxv_object(),
                              zxv_list(u_at(geometries, i)));
    if (u_is_object(material) && !u_is_undefined(u_get(material, "tag"))) {
      u_push(u_get(part, "children"), material);
    }
    u_attr(part, "instanceMatrix", u_bind(batch_values, obj, (int)i, 0));
    u_attr(part, "instanceColor", u_bind(batch_values, obj, (int)i, 1));
    u_push(parts, part);
  }
  return parts;
}

static zx_value number_list(const double *values, int count) {
  zx_value out = zxv_array();
  for (int i = 0; i < count; i++) {
    u_push(out, zxv_number(values[i]));
  }
  return out;
}

/* A line that belongs to a composite helper and shares its material. */
static zx_value drawn_part(zx_value obj, const char *key, int kind,
                           zx_value positions) {
  zx_value part = new_node(u_get(obj, "_api"), kind,
                           zxv_list(zxv_undefined(), u_get(obj, "material")));
  node_buffer(part, "position", positions, 3);
  u_set(obj, key, part);
  zxv_call1(u_get(obj, "add"), part);
  return part;
}

/* An unlit mesh in the owner's material color. */
static zx_value tinted_mesh(zx_value owner, zx_value geometry, double opacity) {
  zx_value material = zxv_call0(u_get(u_get(owner, "_api"), "MeshBasicMaterial"));
  zxv_method1(u_get(material, "color"), "copy",
              u_get(u_get(owner, "material"), "color"));
  u_set(material, "toneMapped", zxv_boolean(0));
  if (opacity < 1) {
    u_number(material, "opacity", opacity);
    u_set(material, "transparent", zxv_boolean(1));
    u_set(material, "depthWrite", zxv_boolean(0));
  }
  return three_mesh(geometry, material);
}

/* The unit cube a Box3Helper scales to its box. */
static void unit_box(zx_value obj) {
  const double corners[] = {1, 1, 1,  -1, 1, 1,  -1, -1, 1,  1, -1, 1,
                            1, 1, -1, -1, 1, -1, -1, -1, -1, 1, -1, -1};
  const double edges[] = {0, 1, 1, 2, 2, 3, 3, 0, 4, 5, 5, 6,
                          6, 7, 7, 4, 0, 4, 1, 5, 2, 6, 3, 7};
  const double empty[24] = {0};
  node_buffer(obj, "position",
              number_list(u_num(obj, "_kind") == BOX_OBJECT ? empty : corners, 24), 3);
  zxv_call1(u_get(u_get(obj, "geometry"), "setIndex"), number_list(edges, 24));
}

/* A spot light's cone: four rays, the axis and the rim of the lit circle. */
static zx_value spot_cone(void) {
  zx_value out = zxv_array();
  XYZ apex = xyz(0, 0, 0);
  line_pair(out, apex, xyz(0, 0, 1));
  line_pair(out, apex, xyz(1, 0, 1));
  line_pair(out, apex, xyz(-1, 0, 1));
  line_pair(out, apex, xyz(0, 1, 1));
  line_pair(out, apex, xyz(0, -1, 1));
  for (int i = 0; i < 32; i++) {
    double a = 6.283185307179586 * i / 32, b = 6.283185307179586 * (i + 1) / 32;
    line_pair(out, xyz(cos(a), sin(a), 1), xyz(cos(b), sin(b), 1));
  }
  return out;
}

static zx_value node_construct(zx_value cap, zx_value args) {
  int k = u_int(cap, 1);
  zx_value api = u_at(cap, 0), a = u_at(args, 0), b = u_at(args, 1), d = u_at(args, 2);
  zx_value obj =
      k == SKELETON ? zxv_object() : object3d(zxv_string(node_tag(k)), node_name(k));
  u_set(obj, "_api", api);
  u_number(obj, "_kind", k);
  zxv_set(obj, zxv_concat(zxv_string("is"), zxv_string(node_name(k))), zxv_boolean(1));
  if (k == SKELETON) {
    u_set(obj, "uuid", three_uuid());
    u_set(obj, "bones", zxv_is_array(a) ? zxv_method0(a, "slice") : zxv_array());
    u_set(obj, "boneInverses", zxv_is_array(b) ? b : zxv_array());
    u_set(obj, "boneTexture", zxv_null());
    const char *names[] = {"getBoneByName", "calculateInverses", "update", "clone"};
    set_node_ops(obj, names, 4, skeleton_op);
    u_set(obj, "init", zxv_bind(skeleton_init, obj));
    u_set(obj, "pose", zxv_bind(skeleton_pose, obj));
    u_set(obj, "computeBoneTexture", zxv_bind(skeleton_texture, obj));
    u_set(obj, "dispose", zxv_bind(skeleton_dispose, obj));
    u_set(obj, "toJSON", zxv_bind(skeleton_json, obj));
    u_set(obj, "fromJSON", zxv_bind(skeleton_read, obj));
    skeleton_init(obj, args);
    return obj;
  }
  int hasGeo = k <= DOTS || k == INSTANCES || k == SKIN;
  zx_value geo = k == BILLBOARD             ? sprite_geometry(api)
                 : hasGeo && u_is_object(a) ? a
                                            : zxv_call0(u_get(api, "BufferGeometry"));
  u_set(obj, "geometry", geo);
  zx_value mat = hasGeo           ? b
                 : k == BILLBOARD ? a
                 : k == BATCH     ? u_at(args, 3)
                                  : zxv_undefined();
  if ((k == SKIN || k == HEMI_GUIDE) && !u_is_object(mat)) {
    mat = zxv_call0(u_get(api, "MeshBasicMaterial"));
  }
  if (!u_is_object(mat)) {
    mat = zxv_call0(u_get(api, k == DOTS        ? "PointsMaterial"
                               : k == BILLBOARD ? "SpriteMaterial"
                                                : "LineBasicMaterial"));
  }
  u_set(obj, "material", mat);
  if (k == INSTANCES || k == SKIN) {
    /* Mesh materials that can be drawn are elements themselves. */
    u_push(u_get(obj, "children"), geo);
    if (u_is_object(mat) && !u_is_undefined(u_get(mat, "tag"))) {
      u_push(u_get(obj, "children"), mat);
    }
  }
  if (k == INSTANCES) {
    u_attr(obj, "count", zxv_bind(read_property, zxv_list(obj, zxv_string("count"))));
    u_attr(obj, "instanceMatrix", u_bind(instance_values, obj, 0, 0));
    u_attr(obj, "instanceColor", u_bind(instance_values, obj, 1, 0));
  } else if (k == SKIN) {
    u_set(obj, "isMesh", zxv_boolean(1));
    u_set(obj, "copy", zxv_bind(copy_skin, obj));
    u_set(obj, "clone", zxv_bind(clone_node, obj));
    u_set(obj, "bindMode", zxv_string("attached"));
    u_set(obj, "bindMatrix", matrix(4, zxv_array()));
    u_set(obj, "bindMatrixInverse", matrix(4, zxv_array()));
    u_set(obj, "updateMatrixWorld", zxv_bind(skin_world, obj));
    u_set(obj, "boundingBox", zxv_null());
    u_set(obj, "boundingSphere", zxv_null());
    u_set(obj, "computeBoundingBox", u_bind(skin_bounds, obj, 0, 0));
    u_set(obj, "computeBoundingSphere", u_bind(skin_bounds, obj, 1, 0));
    u_set(obj, "applyBoneTransform", zxv_bind(bone_transform, obj));
    u_set(obj, "getVertexPosition", zxv_bind(skin_vertex, obj));
    u_set(obj, "bind", zxv_bind(bind_skin, obj));
    u_set(obj, "pose", zxv_bind(skin_pose, obj));
    u_set(obj, "normalizeSkinWeights", zxv_bind(normalize_weights, obj));
    u_attr(obj, "boneMatrices", zxv_bind(skin_palette, obj));
  } else if (k == BILLBOARD) {
    u_push(u_get(obj, "children"), drawn_material(obj, DRAWN_SPRITE));
    u_attr(obj, "center", zxv_bind(sprite_center, obj));
  } else if (!u_is(zxv_string(node_tag(k)), "group")) {
    u_push(u_get(obj, "children"), geo);
    u_push(u_get(obj, "children"),
           drawn_material(obj, k == DOTS ? DRAWN_POINTS : DRAWN_LINE));
  }
  if (k <= DOTS) {
    u_set(obj, "raycast", u_bind(cast_primitives, obj, k, 0));
  }
  if (k <= LINE_PAIRS) {
    u_set(obj, "isLine", zxv_boolean(1));
    u_set(obj, "computeLineDistances", zxv_bind(line_distance, obj));
  }
  if (k <= DOTS || k == SKIN) {
    bind_morphs(obj);
  }
  if (k <= BILLBOARD) {
    u_set(obj, "copy", zxv_bind(drawable_copy, obj));
    u_set(obj, "clone", zxv_bind(clone_node, obj));
  }
  if (k == BILLBOARD) {
    u_number(obj, "count", 1);
    u_set(obj, "center", vec2(.5, .5));
    u_set(obj, "raycast", zxv_bind(pick_sprite, obj));
  }
  if (k == SKIN || k == INSTANCES || k == BATCH) {
    u_set(obj, "raycast", zxv_bind(pick_mesh, obj));
  }
  if (k == INSTANCES || k == BATCH) {
    u_set(obj, "isMesh", zxv_boolean(1));
    u_set(obj, "boundingBox", zxv_null());
    u_set(obj, "boundingSphere", zxv_null());
    u_set(obj, "computeBoundingBox", u_bind(instance_bounds, obj, 0, 0));
    u_set(obj, "computeBoundingSphere", u_bind(instance_bounds, obj, 1, 0));
  }
  if (k == INSTANCES) {
    /* Morph weights live in the instance texture, never on the mesh. */
    u_set(obj, "updateMorphTargets", zxv_bind(empty_object_hook, obj));
    u_set(obj, "copy", zxv_bind(copy_instances, obj));
    u_set(obj, "clone", zxv_bind(clone_node, obj));
    if (u_int(args, 2) < 0) {
      zxv_throw(zxv_string("Invalid instance count"));
    }
    u_set(obj, "count", d);
    u_set(obj, "instanceMatrix", instance_buffer(obj, u_int(args, 2), 16));
    u_set(obj, "instanceColor", zxv_null());
    u_set(obj, "morphTexture", zxv_null());
    u_set(obj, "dispose", zxv_bind(instance_dispose, obj));
    const char *names[] = {"setMatrixAt", "getMatrixAt", "setColorAt",
                           "getColorAt",  "setMorphAt",  "getMorphAt"};
    set_node_ops(obj, names, u_count(names), instance_op);
  } else if (k == BATCH) {
    u_set(obj, "onBeforeRender", zxv_bind(prepare_batch, obj));
    u_set(obj, "onBeforeShadow", zxv_bind(prepare_batch_shadow, obj));
    u_set(obj, "perObjectFrustumCulled", zxv_boolean(1));
    u_set(obj, "sortObjects", zxv_boolean(1));
    u_set(obj, "setInstanceCount", u_bind(resize_batch, obj, 0, 0));
    u_set(obj, "setGeometrySize", u_bind(resize_batch, obj, 1, 0));
    u_set(obj, "dispose", zxv_bind(dispose_batch, obj));
    u_set(obj, "copy", zxv_bind(copy_batch, obj));
    u_set(obj, "getBoundingBoxAt", u_bind(batch_bounds_at, obj, 0, 0));
    u_set(obj, "getBoundingSphereAt", u_bind(batch_bounds_at, obj, 1, 0));
    const char *lists[] = {"_matrices",    "_colors", "_visible", "_geometries",
                           "_geometryIds", "_parts",  "_ranges",  "_order"};
    for (size_t i = 0; i < u_count(lists); i++) {
      u_set(obj, lists[i], zxv_array());
    }
    u_push(u_get(obj, "children"), zxv_bind(batch_parts, obj));
    u_set(obj, "maxInstanceCount", a);
    u_number(obj, "instanceCount", 0);
    u_set(obj, "customSort", zxv_null());
    u_set(obj, "_vertexCapacity", b);
    u_set(obj, "_indexCapacity", three_option(d, 2 * u_value_number(b)));
    u_set(obj, "unusedVertexCount", b);
    u_set(obj, "unusedIndexCount", u_get(obj, "_indexCapacity"));
    const char *names[] = {
        "setMatrixAt",        "getMatrixAt",        "setColorAt",
        "getColorAt",         "addGeometry",        "addInstance",
        "setVisibleAt",       "getVisibleAt",       "getGeometryIdAt",
        "setGeometryIdAt",    "validateInstanceId", "validateGeometryId",
        "getGeometryRangeAt", "setCustomSort",      "deleteInstance",
        "deleteGeometry",     "optimize",           "setGeometryAt"};
    set_node_ops(obj, names, u_count(names), batch_op);
  }
  if (k >= AXES) {
    u_set(obj, "dispose", zxv_bind(helper_dispose, obj));
  }
  if (k == AXES || k == GRID || k == POLAR) {
    u_set(mat, "vertexColors", zxv_boolean(1));
    u_set(mat, "toneMapped", zxv_boolean(0));
    create_grid(obj, args, k);
    if (k == AXES) {
      u_set(obj, "setColors", zxv_bind(axes_colors, obj));
    }
  }
  if (k == ARROW) {
    const double shaft[] = {0, 0, 0, 0, 1, 0};
    zx_value line = drawn_part(obj, "line", LINE_PATH, number_list(shaft, 6));
    u_set(mat, "toneMapped", zxv_boolean(0));
    // A unit-height pentagonal head with the tip at the local origin.
    zx_value positions = zxv_array();
    for (int i = 0; i < 5; i++) {
      double a = 6.283185307179586 * i / 5, b = 6.283185307179586 * (i + 1) / 5;
      XYZ p = xyz(.5 * sin(a), -1, .5 * cos(a)), q = xyz(.5 * sin(b), -1, .5 * cos(b));
      append_point(positions, xyz(0, 0, 0));
      line_pair(positions, p, q);
      append_point(positions, xyz(0, -1, 0));
      line_pair(positions, q, p);
    }
    node_buffer(obj, "position", positions, 3);
    zx_value cone = tinted_mesh(obj, geo, 1);
    u_set(obj, "cone", cone);
    zxv_method1(obj, "add", cone);
    u_set(line, "matrixAutoUpdate", zxv_boolean(0));
    u_set(cone, "matrixAutoUpdate", zxv_boolean(0));
    if (u_is_object(b)) {
      put3(u_get(obj, "position"), coord(b));
    }
    const char *names[] = {"setLength", "setDirection", "setColor", "copy"};
    set_node_ops(obj, names, 4, arrow_op);
    zxv_call3(u_get(obj, "setLength"), three_option(d, 1), u_at(args, 4),
              u_at(args, 5));
    zxv_call1(u_get(obj, "setDirection"), u_is_object(a) ? a : vec3(0, 0, 1));
    zxv_call1(u_get(obj, "setColor"), three_option(u_at(args, 3), 0xffff00));
  }
  if (k >= BOX_BOUNDS) {
    u_set(obj, "_source", a);
    u_set(obj, "update", zxv_bind(helper_update, obj));
    if (k == BOX_BOUNDS || k == PLANE_GUIDE || k == BONES_GUIDE) {
      u_set(obj, "updateMatrixWorld", zxv_bind(helper_update, obj));
    }
    if (k == BOX_OBJECT || k >= CAMERA_GUIDE) {
      u_set(obj, "matrixAutoUpdate", zxv_boolean(0));
    }
    if (k >= CAMERA_GUIDE && k < SPOT_GUIDE) {
      u_set(obj, "matrix", u_get(a, "matrixWorld"));
    }
    if (k == BOX_BOUNDS) {
      u_set(obj, "box", a);
      unit_box(obj);
      zxv_call1(u_get(u_get(mat, "color"), "set"), three_option(b, 0xffff00));
      u_set(mat, "toneMapped", zxv_boolean(0));
    }
    if (k == BOX_OBJECT) {
      unit_box(obj);
      u_set(obj, "object", a);
      u_set(obj, "setFromObject", zxv_bind(box_source, obj));
      u_set(obj, "copy", zxv_bind(copy_box_helper, obj));
      zxv_method1(u_get(mat, "color"), "set", three_option(b, 0xffff00));
      u_set(mat, "toneMapped", zxv_boolean(0));
    }
    if (k == PLANE_GUIDE) {
      const double outline[] = {1,  -1, 0, -1, 1,  0, -1, -1, 0, 1, 1, 0,
                                -1, 1,  0, -1, -1, 0, 1,  -1, 0, 1, 1, 0};
      u_set(obj, "plane", a);
      u_set(obj, "size", three_option(b, 1));
      node_buffer(obj, "position", number_list(outline, 24), 3);
      zxv_call1(u_get(u_get(mat, "color"), "set"), three_option(d, 0xffff00));
      u_set(mat, "toneMapped", zxv_boolean(0));
      zx_value fill = tinted_mesh(
          obj, zxv_call2(u_get(api, "PlaneGeometry"), zxv_number(2), zxv_number(2)),
          .2);
      u_set(obj, "_fill", fill);
      zxv_method1(obj, "add", fill);
    }
    if (k == CAMERA_GUIDE) {
      u_set(obj, "camera", a);
      camera_guide(obj, a);
    }
    if (k == BONES_GUIDE) {
      u_set(obj, "root", a);
      zx_value bones = zxv_array();
      u_set(obj, "bones", bones);
      const int palette[] = {0x0000ff, 0x00ff00};
      guide_buffers(obj, collect_bones(a, bones), palette, u_count(palette));
      u_set(mat, "depthTest", zxv_boolean(0));
      u_set(mat, "depthWrite", zxv_boolean(0));
      u_set(mat, "transparent", zxv_boolean(1));
    }
    if (k >= DIR_GUIDE) {
      u_set(obj, "light", a);
      u_set(obj, "color", k == SPOT_GUIDE ? b : d);
      u_set(mat, "fog", zxv_boolean(0));
      u_set(mat, "toneMapped", zxv_boolean(0));
      u_attr(obj, "position", zxv_bind(source_position, obj));
      double size = node_number(args, 1, 1);
      if (k == DIR_GUIDE) {
        const double square[] = {-size, size,  0,     size, size,  0,    size, -size,
                                 0,     -size, -size, 0,    -size, size, 0};
        const double ray[] = {0, 0, 0, 0, 0, 1};
        drawn_part(obj, "lightPlane", LINE_PATH, number_list(square, 15));
        drawn_part(obj, "targetLine", LINE_PATH, number_list(ray, 6));
      }
      if (k == HEMI_GUIDE) {
        zx_value octa = zxv_call1(u_get(api, "OctahedronGeometry"), zxv_number(size));
        zxv_method1(octa, "rotateY", zxv_number(1.5707963267948966));
        u_set(obj, "geometry", octa);
        u_set(mat, "wireframe", zxv_boolean(1));
        zxv_method1(obj, "add", three_mesh(octa, mat));
        hemisphere_colors(obj, a);
      }
      if (k == POINT_GUIDE) {
        node_buffer(obj, "position", octahedron_edges(size), 3);
      }
      if (k == SPOT_GUIDE) {
        drawn_part(obj, "cone", LINE_PAIRS, spot_cone());
      }
    }
    if (k != BONES_GUIDE) {
      helper_update(obj, zxv_array());
    }
  }
  return obj;
}

zx_value three_nodes(zx_value api) {
  zx_value out = zxv_object();
  for (int k = 0; k <= SPOT_GUIDE; k++) {
    u_set(out, node_name(k), u_bind(node_construct, api, k, 0));
  }
  return out;
}
#endif
