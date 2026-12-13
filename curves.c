#include "core.h"
#include "vectors.h"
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
  CUBIC_TO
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
  } else if (kind == CURVE) {
    zxv_throw(zxv_string("Curve.getPoint requires a sampler"));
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
  if ((int)u_length(cache) == steps + 1) {
    return cache;
  }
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
    zx_value result = zxv_array(), last = zxv_undefined();
    int divisions = u_is_undefined(arg) ? 12 : u_int(args, 0);
    for (int i = 0; i < n; i++) {
      zx_value curve = u_at(curves, i);
      int steps = zxv_truth(u_get(curve, "isLineCurve"))      ? 1
                  : zxv_truth(u_get(curve, "isEllipseCurve")) ? 2 * divisions
                  : zxv_truth(u_get(curve, "isSplineCurve"))
                      ? divisions * (int)u_length(u_get(curve, "points"))
                      : divisions;
      zx_value points = zxv_call1(u_get(curve, "getPoints"), zxv_number(steps));
      for (size_t j = 0; j < u_length(points); j++) {
        zx_value p = u_at(points, j);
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
  zx_value cumulative = segment_lengths(curves);
  if (op == CURVE_LENGTHS) {
    return cumulative;
  }
  double total = n ? u_at_number(cumulative, n - 1) : 0;
  if (op == LENGTH) {
    return zxv_number(total);
  }
  double distance = u_value_number(arg) * total, begin = 0;
  for (int i = 0; i < n; i++) {
    double end = u_at_number(cumulative, i);
    if (end >= distance) {
      double t = end == begin ? 0 : (distance - begin) / (end - begin);
      return zxv_call2(u_get(u_at(curves, i), "getPointAt"), zxv_number(t),
                       u_at(args, 1));
    }
    begin = end;
  }
  return zxv_null();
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
    u_set(self, "cacheArcLengths", zxv_null());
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
                         "ShapePath"};
  return names[which];
}

static zx_value make_curve(int kind, zx_value args) {
  zx_value name = zxv_string(curve_name(kind));
  zx_value obj = zxv_record("type", name, "arcLengthDivisions", zxv_number(200),
                            "cacheArcLengths", zxv_null());
  zxv_set(obj, zxv_concat(zxv_string("is"), name), zxv_boolean(1));
  const char *methods[] = {"getPoint",     "getPoints",      "getLength",
                           "getLengths",   "getPointAt",     "getSpacedPoints",
                           "getTangent",   "getUtoTmapping", "updateArcLengths",
                           "add",          "closePath",      "getCurveLengths",
                           "moveTo",       "lineTo",         "quadraticCurveTo",
                           "bezierCurveTo"};
  int last = kind < CURVE_PATH    ? UPDATE_LENGTHS
             : kind == CURVE_PATH ? CURVE_LENGTHS
                                  : CUBIC_TO;
  for (int i = kind == SHAPE_PATH ? MOVE_TO : 0; i <= last; i++) {
    u_set(obj, methods[i], u_bind(curve_action, obj, kind, i));
  }
  if (kind == SHAPE_PATH) {
    u_set(obj, "subPaths", zxv_array());
    u_set(obj, "currentPath", zxv_null());
  } else if (kind >= CURVE_PATH) {
    u_set(obj, "curves", zxv_array());
    u_set(obj, "autoClose", zxv_boolean(0));
    if (kind == PATH) {
      u_set(obj, "currentPoint", vec2(0, 0));
      zx_value points = u_at(args, 0);
      for (size_t i = 0; i < u_length(points); i++) {
        zx_value point = u_at(points, i);
        path_action(obj, i ? LINE_TO : MOVE_TO,
                    zxv_list(u_get(point, "x"), u_get(point, "y")));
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

zx_value three_curves(void) {
  zx_value api = zxv_object();
  for (int i = 0; i <= SHAPE_PATH; i++) {
    u_set(api, curve_name(i), zxv_bind(curve_constructor, zxv_number(i)));
  }
  u_set(api, "ShapeUtils",
        zxv_record("area", zxv_bind(signed_area, zxv_boolean(0)), "isClockWise",
                   zxv_bind(signed_area, zxv_boolean(1))));
  return api;
}
