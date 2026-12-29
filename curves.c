#include "core.h"
#include "space.h"
#include <float.h>

enum CurveKind {
  CURVE,
  LINE,
  LINE3,
  QUADRATIC,
  QUADRATIC3,
  CUBIC,
  CUBIC3,
  ELLIPSE,
  ARC,
  SPLINE,
  CATMULL,
  CURVE_PATH,
  PATH,
  SHAPE,
  SHAPE_PATH
};

enum CurveMethod {
  SAMPLE,
  POINTS,
  LENGTH,
  LENGTHS,
  AT_LENGTH,
  SPACED,
  TANGENT,
  MAPPING,
  UPDATE_LENGTHS,
  ADD_CURVE,
  CLOSE_PATH,
  CURVE_LENGTHS,
  MOVE_TO,
  LINE_TO,
  QUAD_TO,
  CUBIC_TO,
  SPLINE_THRU,
  PATH_POINTS,
  REL_ARC,
  ABS_ARC,
  REL_ELLIPSE,
  ABS_ELLIPSE
};

static zx_value make_curve(int kind, zx_value args);

static double separation(zx_value a, zx_value b) {
  double dx = u_num(a, "x") - u_num(b, "x"), dy = u_num(a, "y") - u_num(b, "y"),
         dz = u_num(a, "z") - u_num(b, "z");
  return sqrt(dx * dx + dy * dy + dz * dz);
}

/* For the two end intervals of an open Catmull-Rom spline, extrapolate
 * the missing control point. A planar SplineCurve repeats its endpoints. */
static void spline(zx_value curve, int dim, double t, double *out) {
  zx_value points = u_get(curve, "points");
  int n = (int)u_length(points), closed = zxv_truth(u_get(curve, "closed"));
  if (n < 2) {
    zxv_throw(zxv_string("Spline needs at least two points"));
  }
  double position = t * (closed ? n : n - 1);
  int segment = (int)floor(position);
  double u = position - segment;
  if (!closed && segment == n - 1) {
    segment--;
    u = 1;
  }
  const char *axes[] = {"x", "y", "z"};
  double controls[4][3];
  for (int i = 0; i < 4; i++) {
    int index = segment + i - 1;
    if (closed) {
      index = (index % n + n) % n;
    }
    int bounded = index < 0 ? 0 : index >= n ? n - 1 : index;
    zx_value point = u_at(points, bounded);
    for (int j = 0; j < dim; j++) {
      controls[i][j] = u_num(point, axes[j]);
      if (index != bounded && dim == 3) {
        zx_value neighbor = u_at(points, index < 0 ? 1 : n - 2);
        controls[i][j] = 2 * controls[i][j] - u_num(neighbor, axes[j]);
      }
    }
  }
  zx_value spacing = u_get(curve, "curveType");
  int uniform = dim == 2 || u_is(spacing, "catmullrom");
  double interval[3] = {1, 1, 1};
  if (!uniform) {
    for (int i = 0; i < 3; i++) {
      double square = 0;
      for (int j = 0; j < dim; j++) {
        double step = controls[i + 1][j] - controls[i][j];
        square += step * step;
      }
      interval[i] = pow(square, u_is(spacing, "chordal") ? .5 : .25);
    }
    if (interval[1] < 1e-4) {
      interval[1] = 1;
    }
    if (interval[0] < 1e-4) {
      interval[0] = interval[1];
    }
    if (interval[2] < 1e-4) {
      interval[2] = interval[1];
    }
  }
  for (int j = 0; j < dim; j++) {
    double p = controls[0][j], a = controls[1][j], b = controls[2][j],
           q = controls[3][j];
    double tension = dim == 2 ? .5 : u_num(curve, "tension");
    double start = tension * (b - p), end = tension * (q - a);
    if (!uniform) {
      double left = interval[0], center = interval[1], right = interval[2];
      start = b - a + center * ((a - p) / left - (b - p) / (left + center));
      end = b - a + center * ((q - b) / right - (q - a) / (center + right));
    }
    out[j] = a + u * (start + u * (3 * (b - a) - 2 * start - end +
                                   u * (2 * (a - b) + start + end)));
  }
}

static zx_value evaluate_curve(zx_value self, int kind, double t, zx_value output) {
  if (kind == CURVE) {
    return zxv_undefined();
  }
  int dim =
      kind == LINE3 || kind == QUADRATIC3 || kind == CUBIC3 || kind == CATMULL ? 3 : 2;
  if (!u_is_object(output)) {
    output = vector(dim, 0, 0, 0, 0);
  }
  double point[3] = {0, 0, 0};
  const char *axes[] = {"x", "y", "z"};
  if (kind == ARC || kind == ELLIPSE) {
    double start = u_num(self, "aStartAngle"), sweep = u_num(self, "aEndAngle") - start;
    if (fabs(sweep) < DBL_EPSILON) {
      sweep = 0;
    } else {
      sweep = fmod(sweep, 2 * M_PI);
      if (sweep < 0) {
        sweep += 2 * M_PI;
      }
      if (sweep < DBL_EPSILON) {
        sweep = 2 * M_PI;
      }
      if (zxv_truth(u_get(self, "aClockwise"))) {
        sweep = sweep == 2 * M_PI ? -2 * M_PI : sweep - 2 * M_PI;
      }
    }
    double angle = start + t * sweep, rotate = u_num(self, "aRotation");
    double x = cos(angle) * u_num(self, "xRadius"),
           y = sin(angle) * u_num(self, "yRadius");
    point[0] = u_num(self, "aX") + cos(rotate) * x - sin(rotate) * y;
    point[1] = u_num(self, "aY") + sin(rotate) * x + cos(rotate) * y;
  } else if (kind == SPLINE || kind == CATMULL) {
    spline(self, dim, t, point);
  } else {
    int degree = kind <= LINE3 ? 1 : kind <= QUADRATIC3 ? 2 : 3;
    const char *controls[] = {"v0", "v1", "v2", "v3"};
    for (int axis = 0; axis < dim; axis++) {
      double values[4];
      for (int j = 0; j <= degree; j++) {
        values[j] = u_num(u_get(self, controls[j + (degree == 1)]), axes[axis]);
      }
      for (int level = degree; level > 0; level--) {
        for (int j = 0; j < level; j++) {
          values[j] += (values[j + 1] - values[j]) * t;
        }
      }
      point[axis] = values[0];
    }
  }
  for (int j = 0; j < dim; j++) {
    u_number(output, axes[j], point[j]);
  }
  return output;
}

static zx_value sample(zx_value curve, double t, zx_value target) {
  return zxv_call2(u_get(curve, "getPoint"), zxv_number(t), target);
}

static zx_value lengths(zx_value curve, int steps) {
  zx_value cache = u_get(curve, "cacheArcLengths");
  if ((int)u_length(cache) == steps + 1 && !zxv_truth(u_get(curve, "needsUpdate"))) {
    return cache;
  }
  u_set(curve, "needsUpdate", zxv_boolean(0));
  zx_value result = zxv_list(zxv_number(0));
  zx_value previous = sample(curve, 0, zxv_undefined()), spare = zxv_undefined();
  double total = 0;
  for (int i = 1; i <= steps; i++) {
    zx_value current = sample(curve, (double)i / steps, spare);
    total += separation(current, previous);
    u_push(result, zxv_number(total));
    spare = previous;
    previous = current;
  }
  u_set(curve, "cacheArcLengths", result);
  return result;
}

static double by_distance(zx_value curve, double u, zx_value distance) {
  int n = (int)u_num(curve, "arcLengthDivisions");
  zx_value table = lengths(curve, n);
  double d = zxv_truth(distance) ? u_value_number(distance) : u * u_at_number(table, n);
  int low = 0, high = n;
  while (low + 1 < high) {
    int mid = (low + high) / 2;
    if (u_at_number(table, mid) <= d) {
      low = mid;
    } else {
      high = mid;
    }
  }
  double start = u_at_number(table, low), span = u_at_number(table, high) - start;
  return span > 0 ? (low + (d - start) / span) / n : 0;
}

static zx_value segment_lengths(zx_value curves) {
  zx_value totals = zxv_array();
  double length = 0;
  for (size_t i = 0; i < u_length(curves); i++) {
    length += u_value_number(zxv_call0(u_get(u_at(curves, i), "getLength")));
    u_push(totals, zxv_number(length));
  }
  return totals;
}

static zx_value path_points(zx_value self, int divisions, int mesh) {
  zx_value curves = u_get(self, "curves");
  int n = (int)u_length(curves);
  zx_value result = zxv_array(), last = zxv_undefined();

  for (int i = 0; i < n; i++) {
    zx_value curve = u_at(curves, i);
    int steps = zxv_truth(u_get(curve, "isLineCurve"))      ? 1
                : zxv_truth(u_get(curve, "isEllipseCurve")) ? 2 * divisions
                : zxv_truth(u_get(curve, "isSplineCurve"))
                    ? divisions * (int)u_length(u_get(curve, "points"))
                    : divisions;
    /* Mesh samples never escape the constructor. Avoid binding a complete
     * Vector API to every temporary point. Respect replaced samplers. */
    zx_value sampler = mesh ? u_get(curve, "_threeSampler") : zxv_undefined();
    int direct = u_is_object(sampler) &&
                 zxv_equal(u_get(sampler, "point"), u_get(curve, "getPoint")) &&
                 zxv_equal(u_get(sampler, "points"), u_get(curve, "getPoints"));
    zx_value points = direct ? zxv_undefined()
                             : zxv_call1(u_get(curve, "getPoints"), zxv_number(steps));
    int count = direct ? steps + 1 : (int)u_length(points);
    for (int j = 0; j < count; j++) {
      zx_value p = direct ? evaluate_curve(curve, (int)u_num(sampler, "kind"),
                                           (double)j / steps, zxv_object())
                          : u_at(points, j);
      if (u_is_undefined(last) || separation(last, p) > 0) {
        u_push(result, p);
        last = p;
      }
    }
  }
  if (zxv_truth(u_get(self, "autoClose")) && u_length(result) &&
      separation(last, u_at(result, 0)) > 0) {
    u_push(result, u_at(result, 0));
  }
  return result;
}

static zx_value path_action(zx_value self, int op, zx_value args) {
  zx_value curves = u_get(self, "curves"), arg = u_at(args, 0);
  int n = (int)u_length(curves);
  if (op == ADD_CURVE) {
    u_push(curves, arg);
    return zxv_undefined();
  }
  if (op == CLOSE_PATH) {
    if (n) {
      zx_value start = sample(u_at(curves, 0), 0, zxv_undefined()),
               end = sample(u_at(curves, n - 1), 1, zxv_undefined());
      if (separation(start, end) > 0) {
        u_push(curves, make_curve(zxv_truth(u_get(start, "isVector3")) ? LINE3 : LINE,
                                  zxv_list(end, start)));
      }
    }
    return zxv_undefined();
  }
  if (op == PATH_POINTS) {
    for (size_t i = 0; i < u_length(arg); ++i) {
      zx_value p = u_at(arg, i);
      path_action(self, i ? LINE_TO : MOVE_TO, zxv_list(u_get(p, "x"), u_get(p, "y")));
    }
    return self;
  }
  if (op == SPLINE_THRU) {
    zx_value current = u_get(self, "currentPoint"),
             points = zxv_list(zxv_method0(current, "clone"));
    for (size_t i = 0; i < u_length(arg); ++i) {
      u_push(points, u_at(arg, i));
    }
    u_push(curves, make_curve(SPLINE, zxv_list(points)));
    zxv_method1(current, "copy", u_at(arg, u_length(arg) - 1));
    return self;
  }
  if (op >= REL_ARC) {
    zx_value current = u_get(self, "currentPoint");
    int relative = op == REL_ARC || op == REL_ELLIPSE, start = op <= ABS_ARC ? 3 : 4;
    double x = u_at_number(args, 0) + (relative ? u_num(current, "x") : 0);
    double y = u_at_number(args, 1) + (relative ? u_num(current, "y") : 0);
    zx_value curve = make_curve(
        ELLIPSE,
        zxv_list(zxv_number(x), zxv_number(y), u_at(args, 2), u_at(args, start - 1),
                 u_at(args, start), u_at(args, start + 1), u_at(args, start + 2),
                 start == 3 ? zxv_number(0) : three_option(u_at(args, 7), 0)));
    if (n) {
      zx_value first = sample(curve, 0, zxv_undefined());
      if (separation(first, current) > 0) {
        path_action(self, LINE_TO, zxv_list(u_get(first, "x"), u_get(first, "y")));
      }
    }
    u_push(curves, curve);
    sample(curve, 1, current);
    return self;
  }
  if (op >= MOVE_TO) {
    zx_value current = u_get(self, "currentPoint"),
             controls = zxv_list(zxv_call0(u_get(current, "clone")));
    int pairs = op == MOVE_TO ? 1 : op - LINE_TO + 1;
    for (int i = 0; i < pairs; i++) {
      u_number(current, "x", u_at_number(args, i * 2));
      u_number(current, "y", u_at_number(args, i * 2 + 1));
      u_push(controls, zxv_call0(u_get(current, "clone")));
    }
    if (op != MOVE_TO) {
      u_push(curves, make_curve(op == LINE_TO   ? LINE
                                : op == QUAD_TO ? QUADRATIC
                                                : CUBIC,
                                controls));
    }
    return self;
  }
  if (op == POINTS) {
    return path_points(self, u_is_undefined(arg) ? 12 : u_int(args, 0), 0);
  }
  zx_value cumulative = u_get(self, "cacheLengths");
  if (!zxv_truth(cumulative) || (int)u_length(cumulative) != n) {
    cumulative = segment_lengths(curves);
    u_set(self, "cacheLengths", cumulative);
  }
  if (op == CURVE_LENGTHS) {
    return cumulative;
  }
  double total = n ? u_at_number(cumulative, n - 1) : 0;
  if (op == LENGTH) {
    return zxv_number(total);
  }
  // Lower bound keeps the first segment at a shared endpoint, even on plateaus.
  double distance = u_value_number(arg) * total;
  int lo = 0, hi = n;
  while (lo < hi) {
    int mid = lo + (hi - lo) / 2;
    if (u_at_number(cumulative, mid) >= distance) {
      hi = mid;
    } else {
      lo = mid + 1;
    }
  }
  if (lo < n) {
    zx_value segment = u_at(curves, lo);
    double length = u_value_number(zxv_method0(segment, "getLength"));
    double t = length == 0 ? 0 : 1 - (u_at_number(cumulative, lo) - distance) / length;
    return zxv_method2(segment, "getPointAt", zxv_number(t), u_at(args, 1));
  }
  return zxv_null();
}

static zx_value ring_points(zx_value path, zx_value divisions, int mesh) {
  zx_value original = u_get(path, "_threePathPoints");
  if (mesh && !u_is_undefined(original) &&
      zxv_equal(original, u_get(path, "getPoints"))) {
    return path_points(path, (int)u_value_number(divisions), 1);
  }
  return zxv_method1(path, "getPoints", divisions);
}

/* Shape is a Path whose interior contours are independent Path objects. */
static zx_value shape_points(zx_value cap, zx_value args) {
  zx_value self = u_at(cap, 0), divisions = u_at(args, 0);
  int mode = u_int(cap, 1), mesh = mode == 2;
  /* Modes 0 and 1 are public getPointsHoles and extractPoints calls. */
  zx_value contour = mode ? ring_points(self, divisions, mesh) : zxv_undefined();
  if (mode && (!mesh || !zxv_equal(u_get(self, "getPointsHoles"),
                                   u_get(self, "_threeHolePoints")))) {
    return zxv_record("shape", contour, "holes",
                      zxv_method1(self, "getPointsHoles", divisions));
  }
  zx_value holes = u_get(self, "holes"), result = zxv_array();
  for (size_t i = 0; i < u_length(holes); i++) {
    u_push(result, ring_points(u_at(holes, i), divisions, mesh));
  }
  return mesh ? zxv_record("shape", contour, "holes", result) : result;
}

static zx_value curve_action(zx_value captured, zx_value args) {
  zx_value self = u_at(captured, 0), arg = u_at(args, 0), target = u_at(args, 1);
  int kind = u_int(captured, 1), op = u_int(captured, 2);
  if (kind == SHAPE_PATH) {
    if (op == MOVE_TO) {
      zx_value path = make_curve(PATH, zxv_array());
      u_push(u_get(self, "subPaths"), path);
      u_set(self, "currentPath", path);
    }
    path_action(u_get(self, "currentPath"), op, args);
    return self;
  }
  if (kind >= CURVE_PATH &&
      (op >= ADD_CURVE || op == SAMPLE || op == LENGTH || op == POINTS)) {
    return path_action(self, op, args);
  }
  double t = u_value_number(arg);
  if (op == SAMPLE) {
    return evaluate_curve(self, kind, t, target);
  }
  if (op == POINTS || op == SPACED) {
    int steps = u_is_undefined(arg) ? 5 : u_int(args, 0);
    zx_value points = zxv_array();
    for (int i = 0; i <= steps; i++) {
      double u = (double)i / steps;
      if (op == SPACED && kind < CURVE_PATH) {
        u = by_distance(self, u, zxv_undefined());
      }
      u_push(points, sample(self, u, zxv_undefined()));
    }
    return points;
  }
  if (op == TANGENT) {
    if (kind == LINE || kind == LINE3) {
      zx_value v = zxv_method0(u_get(self, "v2"), "clone");
      zxv_method1(v, "sub", u_get(self, "v1"));
      zxv_method0(v, "normalize");
      return u_is_undefined(target) ? v : zxv_method1(target, "copy", v);
    }
    zx_value a = sample(self, u_max(t - .0001, 0), zxv_undefined());
    zx_value b = sample(self, u_min(t + .0001, 1), target);
    zxv_call1(u_get(b, "sub"), a);
    return zxv_call0(u_get(b, "normalize"));
  }
  if (op == MAPPING) {
    return zxv_number(by_distance(self, t, target));
  }
  if (op == AT_LENGTH) {
    return sample(
        self, kind == LINE || kind == LINE3 ? t : by_distance(self, t, zxv_undefined()),
        target);
  }
  if (op == UPDATE_LENGTHS) {
    u_set(self, "needsUpdate", zxv_boolean(1));
    if (kind >= CURVE_PATH) {
      u_set(self, "cacheLengths", zxv_null());
      path_action(self, CURVE_LENGTHS, args);
      return zxv_undefined();
    }
  }
  int steps = op == LENGTHS && !u_is_undefined(arg)
                  ? u_int(args, 0)
                  : (int)u_num(self, "arcLengthDivisions");
  zx_value table = lengths(self, steps);
  if (op == UPDATE_LENGTHS) {
    return zxv_undefined();
  }
  return op == LENGTHS ? table : u_at(table, steps);
}

static const char *curve_name(int which) {
  const char *names[] = {"Curve",
                         "LineCurve",
                         "LineCurve3",
                         "QuadraticBezierCurve",
                         "QuadraticBezierCurve3",
                         "CubicBezierCurve",
                         "CubicBezierCurve3",
                         "EllipseCurve",
                         "ArcCurve",
                         "SplineCurve",
                         "CatmullRomCurve3",
                         "CurvePath",
                         "Path",
                         "Shape",
                         "ShapePath"};
  return names[which];
}

static XYZ turn3(XYZ n, XYZ axis, double t) {
  return plus3(plus3(scale3(n, cos(t)), scale3(cross3(axis, n), sin(t))),
               scale3(axis, dot3(axis, n) * (1 - cos(t))));
}

/* Transport a perpendicular basis along the curve, distributing the final
 * angular mismatch across closed paths so the tube seam stays continuous. */
static zx_value curve_frames(zx_value curve, zx_value args) {
  int segments = u_int(args, 0);
  zx_value tangents = zxv_array(), normals = zxv_array(), binormals = zxv_array();
  XYZ normal = xyz(0, 0, 0), previous = normal;
  for (int i = 0; i <= segments; ++i) {
    zx_value tangent = zxv_method2(curve, "getTangentAt",
                                   zxv_number((double)i / segments), vec3(0, 0, 0));
    XYZ t = coord(tangent);
    if (!i) {
      XYZ axis = fabs(t.y) <= fabs(t.x) ? xyz(0, 1, 0) : xyz(1, 0, 0);
      if (fabs(t.z) <= fmin(fabs(t.x), fabs(t.y))) {
        axis = xyz(0, 0, 1);
      }
      normal = cross3(t, unit3(cross3(t, axis)));
    } else {
      XYZ axis = cross3(previous, t);
      if (len3(axis) > DBL_EPSILON) {
        normal = turn3(normal, unit3(axis), acos(limit3(dot3(previous, t), -1, 1)));
      }
    }
    u_push(tangents, tangent);
    u_push(normals, vec3(normal.x, normal.y, normal.z));
    previous = t;
  }
  double correction = 0;
  if (zxv_truth(u_at(args, 1)) && segments > 0) {
    XYZ first = coord(u_at(normals, 0));
    correction = acos(limit3(dot3(first, normal), -1, 1)) / segments;
    if (dot3(coord(u_at(tangents, 0)), cross3(first, normal)) > 0) {
      correction = -correction;
    }
  }
  for (int i = 0; i <= segments; ++i) {
    XYZ t = coord(u_at(tangents, i)), n = coord(u_at(normals, i));
    if (i && correction) {
      n = turn3(n, t, correction * i);
      put3(u_at(normals, i), n);
    }
    XYZ b = cross3(t, n);
    u_push(binormals, vec3(b.x, b.y, b.z));
  }
  return zxv_record("tangents", tangents, "normals", normals, "binormals", binormals);
}

enum CurveTransfer { CURVE_COPY, CURVE_CLONE, CURVE_WRITE, CURVE_READ };

/* Copy and JSON conversion visit the same public controls. Preserve existing
 * vector references when reading controls, and allocate independent spline points. */
static zx_value transfer_curve(zx_value cap, zx_value args) {
  int kind = u_int(cap, 1), op = u_int(cap, 2);
  zx_value self = u_at(cap, 0);
  zx_value src = op == CURVE_WRITE || op == CURVE_CLONE ? self : u_at(args, 0);
  zx_value out = op == CURVE_CLONE ? make_curve(kind, zxv_array()) : self;
  if (op == CURVE_WRITE) {
    zx_value metadata =
        zxv_record("version", zxv_number(4.7), "type", zxv_string("Curve"), "generator",
                   zxv_string("Curve.toJSON"));
    out = zxv_record("metadata", metadata, "type", u_get(src, "type"));
  } else {
    u_set(out, "cacheArcLengths", zxv_null());
    if (kind >= CURVE_PATH) {
      u_set(out, "cacheLengths", zxv_null());
    }
  }
  u_set(out, "arcLengthDivisions", u_get(src, "arcLengthDivisions"));
  if (kind == CURVE_PATH || kind == PATH || kind == SHAPE) {
    zx_value children = u_get(src, "curves"), list = zxv_array();
    for (size_t i = 0; i < u_length(children); i++) {
      zx_value child = u_at(children, i);
      if (op == CURVE_READ) {
        int k = LINE;
        while (k <= CATMULL && !u_is(u_get(child, "type"), curve_name(k))) {
          ++k;
        }
        if (k > CATMULL) {
          zxv_throw(zxv_string("Unsupported curve type in path"));
        }
        u_push(list, zxv_method1(make_curve(k, zxv_array()), "fromJSON", child));
      } else {
        u_push(list, op == CURVE_WRITE ? zxv_method0(child, "toJSON")
                                       : zxv_method0(child, "clone"));
      }
    }
    u_set(out, "autoClose", u_get(src, "autoClose"));
    u_set(out, "curves", list);
    if (kind == PATH || kind == SHAPE) {
      zx_value current = u_get(src, "currentPoint");
      if (op == CURVE_WRITE) {
        u_set(out, "currentPoint", zxv_method0(current, "toArray"));
      } else if (op == CURVE_READ) {
        zxv_method1(u_get(out, "currentPoint"), "fromArray", current);
      } else {
        zxv_method1(u_get(out, "currentPoint"), "copy", current);
      }
    }
    if (kind == SHAPE) {
      zx_value holes = u_get(src, "holes"), contours = zxv_array();
      if (op == CURVE_WRITE || op == CURVE_READ) {
        u_set(out, "uuid", u_get(src, "uuid"));
      }
      for (size_t i = 0; i < u_length(holes); i++) {
        zx_value path = u_at(holes, i);
        if (op == CURVE_READ) {
          u_push(contours,
                 zxv_method1(make_curve(PATH, zxv_array()), "fromJSON", path));
        } else {
          u_push(contours, op == CURVE_WRITE ? zxv_method0(path, "toJSON")
                                             : zxv_method0(path, "clone"));
        }
      }
      u_set(out, "holes", contours);
    }
  } else if (kind == ELLIPSE || kind == ARC) {
    const char *keys[] = {"aX",          "aY",        "xRadius",    "yRadius",
                          "aStartAngle", "aEndAngle", "aClockwise", "aRotation"};
    for (size_t i = 0; i < u_count(keys); i++) {
      u_set(out, keys[i], u_get(src, keys[i]));
    }
  } else if (kind == CATMULL || kind == SPLINE) {
    zx_value points = u_get(src, "points"), list = zxv_array();
    for (size_t i = 0; i < u_length(points); i++) {
      zx_value point = u_at(points, i);
      if (op == CURVE_READ) {
        zx_value v = kind == CATMULL ? vec3(0, 0, 0) : vec2(0, 0);
        u_push(list, zxv_method1(v, "fromArray", point));
      } else {
        u_push(list, op == CURVE_WRITE ? zxv_method0(point, "toArray")
                                       : zxv_method0(point, "clone"));
      }
    }
    u_set(out, "points", list);
    if (kind == CATMULL) {
      u_set(out, "closed", u_get(src, "closed"));
      u_set(out, "curveType", u_get(src, "curveType"));
      u_set(out, "tension", u_get(src, "tension"));
    }
  } else if (kind >= LINE && kind <= CUBIC3) {
    const char *names[] = {"v0", "v1", "v2", "v3"};
    for (int i = kind <= LINE3 ? 1 : 0; i <= (kind <= QUADRATIC3 ? 2 : 3); i++) {
      zx_value value = u_get(src, names[i]);
      if (op == CURVE_WRITE) {
        u_set(out, names[i], zxv_method0(value, "toArray"));
      } else if (op == CURVE_READ) {
        zxv_method1(u_get(out, names[i]), "fromArray", value);
      } else {
        zxv_method1(u_get(out, names[i]), "copy", value);
      }
    }
  }
  return out;
}

static zx_value curve_tangent_at(zx_value cap, zx_value args) {
  zx_value self = u_at(cap, 0), unit = u_at(args, 0);
  int kind = u_int(cap, 1);
  zx_value t =
      kind == LINE || kind == LINE3 ? unit : zxv_method1(self, "getUtoTmapping", unit);
  return zxv_method2(self, "getTangent", t, u_at(args, 1));
}

static zx_value make_curve(int kind, zx_value args) {
  zx_value name = zxv_string(curve_name(kind));
  zx_value obj = zxv_record("type", name, "arcLengthDivisions", zxv_number(200),
                            "cacheArcLengths", zxv_null());
  zxv_set(obj, zxv_concat(zxv_string("is"), name), zxv_boolean(1));
  const char *methods[] = {"getPoint",      "getPoints",      "getLength",
                           "getLengths",    "getPointAt",     "getSpacedPoints",
                           "getTangent",    "getUtoTmapping", "updateArcLengths",
                           "add",           "closePath",      "getCurveLengths",
                           "moveTo",        "lineTo",         "quadraticCurveTo",
                           "bezierCurveTo", "splineThru",     "setFromPoints",
                           "arc",           "absarc",         "ellipse",
                           "absellipse"};
  int last = kind < CURVE_PATH               ? UPDATE_LENGTHS
             : kind == CURVE_PATH            ? CURVE_LENGTHS
             : kind == PATH || kind == SHAPE ? ABS_ELLIPSE
                                             : SPLINE_THRU;
  for (int i = kind == SHAPE_PATH ? MOVE_TO : 0; i <= last; i++) {
    u_set(obj, methods[i], u_bind(curve_action, obj, kind, i));
  }
  if (kind != SHAPE_PATH) {
    u_set(obj, "needsUpdate", zxv_boolean(0));
    const char *operations[] = {"copy", "clone", "toJSON", "fromJSON"};
    for (int i = CURVE_COPY; i <= CURVE_READ; i++) {
      u_set(obj, operations[i], u_bind(transfer_curve, obj, kind, i));
    }
    u_set(obj, "computeFrenetFrames", zxv_bind(curve_frames, obj));
    u_set(obj, "getTangentAt", u_bind(curve_tangent_at, obj, kind, 0));
  }
  if (kind == SHAPE_PATH) {
    u_set(obj, "subPaths", zxv_array());
    u_set(obj, "currentPath", zxv_null());
  } else if (kind >= CURVE_PATH) {
    u_set(obj, "curves", zxv_array());
    u_set(obj, "autoClose", zxv_boolean(0));
    if (kind == SHAPE) {
      u_set(obj, "uuid", three_uuid());
      u_set(obj, "holes", zxv_array());
      u_set(obj, "getPointsHoles", u_bind(shape_points, obj, 0, 0));
      u_set(obj, "extractPoints", u_bind(shape_points, obj, 1, 0));
    }
    if (kind == PATH || kind == SHAPE) {
      u_set(obj, "currentPoint", vec2(0, 0));
      if (!u_is_undefined(u_at(args, 0))) {
        path_action(obj, PATH_POINTS, args);
      }
    }
  } else if (kind == ARC || kind == ELLIPSE) {
    int offset = kind == ARC ? 3 : 4;
    u_set(obj, "isEllipseCurve", zxv_boolean(1));
    u_number(obj, "aX", u_at_number(args, 0));
    u_number(obj, "aY", u_at_number(args, 1));
    u_set(obj, "xRadius", three_option(u_at(args, 2), 1));
    u_set(obj, "yRadius", three_option(u_at(args, offset - 1), 1));
    u_number(obj, "aStartAngle", u_at_number(args, offset));
    u_set(obj, "aEndAngle", three_option(u_at(args, offset + 1), 2 * M_PI));
    u_set(obj, "aClockwise", zxv_boolean(zxv_truth(u_at(args, offset + 2))));
    u_number(obj, "aRotation", kind == ARC ? 0 : u_at_number(args, 7));
  } else if (kind == SPLINE || kind == CATMULL) {
    u_set(obj, "points", u_is_undefined(u_at(args, 0)) ? zxv_array() : u_at(args, 0));
    u_set(obj, "closed", zxv_boolean(zxv_truth(u_at(args, 1))));
    u_set(obj, "tension", three_option(u_at(args, 3), .5));
    u_set(obj, "curveType",
          u_is_undefined(u_at(args, 2)) ? zxv_string("centripetal") : u_at(args, 2));
  } else if (kind != CURVE) {
    const char *keys[] = {"v0", "v1", "v2", "v3"};
    int n = kind <= LINE3 ? 2 : kind <= QUADRATIC3 ? 3 : 4;
    for (int i = 0; i < n; i++) {
      zx_value v = u_at(args, i);
      if (u_is_undefined(v)) {
        v = vector(kind % 2 == 0 ? 3 : 2, 0, 0, 0, 0);
      }
      u_set(obj, keys[i + (n == 2)], v);
    }
  }
  /* Keep the original methods non-enumerable so custom curves and shapes
   * still use their public overrides during mesh construction. */
  if (kind > CURVE && kind < CURVE_PATH) {
    zx_value sampler =
        zxv_record("kind", zxv_number(kind), "point", u_get(obj, "getPoint"), "points",
                   u_get(obj, "getPoints"));
    zxv_define_property(obj, zxv_string("_threeSampler"), zxv_record("value", sampler));
  } else if (kind == PATH || kind == SHAPE) {
    zxv_define_property(obj, zxv_string("_threePathPoints"),
                        zxv_record("value", u_get(obj, "getPoints")));
    if (kind == SHAPE) {
      zxv_define_property(obj, zxv_string("_threeHolePoints"),
                          zxv_record("value", u_get(obj, "getPointsHoles")));
      zxv_define_property(obj, zxv_string("_threeExtract"),
                          zxv_record("value", u_get(obj, "extractPoints")));
      zxv_define_property(obj, zxv_string("_threeMeshPoints"),
                          zxv_record("value", u_bind(shape_points, obj, 2, 0)));
    }
  }
  return obj;
}

static zx_value curve_constructor(zx_value kind, zx_value args) {
  return make_curve((int)zxv_as_number(kind), args);
}

static zx_value signed_area(zx_value clockwise, zx_value args) {
  zx_value contour = u_at(args, 0);
  int n = (int)u_length(contour);
  double twice = 0;
  for (int i = 0; i < n; i++) {
    zx_value a = u_at(contour, i), b = u_at(contour, (i + 1) % n);
    twice += u_num(a, "x") * u_num(b, "y") - u_num(b, "x") * u_num(a, "y");
  }
  return zxv_truth(clockwise) ? zxv_boolean(twice < 0) : zxv_number(twice * .5);
}

/* Horizontal crossing parity, including points on a contour edge. */
static int contour_contains(zx_value points, zx_value point) {
  double x = u_num(point, "x"), y = u_num(point, "y");
  int inside = 0;
  for (size_t i = 0, n = u_length(points); i < n; i++) {
    zx_value a = u_at(points, i), b = u_at(points, (i + 1) % n);
    double ax = u_num(a, "x"), ay = u_num(a, "y"), bx = u_num(b, "x"),
           by = u_num(b, "y");
    if (y < fmin(ay, by) || y > fmax(ay, by)) {
      continue;
    }
    double cross = (x - ax) * (by - ay) - (y - ay) * (bx - ax);
    if (cross == 0 && x >= fmin(ax, bx) && x <= fmax(ax, bx)) {
      return 1;
    }
    if ((ay < y) != (by < y) && (cross > 0) == (by > ay)) {
      inside = !inside;
    }
  }
  return inside;
}

static zx_value shape_contour(zx_value path) {
  zx_value shape = make_curve(SHAPE, zxv_array());
  u_set(shape, "curves", u_get(path, "curves"));
  return shape;
}

static zx_value collect_shapes(zx_value obj, zx_value args) {
  zx_value paths = u_get(obj, "subPaths"), shapes = zxv_array(), polygons = zxv_array(),
           holes = zxv_array();
  int reverse = zxv_truth(u_at(args, 0)), holes_first = 0, ambiguous = 0;
  for (size_t i = 0; i < u_length(paths); i++) {
    zx_value path = u_at(paths, i), points = zxv_method0(path, "getPoints");
    int solid = zxv_truth(signed_area(zxv_boolean(1), zxv_list(points))) != reverse;
    if (!i) {
      holes_first = !solid;
    }
    if (solid) {
      u_push(shapes, shape_contour(path));
      u_push(polygons, points);
    } else {
      size_t owner = u_length(shapes) - (holes_first ? 0 : 1);
      u_push(holes, zxv_list(path, u_at(points, 0), zxv_number(owner)));
    }
  }
  if (!u_length(shapes)) {
    for (size_t i = 0; i < u_length(paths); i++) {
      u_push(shapes, shape_contour(u_at(paths, i)));
    }
    return shapes;
  }
  /* Winding supplies the initial owner. Only reassign out-of-order holes
   * when containment is unambiguous across the entire compound path. */
  for (size_t i = 0; i < u_length(holes); i++) {
    zx_value hole = u_at(holes, i);
    int owner = u_int(hole, 2), found = 0;
    if (owner >= (int)u_length(shapes)) {
      continue;
    }
    for (size_t j = 0; u_length(shapes) > 1 && j < u_length(shapes); j++) {
      if (contour_contains(u_at(polygons, j), u_at(hole, 1))) {
        if (found) {
          ambiguous = 1;
        }
        found = 1;
        owner = (int)j;
      }
    }
    u_push(hole, zxv_number(owner));
  }
  for (size_t i = 0; i < u_length(holes); i++) {
    zx_value hole = u_at(holes, i);
    if (u_length(hole) == 4) {
      u_push(u_get(u_at(shapes, u_int(hole, ambiguous ? 2 : 3)), "holes"),
             u_at(hole, 0));
    }
  }
  return shapes;
}

static zx_value new_shape_path(zx_value api, zx_value args) {
  zx_value obj = make_curve(SHAPE_PATH, args);
  u_set(obj, "color", zxv_call0(u_get(api, "Color")));
  u_set(obj, "toShapes", zxv_bind(collect_shapes, obj));
  return obj;
}

#include "triangulate.h"

static zx_value triangulate_shape(zx_value unused, zx_value args) {
  (void)unused;
  zx_value contour = u_at(args, 0), holes = u_at(args, 1), faces = zxv_array();
  size_t count = u_length(holes), total = 0;
  for (size_t i = 0; i <= count; i++) {
    zx_value ring = i ? u_at(holes, i - 1) : contour;
    size_t n = u_length(ring);
    if (n > 2 && zxv_truth(zxv_method1(u_at(ring, n - 1), "equals", u_at(ring, 0)))) {
      zxv_method0(ring, "pop");
      n--;
    }
    total += n;
  }
  if (u_length(contour) < 3) {
    return faces;
  }
  if (total + 2 * count > 2147483647) {
    zxv_throw(zxv_range_error(zxv_string("Too many polygon vertices")));
  }
  Corner *p = calloc(total + 2 * count, sizeof(Corner));
  int *left = calloc(count + 1, sizeof(int));
  if (!p || !left) {
    free(p);
    free(left);
    zxv_throw(zxv_error(zxv_string("Cannot allocate polygon rings")));
  }
  int outer = 0, offset = 0, rings = 0;
  for (size_t i = 0; i <= count; i++) {
    zx_value ring = i ? u_at(holes, i - 1) : contour;
    int n = (int)u_length(ring);
    if (!n) {
      continue;
    }
    for (int j = 0; j < n; j++) {
      zx_value v = u_at(ring, j);
      p[offset + j].x = u_num(v, "x");
      p[offset + j].y = u_num(v, "y");
    }
    int entry;
    polygon_ring(p, offset, n, i != 0, &entry);
    if (i) {
      insert_hole(p, left, rings++, entry);
    } else {
      outer = entry;
    }
    offset += n;
  }
  clip_polygon(p, outer, offset, left, rings, faces, -1);
  free(left);
  free(p);
  return faces;
}

zx_value three_curves(void) {
  zx_value api = zxv_object();
  for (int i = 0; i < SHAPE_PATH; i++) {
    u_set(api, curve_name(i), zxv_bind(curve_constructor, zxv_number(i)));
  }
  u_set(api, "ShapePath", zxv_bind(new_shape_path, api));
  u_set(api, "ShapeUtils",
        zxv_record("triangulateShape", zxv_bind(triangulate_shape, zxv_undefined()),
                   "area", zxv_bind(signed_area, zxv_boolean(0)), "isClockWise",
                   zxv_bind(signed_area, zxv_boolean(1))));
  return api;
}
