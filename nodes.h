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

static zx_value clone_node(zx_value obj, zx_value args) {
  (void)args;
  int k = (int)u_num(obj, "_kind");
  zx_value copy = new_node(
      u_get(obj, "_api"), k,
      k == BILLBOARD ? zxv_list(u_get(obj, "material"))
                     : zxv_list(u_get(obj, "geometry"), u_get(obj, "material")));
  const char *keys[] = {"position", "scale", "rotation", "center"};
  for (int i = 0; i < (k == BILLBOARD ? 4 : 3); i++) {
    put3(u_get(copy, keys[i]), field3(obj, keys[i]));
  }
  u_set(copy, "visible", u_get(obj, "visible"));
  u_set(copy, "name", u_get(obj, "name"));
  return copy;
}

static zx_value instance_op(zx_value cap, zx_value args) {
  zx_value obj = u_at(cap, 0), index = u_at(args, 0), value = u_at(args, 1),
           matrices = u_get(obj, "_matrices"), colors = u_get(obj, "_colors"),
           active = u_get(obj, "_visible"), geos = u_get(obj, "_geometries");
  int op = u_int(cap, 1), i = u_int(args, 0);
  int batch = zxv_truth(u_get(obj, "isBatchedMesh"));
  if (op == 4) {
    int id = (int)u_length(geos);
    zx_value pos = node_attr(index, "position");
    int count = (int)u_num(pos, "count"),
        indices = u_is_object(u_get(index, "index"))
                      ? (int)u_num(u_get(index, "index"), "count")
                      : 0;
    if (count > u_num(obj, "unusedVertexCount") ||
        indices > u_num(obj, "unusedIndexCount")) {
      zxv_throw(zxv_string("BatchedMesh geometry exceeds storage"));
    }
    u_number(obj, "unusedVertexCount", u_num(obj, "unusedVertexCount") - count);
    u_number(obj, "unusedIndexCount", u_num(obj, "unusedIndexCount") - indices);
    u_push(geos, index);
    return zxv_number(id);
  }
  if (op == 5) {
    if (i < 0 || i >= (int)u_length(geos) ||
        u_num(obj, "instanceCount") >= u_num(obj, "maxInstanceCount")) {
      zxv_throw(zxv_string("Invalid batch instance"));
    }
    int id = (int)u_length(matrices);
    u_push(matrices, matrix(4, zxv_array()));
    u_push(active, zxv_boolean(1));
    u_push(u_get(obj, "_geometryIds"), index);
    u_number(obj, "instanceCount", id + 1);
    return zxv_number(id);
  }
  if (i < 0 || i >= (int)u_length(matrices)) {
    zxv_throw(zxv_string("Invalid mesh instance index"));
  }
  if (op == 0) {
    zx_value elements = u_get(u_at(matrices, i), "elements"),
             src = u_get(value, "elements");
    for (int j = 0; j < 16; j++) {
      zxv_set(elements, zxv_number(j),
              zxv_number(single_precision(u_at_number(src, j))));
    }
  }
  if (op == 1) {
    zxv_call1(u_get(value, "copy"), u_at(matrices, i));
    return batch ? value : zxv_undefined();
  }
  if (op == 2) {
    zxv_set(colors, index, zxv_call0(u_get(value, "clone")));
  }
  if (op == 3) {
    zx_value color = u_at(colors, i);
    if (u_is_object(color)) {
      zxv_call1(u_get(value, "copy"), color);
    } else {
      zxv_call1(u_get(value, "set"), zxv_number(0xffffff));
    }
    return batch ? value : zxv_undefined();
  }
  if (op == 6) {
    zxv_set(active, index, value);
  }
  if (op == 7) {
    return u_at(active, i);
  }
  if (op == 8) {
    return u_at(u_get(obj, "_geometryIds"), i);
  }
  return batch ? obj : zxv_undefined();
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
    u_set(bone, "matrixWorldInverse", matrix(4, zxv_array()));
    u_set(bone, "up", vec3(0, 1, 0));
  }
  double world[16];
  world_matrix(bone, world);
  fill4(u_get(bone, "matrixWorld"), world);
  inverse4(u_get(bone, "matrixWorldInverse"), u_get(bone, "matrixWorld"));
}

static zx_value update_bones(zx_value root, zx_value args) {
  bone_world(root);
  zx_value children = u_get(root, "children");
  for (size_t i = 0; i < u_length(children); i++) {
    zx_value child = u_at(children, i);
    if (zxv_truth(u_get(child, "isBone"))) {
      update_bones(child, args);
    }
  }
  return zxv_undefined();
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

static void read_matrix4(zx_value values, size_t offset, double *out) {
  for (int i = 0; i < 16; i++) {
    out[i] = u_at_number(values, offset + i);
  }
}

/* Restore every world matrix before deriving local transforms. A skeleton's
 * bone list need not place a parent before its children. */
static zx_value skeleton_pose(zx_value obj, zx_value args) {
  (void)args;
  zx_value bones = u_get(obj, "bones"), inv = u_get(obj, "boneInverses");
  for (size_t i = 0; i < u_length(bones); i++) {
    zx_value bone = u_at(bones, i);
    if (u_is_object(bone)) {
      if (!u_is_object(u_get(bone, "matrixWorld"))) {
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
    XYZ x, y, z;
    world_axes(m, &x, &y, &z);
    XYZ scale = xyz(len3(world_column(m, 0)), len3(world_column(m, 1)),
                    len3(world_column(m, 2)));
    if (world_determinant3(m) < 0) {
      scale.x = -scale.x;
    }
    /* Invert the XYZ Euler basis, fixing roll at the singularity. */
    XYZ rotation = xyz(0, asin(limit3(z.x, -1, 1)), 0);
    if (fabs(z.x) < .9999999) {
      rotation.x = atan2(-z.y, z.z);
      rotation.z = atan2(-y.x, x.x);
    } else {
      rotation.x = atan2(y.z, y.y);
    }
    put3(u_get(bone, "position"), world_column(m, 3));
    put3(u_get(bone, "scale"), scale);
    put3(u_get(bone, "rotation"), rotation);
    u_set(u_get(bone, "props"), "lookAt", zxv_undefined());
  }
  return zxv_undefined();
}

static zx_value skin_pose(zx_value mesh, zx_value args) {
  (void)args;
  return zxv_method0(u_get(mesh, "skeleton"), "pose");
}

static zx_value skin_world(zx_value mesh, zx_value args) {
  double world[16];
  world_matrix(mesh, world);
  fill4(u_get(mesh, "matrixWorld"), world);
  if (u_is(u_get(mesh, "bindMode"), "attached")) {
    inverse4(u_get(mesh, "bindMatrixInverse"), u_get(mesh, "matrixWorld"));
  } else if (u_is(u_get(mesh, "bindMode"), "detached")) {
    inverse4(u_get(mesh, "bindMatrixInverse"), u_get(mesh, "bindMatrix"));
  } else {
    zxv_throw(zxv_string("Unknown SkinnedMesh bindMode"));
  }
  zx_value children = u_get(mesh, "children");
  for (size_t i = 0; i < u_length(children); ++i) {
    zx_value child = u_at(children, i);
    if (zxv_truth(u_get(child, "isBone"))) {
      update_bones(child, args);
    }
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
  zx_value geo = u_get(mesh, "geometry"), target = u_at(args, 1);
  int index = u_int(args, 0);
  XYZ base = read_point(node_attr(geo, "position"), index), delta = xyz(0, 0, 0);
  zx_value attrs = u_get(geo, "morphAttributes"),
           influences = u_get(mesh, "morphTargetInfluences");
  if (u_is_object(attrs) && zxv_is_array(influences)) {
    zx_value morphs = u_get(attrs, "position");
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
  put3(target, plus3(base, delta));
  return bone_transform(mesh, args);
}

static zx_value skin_bounds(zx_value cap, zx_value args) {
  (void)args;
  zx_value mesh = u_at(cap, 0), api = u_get(mesh, "_api"), point = vec3(0, 0, 0);
  int sphere = u_int(cap, 1);
  const char *key = sphere ? "boundingSphere" : "boundingBox";
  zx_value bounds = u_get(mesh, key);
  if (!u_is_object(bounds)) {
    bounds = zxv_call0(u_get(api, sphere ? "Sphere" : "Box3"));
    u_set(mesh, key, bounds);
  } else if (sphere) {
    put3(u_get(bounds, "center"), xyz(0, 0, 0));
    u_number(bounds, "radius", -1);
  } else {
    zxv_method0(bounds, "makeEmpty");
  }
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
  }
  if (op == 1) {
    XYZ dir = unit3(coord(arg));
    put3(u_get(obj, "rotation"),
         xyz(atan2(dir.z, dir.y), 0, -asin(limit3(dir.x, -1, 1))));
  }
  if (op == 2) {
    zxv_call1(u_get(u_get(u_get(shaft, "material"), "color"), "set"), arg);
    zxv_call1(u_get(u_get(u_get(cone, "material"), "color"), "set"), arg);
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

static zx_value axes_colors(zx_value obj, zx_value args) {
  zx_value values = zxv_array();
  for (int i = 0; i < 3; i++) {
    zx_value c = zxv_call1(u_get(u_get(obj, "_api"), "Color"), u_at(args, i));
    XYZ rgb = xyz(u_num(c, "r"), u_num(c, "g"), u_num(c, "b"));
    line_pair(values, rgb, rgb);
  }
  node_buffer(obj, "color", values, 3);
  return obj;
}

static void bone_lines(zx_value bone, zx_value list, zx_value points, XYZ parent) {
  XYZ position = plus3(parent, field3(bone, "position"));
  if (zxv_truth(u_get(bone, "isBone"))) {
    u_push(list, bone);
    zx_value p = u_get(bone, "parent");
    if (u_is_object(p) && zxv_truth(u_get(p, "isBone"))) {
      line_pair(points, position, parent);
    }
  }
  zx_value children = u_get(bone, "children");
  for (size_t i = 0; i < u_length(children); i++) {
    zx_value item = u_at(children, i);
    if (zxv_truth(u_get(item, "isObject3D"))) {
      bone_lines(item, list, points, position);
    }
  }
}

static void box_points(zx_value obj, zx_value root) {
  zx_value points = zxv_array(), geo = u_get(root, "geometry");
  if (!u_is_object(geo)) {
    return;
  }
  zx_value pos = node_attr(geo, "position");
  if (!u_is_object(pos) || !u_num(pos, "count")) {
    return;
  }
  XYZ center = field3(root, "position"), scale = field3(root, "scale"),
      low = xyz(INFINITY, INFINITY, INFINITY),
      high = xyz(-INFINITY, -INFINITY, -INFINITY);
  for (int i = 0; i < (int)u_num(pos, "count"); i++) {
    XYZ p = read_point(pos, i);
    p = plus3(center, xyz(scale.x * p.x, scale.y * p.y, scale.z * p.z));
    low = xyz(fmin(low.x, p.x), fmin(low.y, p.y), fmin(low.z, p.z));
    high = xyz(fmax(high.x, p.x), fmax(high.y, p.y), fmax(high.z, p.z));
  }
  for (int i = 0; i < 8; i++) {
    append_point(points, xyz(i % 4 == 1 || i % 4 == 2 ? low.x : high.x,
                             i % 4 < 2 ? high.y : low.y, i < 4 ? high.z : low.z));
  }
  node_buffer(obj, "position", points, 3);
  const int pairs[] = {0, 1, 1, 2, 2, 3, 3, 0, 4, 5, 5, 6,
                       6, 7, 7, 4, 0, 4, 1, 5, 2, 6, 3, 7};
  zx_value indices = zxv_array();
  for (size_t i = 0; i < u_count(pairs); i++) {
    u_push(indices, zxv_number(pairs[i]));
  }
  zxv_call1(u_get(u_get(obj, "geometry"), "setIndex"), indices);
}

static void camera_lines(zx_value obj, zx_value cam) {
  zx_value out = zxv_array(), inv = u_get(cam, "projectionMatrixInverse"),
           point = vec3(0, 0, 0);
  XYZ corners[8];
  for (int i = 0; i < 8; i++) {
    put3(point, xyz(i % 4 == 0 || i % 4 == 3 ? -1 : 1, i % 4 < 2 ? -1 : 1,
                    i < 4 ? (u_num(cam, "coordinateSystem") == 2001 ? 0 : -1) : 1));
    zxv_call1(u_get(point, "applyMatrix4"), inv);
    corners[i] = coord(point);
  }
  for (int i = 0; i < 8; i++) {
    line_pair(out, corners[i], corners[i % 4 == 3 ? i - 3 : i + 1]);
  }
  for (int i = 0; i < 4; i++) {
    line_pair(out, corners[i], corners[4 + i]);
  }
  for (int i = 0; i < 4; i++) {
    line_pair(out, xyz(0, 0, 0), corners[i]);
  }
  node_buffer(obj, "position", out, 3);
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
      ground = linear_color(api, u_get(u_get(light, "props"), "groundColor"));
  for (int i = 0; i < 4; i++) {
    line_pair(colors, sky, sky);
    line_pair(colors, sky, sky);
    line_pair(colors, sky, ground);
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

static zx_value helper_update(zx_value obj, zx_value args) {
  (void)args;
  int kind = (int)u_num(obj, "_kind");
  zx_value src = u_get(obj, "_source");
  if (kind == BOX_BOUNDS) {
    if (!zxv_truth(zxv_call0(u_get(src, "isEmpty")))) {
      zxv_call1(u_get(src, "getCenter"), u_get(obj, "position"));
      zxv_call1(u_get(src, "getSize"), u_get(obj, "scale"));
      zxv_call1(u_get(u_get(obj, "scale"), "multiplyScalar"), zxv_number(.5));
    }
  }
  if (kind == BOX_OBJECT) {
    box_points(obj, src);
  }
  if (kind == PLANE_GUIDE) {
    double half = u_num(obj, "size") * .5;
    put3(u_get(obj, "scale"), xyz(half, half, 1));
    put3(u_get(obj, "position"),
         scale3(unit3(field3(src, "normal")), -u_num(src, "constant")));
    zxv_call1(u_get(obj, "lookAt"), u_get(src, "normal"));
  }
  if (kind == CAMERA_GUIDE) {
    camera_lines(obj, src);
  }
  if (kind == BONES_GUIDE) {
    zx_value bones = zxv_array(), points = zxv_array();
    bone_lines(src, bones, points, scale3(field3(src, "position"), -1));
    u_set(obj, "bones", bones);
    node_buffer(obj, "position", points, 3);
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
    zx_value target = u_get(src, "target");
    XYZ point = u_is_object(target) ? field3(target, "position") : xyz(0, 0, 0);
    if (kind == DIR_GUIDE) {
      u_number(u_get(u_get(obj, "targetLine"), "scale"), "z",
               len3(minus3(point, field3(src, "position"))));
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

static zx_value node_part(zx_value obj, const char *key) {
  zx_value part = three_group();
  u_set(part, "material", u_get(obj, "material"));
  u_set(obj, key, part);
  zxv_call1(u_get(obj, "add"), part);
  return part;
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
                 k == BONES_GUIDE || k == HEMI_GUIDE || k == POINT_GUIDE;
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

/* Flatten the instance matrices, or the instance colors, for the renderer.
 * An instance without a color of its own is white. */
static zx_value instance_values(zx_value cap, zx_value args) {
  (void)args;
  zx_value obj = u_at(cap, 0), matrices = u_get(obj, "_matrices"),
           colors = u_get(obj, "_colors"), out = zxv_array();
  int as_colors = u_int(cap, 1);
  if (as_colors && !u_length(colors)) {
    return out;
  }
  for (size_t i = 0; i < u_length(matrices); i++) {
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
  for (size_t i = 0; i < u_length(matrices); i++) {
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
  for (size_t i = u_length(parts); i < u_length(geometries); i++) {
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
  zx_value material =
      u_element(zxv_string("meshBasicMaterial"), zxv_object(), zxv_array());
  bind_drawn(material, owner, DRAWN_COLOR);
  u_attr(material, "toneMapped", zxv_boolean(0));
  if (opacity < 1) {
    u_attr(material, "opacity", zxv_number(opacity));
    u_attr(material, "transparent", zxv_boolean(1));
    u_attr(material, "depthWrite", zxv_boolean(0));
  }
  return three_mesh(geometry, material);
}

/* The unit cube a Box3Helper scales to its box. */
static void unit_box(zx_value obj) {
  const double corners[] = {1, 1, 1,  -1, 1, 1,  -1, -1, 1,  1, -1, 1,
                            1, 1, -1, -1, 1, -1, -1, -1, -1, 1, -1, -1};
  const double edges[] = {0, 1, 1, 2, 2, 3, 3, 0, 4, 5, 5, 6,
                          6, 7, 7, 4, 0, 4, 1, 5, 2, 6, 3, 7};
  node_buffer(obj, "position", number_list(corners, 24), 3);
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
    skeleton_init(obj, args);
    return obj;
  }
  int hasGeo = k <= DOTS || k == INSTANCES || k == SKIN;
  zx_value geo = hasGeo && u_is_object(a) ? a : zxv_call0(u_get(api, "BufferGeometry"));
  u_set(obj, "geometry", geo);
  zx_value mat = hasGeo           ? b
                 : k == BILLBOARD ? a
                 : k == BATCH     ? u_at(args, 3)
                                  : zxv_undefined();
  if (k == SKIN && !u_is_object(mat)) {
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
    u_set(obj, "bindMode", zxv_string("attached"));
    u_set(obj, "bindMatrix", matrix(4, zxv_array()));
    u_set(obj, "bindMatrixInverse", matrix(4, zxv_array()));
    u_set(obj, "matrixWorld", matrix(4, zxv_array()));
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
  if (k <= LINE_PAIRS) {
    u_set(obj, "isLine", zxv_boolean(1));
    u_set(obj, "computeLineDistances", zxv_bind(line_distance, obj));
  }
  if (k <= BILLBOARD) {
    u_set(obj, "clone", zxv_bind(clone_node, obj));
  }
  if (k == BILLBOARD) {
    u_set(obj, "center", vec2(.5, .5));
  }
  if (k == INSTANCES || k == BATCH) {
    zx_value matrices = zxv_array();
    u_set(obj, "_matrices", matrices);
    u_set(obj, "_colors", zxv_array());
    u_set(obj, "_visible", zxv_array());
    u_set(obj, "_geometries", zxv_array());
    u_set(obj, "_geometryIds", zxv_array());
    if (k == INSTANCES) {
      u_set(obj, "count", d);
      for (int j = 0; j < u_int(args, 2); j++) {
        u_push(matrices, matrix(4, zxv_array()));
      }
    } else {
      u_set(obj, "_parts", zxv_array());
      u_push(u_get(obj, "children"), zxv_bind(batch_parts, obj));
      u_set(obj, "maxInstanceCount", a);
      u_number(obj, "instanceCount", 0);
      u_set(obj, "unusedVertexCount", b);
      u_set(obj, "unusedIndexCount", three_option(d, 2 * u_value_number(b)));
    }
    const char *names[] = {"setMatrixAt",  "getMatrixAt",  "setColorAt",
                           "getColorAt",   "addGeometry",  "addInstance",
                           "setVisibleAt", "getVisibleAt", "getGeometryIdAt"};
    set_node_ops(obj, names, k == BATCH ? 9 : 4, instance_op);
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
    drawn_part(obj, "line", LINE_PATH, number_list(shaft, 6));
    /* The head's tip sits at the part's origin, as in three.js. */
    zx_value cone = node_part(obj, "cone");
    zx_value head =
        tinted_mesh(cone,
                    radial_geometry(CONE_SHAPE, zxv_list(zxv_number(.5), zxv_number(1),
                                                         zxv_number(5), zxv_number(1))),
                    1);
    u_number(u_get(head, "position"), "y", -.5);
    zxv_call1(u_get(cone, "add"), head);
    if (u_is_object(b)) {
      put3(u_get(obj, "position"), coord(b));
    }
    const char *names[] = {"setLength", "setDirection", "setColor"};
    set_node_ops(obj, names, 3, arrow_op);
    zxv_call3(u_get(obj, "setLength"), three_option(d, 1), u_at(args, 4),
              u_at(args, 5));
    zxv_call1(u_get(obj, "setDirection"), u_is_object(a) ? a : vec3(0, 0, 1));
    zxv_call1(u_get(obj, "setColor"), three_option(u_at(args, 3), 0xffff00));
  }
  if (k >= BOX_BOUNDS) {
    u_set(obj, "_source", a);
    u_set(obj, "update", zxv_bind(helper_update, obj));
    u_set(obj, "updateMatrixWorld", zxv_bind(helper_update, obj));
    if (k == BOX_BOUNDS) {
      u_set(obj, "box", a);
      unit_box(obj);
      zxv_call1(u_get(u_get(mat, "color"), "set"), three_option(b, 0xffff00));
      u_set(mat, "toneMapped", zxv_boolean(0));
    }
    if (k == BOX_OBJECT) {
      u_set(obj, "object", a);
    }
    if (k == PLANE_GUIDE) {
      const double outline[] = {1,  -1, 0, -1, 1,  0, -1, -1, 0, 1, 1, 0,
                                -1, 1,  0, -1, -1, 0, 1,  -1, 0, 1, 1, 0};
      u_set(obj, "plane", a);
      u_set(obj, "size", three_option(b, 1));
      node_buffer(obj, "position", number_list(outline, 24), 3);
      zxv_call1(u_get(u_get(mat, "color"), "set"), three_option(d, 0xffff00));
      u_set(mat, "toneMapped", zxv_boolean(0));
      zxv_call1(u_get(obj, "add"),
                tinted_mesh(obj, three_plane(zxv_number(2), zxv_number(2)), .2));
    }
    if (k == CAMERA_GUIDE) {
      u_set(obj, "camera", a);
    }
    if (k == BONES_GUIDE) {
      u_set(obj, "root", a);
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
      if (k == HEMI_GUIDE || k == POINT_GUIDE) {
        node_buffer(obj, "position", octahedron_edges(size), 3);
      }
      if (k == SPOT_GUIDE) {
        drawn_part(obj, "cone", LINE_PAIRS, spot_cone());
      }
    }
    helper_update(obj, zxv_array());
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
