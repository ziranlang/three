#ifndef THREE_TANGENTS_H
#define THREE_TANGENTS_H
#include <stdlib.h>

// Accumulate the two UV derivatives in double precision. Track participation
// separately so an existing tangent outside the selected groups survives.
typedef struct {
  ZxMathVec3 du, dv;
  int used;
} TangentSum;

static void tangent_face(TangentSum *sums, VertexRows positions, VertexRows uv,
                         const int *ids) {
  ZxMathVec3 p[3];
  double u[3], v[3];
  for (int i = 0; i < 3; i++) {
    int id = ids[i], offset = uv.offset + uv.stride * id;
    sums[id].used = 1;
    p[i] = vertex_read(positions, id);
    u[i] = read_component(uv.attr, offset);
    v[i] = read_component(uv.attr, offset + 1);
  }
  double u1 = u[1] - u[0], u2 = u[2] - u[0], v1 = v[1] - v[0], v2 = v[2] - v[0];
  double det = u1 * v2 - u2 * v1;
  if (!det || !isfinite(1 / det)) {
    return;
  }
  ZxMathVec3 a = zx_vec3_sub(p[1], p[0]), b = zx_vec3_sub(p[2], p[0]);
  ZxMathVec3 du =
      zx_vec3_scale(zx_vec3_sub(zx_vec3_scale(a, v2), zx_vec3_scale(b, v1)), 1 / det);
  ZxMathVec3 dv =
      zx_vec3_scale(zx_vec3_sub(zx_vec3_scale(b, u1), zx_vec3_scale(a, u2)), 1 / det);
  for (int i = 0; i < 3; i++) {
    TangentSum *sum = &sums[ids[i]];
    sum->du = zx_vec3_add(sum->du, du);
    sum->dv = zx_vec3_add(sum->dv, dv);
  }
}

static zx_value geometry_tangents(zx_value node) {
  zx_value attrs = u_get(node, "attributes"), index = u_get(node, "index"),
           position = u_get(attrs, "position"), normal = u_get(attrs, "normal"),
           tex = u_get(attrs, "uv"), target = u_get(attrs, "tangent");
  if (!zxv_truth(index) || !zxv_truth(position) || !zxv_truth(normal) ||
      !zxv_truth(tex)) {
    return zxv_undefined();
  }
  VertexRows positions = vertex_rows(position), normals = vertex_rows(normal),
             uv = vertex_rows(tex);
  int count = positions.count;
  if (u_is_undefined(target)) {
    target = make_attribute(zxv_number(F32),
                            zxv_list(zxv_number(4.0 * count), zxv_number(4)));
    zxv_method2(node, "setAttribute", zxv_string("tangent"), target);
  }
  if (count <= 0) {
    return zxv_undefined();
  }
  VertexRows tangents = vertex_rows(target);
  zx_value groups = u_get(node, "groups");
  int ranges = (int)u_length(groups), total = (int)u_num(index, "count");
  TangentSum *sums = calloc(count, sizeof(*sums));
  if (!sums) {
    zxv_throw(zxv_string("Cannot allocate tangent data"));
    return zxv_undefined();
  }
  for (int g = 0; g < (ranges ? ranges : 1); g++) {
    int start = ranges ? (int)u_num(u_at(groups, g), "start") : 0;
    if (start < 0 || start >= total) {
      continue;
    }
    int length =
        ranges ? (int)fmin(total - start, u_num(u_at(groups, g), "count")) : total;
    for (int j = 0; j + 2 < length; j += 3) {
      int ids[3];
      for (int k = 0; k < 3; k++) {
        int id = (int)read_component(index, element_index(index, start + j + k));
        if (id < 0 || id >= count || id >= normals.count || id >= uv.count ||
            id >= tangents.count) {
          free(sums);
          zxv_throw(zxv_string("Tangent index out of range"));
          return zxv_undefined();
        }
        ids[k] = id;
      }
      tangent_face(sums, positions, uv, ids);
    }
  }
  for (int i = 0; i < count; i++) {
    if (!sums[i].used) {
      continue;
    }
    ZxMathVec3 n = vertex_read(normals, i), t = sums[i].du;
    ZxMathVec3 unit = zx_vec3_unit(zx_vec3_sub(t, zx_vec3_scale(n, zx_vec3_dot(n, t))));
    double handed = zx_vec3_dot(zx_vec3_cross(n, t), sums[i].dv);
    vertex_write(tangents, i, unit);
    write_component(target, tangents.offset + i * tangents.stride + 3,
                    handed < 0 ? -1 : 1);
  }
  free(sums);
  return zxv_undefined();
}
#endif
