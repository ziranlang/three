#ifndef THREE_TRIANGLE_H
#define THREE_TRIANGLE_H

/* Static and instance methods share the same orientation, barycentric
 * weights, degenerate-target clearing and interpolation operations. */
enum {
  TRI_NORMAL,
  TRI_FACING,
  TRI_CONTAINS,
  TRI_BARY,
  TRI_INTERPOLATE,
  TRI_ATTRIBUTE,
  TRI_AREA,
  TRI_MID,
  TRI_PLANE,
  TRI_BOX,
  TRI_CLOSEST,
  TRI_SET,
  TRI_POINTS,
  TRI_INDICES,
  TRI_CLONE,
  TRI_COPY,
  TRI_EQUAL
};

static zx_value triangle_mix(zx_value args, int offset, XYZ weight, int attribute) {
  zx_value target = u_at(args, offset + 3);
  if (attribute) {
    target = u_at(args, 5);
  }
  const double w[] = {weight.x, weight.y, weight.z};
  zxv_method1(target, "setScalar", zxv_number(0));
  for (int i = 0; i < 3; i++) {
    zx_value v = u_at(args, offset + i);
    if (attribute) {
      v = zxv_method2(vector(4, 0, 0, 0, 0), "fromBufferAttribute", u_at(args, 0), v);
    }
    zxv_method2(target, "addScaledVector", v, zxv_number(w[i]));
  }
  return target;
}

// Ericson's Voronoi region tests, using the shared value-vector operations.
static XYZ closest_on_face(XYZ a, XYZ b, XYZ c, XYZ p) {
  XYZ ab = minus3(b, a), ac = minus3(c, a), ap = minus3(p, a), bp = minus3(p, b),
      cp = minus3(p, c);
  double d1 = dot3(ab, ap), d2 = dot3(ac, ap), d3 = dot3(ab, bp), d4 = dot3(ac, bp),
         d5 = dot3(ab, cp), d6 = dot3(ac, cp);
  if (d1 <= 0 && d2 <= 0) {
    return a;
  }
  if (d3 >= 0 && d4 <= d3) {
    return b;
  }
  double vc = d1 * d4 - d3 * d2;
  if (vc <= 0 && d1 >= 0 && d3 <= 0) {
    return plus3(a, scale3(ab, d1 / (d1 - d3)));
  }
  if (d6 >= 0 && d5 <= d6) {
    return c;
  }
  double vb = d5 * d2 - d1 * d6;
  if (vb <= 0 && d2 >= 0 && d6 <= 0) {
    return plus3(a, scale3(ac, d2 / (d2 - d6)));
  }
  double va = d3 * d6 - d5 * d4;
  if (va <= 0 && d4 >= d3 && d5 >= d6) {
    return plus3(b, scale3(minus3(c, b), (d4 - d3) / ((d4 - d3) + (d5 - d6))));
  }
  double inv = 1 / (va + vb + vc);
  return plus3(plus3(a, scale3(ab, vb * inv)), scale3(ac, vc * inv));
}

static zx_value triangle_op(zx_value capture, zx_value args) {
  zx_value self = u_at(capture, 0), arg = u_at(args, 0);
  int op = u_int(capture, 1), stat = u_int(capture, 2);
  const char *keys[] = {"a", "b", "c"};
  if (op == TRI_ATTRIBUTE) {
    return triangle_mix(args, 1, coord(u_at(args, 4)), 1);
  }
  if (op == TRI_CLONE) {
    return zxv_method1(spatial_item(TRIANGLE3, zxv_array()), "copy", self);
  }
  if (op == TRI_PLANE) {
    return zxv_method3(arg, "setFromCoplanarPoints", u_get(self, "a"), u_get(self, "b"),
                       u_get(self, "c"));
  }
  if (op >= TRI_SET) {
    for (int i = 0; i < 3; i++) {
      zx_value v = u_get(self, keys[i]);
      if (op == TRI_EQUAL) {
        if (!zxv_truth(zxv_method1(v, "equals", u_get(arg, keys[i])))) {
          return zxv_boolean(0);
        }
      } else if (op == TRI_INDICES) {
        zxv_method2(v, "fromBufferAttribute", arg, u_at(args, i + 1));
      } else {
        zx_value source = op == TRI_POINTS ? u_at(arg, u_int(args, i + 1))
                          : op == TRI_COPY ? u_get(arg, keys[i])
                                           : u_at(args, i);
        zxv_method1(v, "copy", source);
      }
    }
    return op == TRI_EQUAL ? zxv_boolean(1) : self;
  }
  int base = op == TRI_NORMAL || op == TRI_FACING ? 0 : 1;
  XYZ a = stat ? coord(u_at(args, base)) : field3(self, "a"),
      b = stat ? coord(u_at(args, base + 1)) : field3(self, "b"),
      c = stat ? coord(u_at(args, base + 2)) : field3(self, "c");
  if (op == TRI_BOX) {
    return zxv_method1(arg, "intersectsTriangle", self);
  }
  if (op == TRI_CLOSEST) {
    return put3(u_at(args, 1), closest_on_face(a, b, c, coord(arg)));
  }
  if (op == TRI_MID) {
    return put3(arg, scale3(plus3(plus3(a, b), c), 1. / 3));
  }
  if (op == TRI_NORMAL || op == TRI_AREA || op == TRI_FACING) {
    XYZ n = face_cross(a, b, c);
    zx_value last = stat ? u_at(args, 3) : arg;
    if (op == TRI_AREA) {
      return zxv_number(len3(n) * .5);
    }
    if (op == TRI_FACING) {
      return zxv_boolean(dot3(n, coord(last)) < 0);
    }
    return put3(last, unit3(n));
  }
  XYZ e = minus3(b, a), f = minus3(c, a), q = minus3(coord(arg), a);
  double ee = dot3(e, e), ef = dot3(e, f), ff = dot3(f, f), eq = dot3(e, q),
         fq = dot3(f, q), det = ee * ff - ef * ef;
  int offset = stat ? 4 : 1;
  if (!det) {
    if (op == TRI_CONTAINS) {
      return zxv_boolean(0);
    }
    zxv_method1(u_at(args, offset + (op == TRI_INTERPOLATE ? 3 : 0)), "setScalar",
                zxv_number(0));
    return zxv_null();
  }
  double inv = 1 / det, v = (ff * eq - ef * fq) * inv, w = (ee * fq - ef * eq) * inv;
  XYZ weights = xyz(1 - w - v, v, w);
  if (op == TRI_CONTAINS) {
    return zxv_boolean(weights.x >= 0 && v >= 0 && weights.x + v <= 1);
  }
  if (op == TRI_INTERPOLATE) {
    return triangle_mix(args, offset, weights, 0);
  }
  return put3(u_at(args, offset), weights);
}

static void triangle_methods(zx_value obj, int stat) {
  const char *names[] = {"getNormal",
                         "isFrontFacing",
                         "containsPoint",
                         "getBarycoord",
                         "getInterpolation",
                         "getInterpolatedAttribute",
                         "getArea",
                         "getMidpoint",
                         "getPlane",
                         "intersectsBox",
                         "closestPointToPoint",
                         "set",
                         "setFromPointsAndIndices",
                         "setFromAttributeAndIndices",
                         "clone",
                         "copy",
                         "equals"};
  for (int i = 0; i <= (stat ? TRI_ATTRIBUTE : TRI_EQUAL); i++) {
    if (stat || i != TRI_ATTRIBUTE) {
      u_set(obj, names[i], u_bind(triangle_op, stat ? zxv_undefined() : obj, i, stat));
    }
  }
}
#endif
