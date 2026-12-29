#ifndef THREE_BOUNDS_H
#define THREE_BOUNDS_H

/* Object bounds are accumulated in world space. The exact path evaluates
 * mesh vertices (including morphs and skinning) instead of rotating a box. */
static void expand_object(zx_value box, zx_value obj, int precise, zx_value local,
                          zx_value point) {
  zxv_method2(obj, "updateWorldMatrix", zxv_boolean(0), zxv_boolean(0));
  zx_value geometry = u_get(obj, "geometry"), world = u_get(obj, "matrixWorld");
  if (u_is_object(geometry)) {
    zx_value pos = u_get(u_get(geometry, "attributes"), "position");
    if (precise && u_is_object(pos) && !zxv_truth(u_get(obj, "isInstancedMesh"))) {
      for (int i = 0; i < (int)u_num(pos, "count"); i++) {
        if (zxv_truth(u_get(obj, "isMesh"))) {
          zxv_method2(obj, "getVertexPosition", zxv_number(i), point);
        } else {
          zxv_method2(point, "fromBufferAttribute", pos, zxv_number(i));
        }
        zxv_method1(point, "applyMatrix4", world);
        expand_bounds(box, point, 3);
      }
    } else {
      zx_value owner = u_is_undefined(u_get(obj, "boundingBox")) ? geometry : obj;
      if (u_is_null(u_get(owner, "boundingBox"))) {
        zxv_method0(owner, "computeBoundingBox");
      }
      if (!u_is_object(u_get(owner, "boundingBox"))) {
        zxv_throw(zxv_string("Geometry has no bounding box"));
      }
      zxv_method1(local, "copy", u_get(owner, "boundingBox"));
      zxv_method1(local, "applyMatrix4", world);
      zxv_method1(box, "union", local);
    }
  }
  zx_value children = u_get(obj, "children");
  for (size_t i = 0; i < u_length(children); i++) {
    zx_value child = u_at(children, i);
    if (zxv_truth(u_get(child, "isObject3D"))) {
      expand_object(box, child, precise, local, point);
    }
  }
}

static zx_value object_bounds(zx_value cap, zx_value args) {
  zx_value box = u_at(cap, 0);
  if (u_int(cap, 1)) {
    zxv_method0(box, "makeEmpty");
  }
  expand_object(box, u_at(args, 0), zxv_truth(u_at(args, 1)),
                spatial_item(BOX3, zxv_array()), vec3(0, 0, 0));
  return box;
}

/* Box2 and Box3 have the same mutating operations. Keep min/max references
 * intact, including when clearing a disjoint intersection. */
enum {
  BOUNDS_SET,
  BOUNDS_COPY,
  BOUNDS_EQUAL,
  BOUNDS_CONTAINS,
  BOUNDS_FROM_CENTER,
  BOUNDS_GROW,
  BOUNDS_SCALAR,
  BOUNDS_PARAMETER,
  BOUNDS_UNION,
  BOUNDS_INTERSECT
};

static zx_value bounds_op(zx_value captured, zx_value args) {
  zx_value box = u_at(captured, 0), a = u_at(args, 0), b = u_at(args, 1),
           lo = u_get(box, "min"), hi = u_get(box, "max");
  int op = u_int(captured, 1), n = u_int(captured, 2) == BOX2 ? 2 : 3;
  if (op == BOUNDS_SET || op == BOUNDS_COPY) {
    zxv_method1(lo, "copy", op == BOUNDS_COPY ? u_get(a, "min") : a);
    zxv_method1(hi, "copy", op == BOUNDS_COPY ? u_get(a, "max") : b);
    return box;
  }
  if (op == BOUNDS_EQUAL) {
    return zxv_boolean(zxv_truth(zxv_method1(lo, "equals", u_get(a, "min"))) &&
                       zxv_truth(zxv_method1(hi, "equals", u_get(a, "max"))));
  }
  if (op == BOUNDS_FROM_CENTER) {
    XYZ half = scale3(coord(b), .5), center = coord(a);
    put3(lo, minus3(center, half));
    put3(hi, plus3(center, half));
    return box;
  }
  if (op == BOUNDS_GROW || op == BOUNDS_SCALAR) {
    double scalar = op == BOUNDS_SCALAR ? u_value_number(a) : 0;
    XYZ d = op == BOUNDS_GROW ? coord(a) : xyz(scalar, scalar, scalar);
    put3(lo, minus3(coord(lo), d));
    put3(hi, plus3(coord(hi), d));
    return box;
  }
  if (op == BOUNDS_UNION || op == BOUNDS_INTERSECT) {
    zxv_call1(u_get(lo, op == BOUNDS_UNION ? "min" : "max"), u_get(a, "min"));
    zxv_call1(u_get(hi, op == BOUNDS_UNION ? "max" : "min"), u_get(a, "max"));
    if (op == BOUNDS_INTERSECT && zxv_truth(zxv_method0(box, "isEmpty"))) {
      zxv_method0(box, "makeEmpty");
    }
    return box;
  }
  const char *keys[] = {"x", "y", "z"};
  for (int i = 0; i < n; i++) {
    const char *k = keys[i];
    double low = u_num(lo, k), high = u_num(hi, k);
    if (op == BOUNDS_PARAMETER) {
      u_number(b, k, (u_num(a, k) - low) / (high - low));
    } else if (low > u_num(u_get(a, "min"), k) || high < u_num(u_get(a, "max"), k)) {
      return zxv_boolean(0);
    }
  }
  return op == BOUNDS_PARAMETER ? b : zxv_boolean(1);
}

enum {
  BOX_ARRAY,
  BOX_ATTR,
  BOX_TRANSFORM,
  BOX_SPHERE,
  BOX_HITS_BALL,
  BOX_HITS_PLANE,
  BOX_JSON,
  BOX_READ,
  BOX_TRIANGLE
};

// Project onto the box normals, triangle normal and nine edge cross products.
static int triangle_overlaps_box(XYZ low, XYZ high, zx_value triangle) {
  if (low.x > high.x || low.y > high.y || low.z > high.z) {
    return 0;
  }
  XYZ center = scale3(plus3(low, high), .5), extent = minus3(high, center);
  XYZ a = minus3(field3(triangle, "a"), center),
      b = minus3(field3(triangle, "b"), center),
      c = minus3(field3(triangle, "c"), center);
  XYZ edges[] = {minus3(b, a), minus3(c, b), minus3(a, c)};
  XYZ axes[13];
  axes[0] = xyz(1, 0, 0);
  axes[1] = xyz(0, 1, 0);
  axes[2] = xyz(0, 0, 1);
  axes[3] = cross3(edges[0], edges[1]);
  for (int i = 0; i < 3; i++) {
    for (int j = 0; j < 3; j++) {
      axes[4 + 3 * i + j] = cross3(axes[i], edges[j]);
    }
  }
  for (int i = 0; i < 13; i++) {
    XYZ axis = axes[i];
    double radius = dot3(extent, xyz(fabs(axis.x), fabs(axis.y), fabs(axis.z)));
    double p = dot3(a, axis), q = dot3(b, axis), r = dot3(c, axis);
    if ((p > radius && q > radius && r > radius) ||
        (p < -radius && q < -radius && r < -radius)) {
      return 0;
    }
  }
  return 1;
}

static zx_value volume_op(zx_value captured, zx_value args) {
  zx_value box = u_at(captured, 0), arg = u_at(args, 0), lo = u_get(box, "min"),
           hi = u_get(box, "max");
  int op = u_int(captured, 1);
  if (op == BOX_TRIANGLE) {
    return zxv_boolean(triangle_overlaps_box(coord(lo), coord(hi), arg));
  }
  if (op == BOX_JSON) {
    return zxv_record("min", zxv_method0(lo, "toArray"), "max",
                      zxv_method0(hi, "toArray"));
  }
  if (op == BOX_READ) {
    zxv_method1(lo, "fromArray", u_get(arg, "min"));
    zxv_method1(hi, "fromArray", u_get(arg, "max"));
    return box;
  }
  if (op == BOX_ARRAY || op == BOX_ATTR) {
    // Reduce packed coordinates locally, keeping the original min/max objects.
    // Decoding and interleaved views still go through the public API.
    int packed =
        op == BOX_ARRAY || (zxv_truth(u_get(arg, "isBufferAttribute")) &&
                            !zxv_truth(u_get(arg, "normalized")) &&
                            !zxv_truth(u_get(arg, "isFloat16BufferAttribute")));
    zx_value data = op == BOX_ARRAY ? arg : u_get(arg, "array");
    size_t stride = op == BOX_ARRAY ? 3 : (size_t)u_num(arg, "itemSize");
    size_t length = packed ? u_length(data) : 0;
    double count = op == BOX_ARRAY ? length / 3.0 : u_num(arg, "count");
    double minX = INFINITY, minY = INFINITY, minZ = INFINITY;
    double maxX = -INFINITY, maxY = -INFINITY, maxZ = -INFINITY;
    for (size_t i = 0; i < count; i++) {
      double x, y, z;
      if (packed) {
        size_t k = i * stride;
        if (k + 2 < length) {
          x = zxv_as_number(u_at(data, k));
          y = zxv_as_number(u_at(data, k + 1));
          z = zxv_as_number(u_at(data, k + 2));
        } else {
          x = k < length ? zxv_as_number(u_at(data, k)) : NAN;
          y = k + 1 < length ? zxv_as_number(u_at(data, k + 1)) : NAN;
          z = NAN;
        }
      } else {
        x = zxv_as_number(zxv_method1(arg, "getX", zxv_number(i)));
        y = zxv_as_number(zxv_method1(arg, "getY", zxv_number(i)));
        z = zxv_as_number(zxv_method1(arg, "getZ", zxv_number(i)));
      }
      // Most points lie inside the running bounds. Use the full Math.min/max
      // rules on updates, ties (signed zeros) and unordered coordinates.
      if (!(x > minX)) {
        minX = vector_limit(minX, x, 0);
      }
      if (!(x < maxX)) {
        maxX = vector_limit(maxX, x, 1);
      }
      if (!(y > minY)) {
        minY = vector_limit(minY, y, 0);
      }
      if (!(y < maxY)) {
        maxY = vector_limit(maxY, y, 1);
      }
      if (!(z > minZ)) {
        minZ = vector_limit(minZ, z, 0);
      }
      if (!(z < maxZ)) {
        maxZ = vector_limit(maxZ, z, 1);
      }
    }
    vector_assign3(lo, xyz(minX, minY, minZ));
    vector_assign3(hi, xyz(maxX, maxY, maxZ));
    return box;
  }
  XYZ low = coord(lo), high = coord(hi);
  if (op == BOX_TRANSFORM) {
    if (zxv_truth(zxv_method0(box, "isEmpty"))) {
      return box;
    }
    zxv_method0(box, "makeEmpty");
    zx_value point = vec3(0, 0, 0);
    for (int i = 0; i < 8; i++) {
      put3(point, xyz((i & 1) ? high.x : low.x, (i & 2) ? high.y : low.y,
                      (i & 4) ? high.z : low.z));
      zxv_method1(point, "applyMatrix4", arg);
      expand_bounds(box, point, 3);
    }
    return box;
  }
  if (op == BOX_SPHERE) {
    if (zxv_truth(zxv_method0(box, "isEmpty"))) {
      return zxv_method0(arg, "makeEmpty");
    }
    zxv_method1(box, "getCenter", u_get(arg, "center"));
    u_number(arg, "radius", len3(minus3(high, low)) * .5);
    return arg;
  }
  if (op == BOX_HITS_BALL) {
    zx_value center = u_get(arg, "center"), nearest = vec3(0, 0, 0);
    zxv_method2(box, "clampPoint", center, nearest);
    XYZ delta = minus3(coord(nearest), coord(center));
    double radius = u_num(arg, "radius");
    return zxv_boolean(dot3(delta, delta) <= radius * radius);
  }
  /* The two corners farthest along either side of the plane normal give
   * the extreme signed distances. A zero at either corner is contact. */
  XYZ normal = field3(arg, "normal");
  XYZ near = xyz(normal.x > 0 ? low.x : high.x, normal.y > 0 ? low.y : high.y,
                 normal.z > 0 ? low.z : high.z);
  XYZ far = xyz(normal.x > 0 ? high.x : low.x, normal.y > 0 ? high.y : low.y,
                normal.z > 0 ? high.z : low.z);
  double plane = -u_num(arg, "constant");
  return zxv_boolean(dot3(normal, near) <= plane && dot3(normal, far) >= plane);
}

enum {
  BALL_SET,
  BALL_COPY,
  BALL_EQUAL,
  BALL_CLONE,
  BALL_EMPTY,
  BALL_UNION,
  BALL_BOX,
  BALL_HITS_BOX,
  BALL_HITS_PLANE,
  BALL_TRANSFORM,
  BALL_JSON,
  BALL_READ
};

static zx_value ball_bounds(zx_value captured, zx_value args) {
  zx_value ball = u_at(captured, 0), arg = u_at(args, 0),
           center = u_get(ball, "center");
  int op = u_int(captured, 1);
  double r = u_num(ball, "radius");
  if (op == BALL_JSON) {
    return zxv_record("radius", zxv_number(r), "center",
                      zxv_method0(center, "toArray"));
  }
  if (op == BALL_READ || op == BALL_SET || op == BALL_COPY) {
    if (op == BALL_READ) {
      zxv_method1(center, "fromArray", u_get(arg, "center"));
    } else {
      zxv_method1(center, "copy", op == BALL_SET ? arg : u_get(arg, "center"));
    }
    u_set(ball, "radius", op == BALL_SET ? u_at(args, 1) : u_get(arg, "radius"));
    return ball;
  }
  if (op == BALL_EQUAL) {
    return zxv_boolean(r == u_num(arg, "radius") &&
                       zxv_truth(zxv_method1(center, "equals", u_get(arg, "center"))));
  }
  if (op == BALL_CLONE) {
    return spatial_item(BALL, zxv_list(zxv_method0(center, "clone"), zxv_number(r)));
  }
  if (op == BALL_EMPTY) {
    put3(center, xyz(0, 0, 0));
    u_number(ball, "radius", -1);
    return ball;
  }
  if (op == BALL_BOX) {
    if (r < 0) {
      return zxv_method0(arg, "makeEmpty");
    }
    zxv_method2(arg, "set", center, center);
    return zxv_method1(arg, "expandByScalar", zxv_number(r));
  }
  if (op == BALL_HITS_BOX) {
    return zxv_method1(arg, "intersectsSphere", ball);
  }
  if (op == BALL_HITS_PLANE) {
    return zxv_boolean(
        fabs(u_value_number(zxv_method1(arg, "distanceToPoint", center))) <= r);
  }
  if (op == BALL_TRANSFORM) {
    zxv_method1(center, "applyMatrix4", arg);
    u_number(ball, "radius", r * matrix_max_scale(u_get(arg, "elements")));
    return ball;
  }
  double other = u_num(arg, "radius");
  if (other < 0) {
    return ball;
  }
  if (r < 0) {
    return zxv_method1(ball, "copy", arg);
  }
  XYZ p = field3(arg, "center"), direction = minus3(p, coord(center));
  if (len3(direction) == 0) {
    u_number(ball, "radius", fmax(r, other));
  } else {
    XYZ end = scale3(unit3(direction), other);
    zx_value point = vec3(0, 0, 0);
    zxv_method1(ball, "expandByPoint", put3(point, plus3(p, end)));
    zxv_method1(ball, "expandByPoint", put3(point, minus3(p, end)));
  }
  return ball;
}
#endif
