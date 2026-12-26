#include "core.h"
#include "precision.h"

enum {
  INTERP,
  STEP,
  LINEAR,
  CUBIC,
  SLERP,
  KEY,
  SCALAR_KEY,
  VECTOR_KEY,
  COLOR_KEY,
  QUAT_KEY,
  BOOL_KEY,
  STRING_KEY,
  CLIP,
  BINDING,
  PROPERTY_MIXER,
  GROUP_ANIM,
  MIXER,
  ACTION
};

static const char *motion_name(int k) {
  const char *names[] = {"Interpolant",
                         "DiscreteInterpolant",
                         "LinearInterpolant",
                         "CubicInterpolant",
                         "QuaternionLinearInterpolant",
                         "KeyframeTrack",
                         "NumberKeyframeTrack",
                         "VectorKeyframeTrack",
                         "ColorKeyframeTrack",
                         "QuaternionKeyframeTrack",
                         "BooleanKeyframeTrack",
                         "StringKeyframeTrack",
                         "AnimationClip",
                         "PropertyBinding",
                         "PropertyMixer",
                         "AnimationObjectGroup",
                         "AnimationMixer",
                         "AnimationAction"};
  return names[k];
}

static zx_value motion_item(int kind, zx_value args);

static void motion_methods(zx_value obj, const char **names, int count, int kind,
                           zx_value (*op)(zx_value, zx_value)) {
  for (int i = 0; i < count; i++) {
    u_set(obj, names[i], u_bind(op, obj, i, kind));
  }
}

static void write_index(zx_value data, int i, zx_value v) {
  zxv_set(data, zxv_number(i), v);
}

static zx_value floats(zx_value data) {
  zx_value out = zxv_array();
  for (size_t i = 0; i < u_length(data); i++) {
    u_push(out, zxv_number(single_precision(u_at_number(data, i))));
  }
  return out;
}

/* Blend orientations along the shortest arc. Source and destination may alias. */
static void blend_quaternion(zx_value out, int base, zx_value a, int ai, zx_value b,
                             int bi, double t) {
  double l[4], r[4], dot = 0;
  for (int j = 0; j < 4; j++) {
    l[j] = u_at_number(a, ai + j);
    r[j] = u_at_number(b, bi + j);
    dot += l[j] * r[j];
  }
  double w0 = 1 - t, w1 = t;
  if (fabs(dot) < 1 - 1e-15) {
    double theta = acos(fabs(dot));
    w0 = sin(w0 * theta) / sin(theta);
    w1 = sin(w1 * theta) / sin(theta);
  }
  if (dot < 0) {
    w1 = -w1;
  }
  double norm = 0;
  for (int j = 0; j < 4; j++) {
    l[j] = l[j] * w0 + r[j] * w1;
    norm += l[j] * l[j];
  }
  norm = sqrt(norm);
  for (int j = 0; j < 4; j++) {
    write_index(out, base + j, zxv_number(norm ? l[j] / norm : l[j]));
  }
}

static zx_value sample(zx_value c, zx_value args) {
  zx_value self = u_at(c, 0), times = u_get(self, "parameterPositions"),
           values = u_get(self, "sampleValues"), out = u_get(self, "resultBuffer");
  int n = (int)u_length(times), size = (int)u_num(self, "valueSize"),
      kind = u_int(c, 2);
  double time = u_at_number(args, 0);
  int left = 0, right = n;
  while (left < right) {
    int mid = (left + right) / 2;
    if (time < u_at_number(times, mid)) {
      right = mid;
    } else {
      left = mid + 1;
    }
  }
  int k = left == 0 ? 0 : left - 1;
  if (left == 0 || left == n || kind == STEP) {
    for (int i = 0; i < size; i++) {
      write_index(out, i, u_at(values, k * size + i));
    }
    return out;
  }
  if (kind == INTERP) {
    zxv_throw(zxv_string("An interpolant subclass is required between samples"));
  }
  double a = u_at_number(times, k), b = u_at_number(times, left),
         t = (time - a) / (b - a);
  if (kind == SLERP) {
    for (int i = 0; i < size; i += 4) {
      blend_quaternion(out, i, values, k * size + i, values, left * size + i, t);
    }
    return out;
  }
  int before = k ? k - 1 : left, after = left + 1 < n ? left + 1 : k;
  for (int i = 0; i < size; i++) {
    double x = u_at_number(values, k * size + i),
           y = u_at_number(values, left * size + i), v = x * (1 - t) + y * t;
    if (kind == CUBIC) {
      /* Cubic Hermite interpolation, with one-sided slopes at both ends. */
      double prev = u_at_number(values, before * size + i),
             next = u_at_number(values, after * size + i);
      double m0 =
                 .5 * (y - x + (x - prev) * (b - a) / (a - u_at_number(times, before))),
             m1 = .5 * (y - x + (next - y) * (b - a) / (u_at_number(times, after) - b));
      v = x + (y - x) * t * t * (3 - 2 * t) + t * (1 - t) * ((1 - t) * m0 - t * m1);
    }
    write_index(out, i, zxv_number(v));
  }
  return out;
}

static zx_value interpolant(int kind, zx_value times, zx_value values, zx_value stride,
                            zx_value dest) {
  if (u_is_undefined(dest) || u_is_null(dest)) {
    dest = zxv_array();
  }
  zx_value obj = zxv_record("parameterPositions", times, "sampleValues", values,
                            "valueSize", stride, "resultBuffer", dest);
  u_set(obj, "evaluate", u_bind(sample, obj, 0, kind));
  return obj;
}

static zx_value track_op(zx_value cap, zx_value args) {
  zx_value self = u_at(cap, 0), arg = u_at(args, 0), times = u_get(self, "times"),
           values = u_get(self, "values");
  int op = u_int(cap, 1), kind = u_int(cap, 2), n = (int)u_length(times),
      size = n ? (int)u_length(values) / n : 0;
  if (op == 0) {
    return zxv_number(size);
  }
  if (op == 1) {
    return u_get(self, "_interpolation");
  }
  if (op == 2) {
    int method = u_int(args, 0);
    if (method < 2300 || method > 2302 || (kind >= BOOL_KEY && method != 2300) ||
        (kind == QUAT_KEY && method == 2302)) {
      zxv_throw(zxv_string("Unsupported interpolation for keyframe type"));
    }
    u_set(self, "_interpolation", arg);
  }
  if (op == 3) {
    int method = (int)u_num(self, "_interpolation");
    return interpolant(method == 2300     ? STEP
                       : method == 2302   ? CUBIC
                       : kind == QUAT_KEY ? SLERP
                                          : LINEAR,
                       times, values, zxv_number(size), arg);
  }
  if (op == 4 || op == 5) {
    double a = u_value_number(arg);
    for (int i = 0; i < n; i++) {
      double t = u_at_number(times, i);
      write_index(times, i, zxv_number(single_precision(op == 4 ? t + a : t * a)));
    }
  }
  if (op == 6) {
    int start = 0, end = n;
    while (start < n && u_at_number(times, start) < u_value_number(arg)) {
      start++;
    }
    while (end > 0 && u_at_number(times, end - 1) > u_at_number(args, 1)) {
      end--;
    }
    if (start >= end) {
      if (!end) {
        end = 1;
      }
      start = end - 1;
    }
    u_set(self, "times",
          zxv_method2(times, "slice", zxv_number(start), zxv_number(end)));
    u_set(
        self, "values",
        zxv_method2(values, "slice", zxv_number(start * size), zxv_number(end * size)));
  }
  if (op == 7) {
    if (!n || !size || u_length(values) != (size_t)(n * size)) {
      return zxv_boolean(0);
    }
    for (int i = 0; i < n; i++) {
      if (isnan(u_at_number(times, i)) ||
          (i && u_at_number(times, i - 1) > u_at_number(times, i))) {
        return zxv_boolean(0);
      }
    }
    if (kind < BOOL_KEY) {
      for (int i = 0; i < n * size; i++) {
        if (isnan(u_at_number(values, i))) {
          return zxv_boolean(0);
        }
      }
    }
    return zxv_boolean(1);
  }
  if (op == 8) {
    return motion_item(kind, zxv_list(u_get(self, "name"), times, values,
                                      u_get(self, "_interpolation")));
  }
  if (op == 9) {
    zx_value ts = zxv_array(), vs = zxv_array();
    for (int i = 0; i < n; i++) {
      int keep = i == 0 || i == n - 1 || u_num(self, "_interpolation") == 2302;
      if (!keep && u_at_number(times, i) != u_at_number(times, i + 1)) {
        for (int j = 0; j < size; j++) {
          zx_value value = u_at(values, i * size + j);
          if (!zxv_equal(value, u_at(values, (i - 1) * size + j)) ||
              !zxv_equal(value, u_at(values, (i + 1) * size + j))) {
            keep = 1;
          }
        }
      }
      if (keep) {
        u_push(ts, u_at(times, i));
        for (int j = 0; j < size; j++) {
          u_push(vs, u_at(values, i * size + j));
        }
      }
    }
    u_set(self, "times", ts);
    u_set(self, "values", vs);
  }
  return self;
}

static zx_value clip_op(zx_value cap, zx_value args) {
  (void)args;
  zx_value self = u_at(cap, 0), tracks = u_get(self, "tracks"), clones = zxv_array();
  int op = u_int(cap, 1);
  double duration = 0;
  for (size_t i = 0; i < u_length(tracks); i++) {
    zx_value track = u_at(tracks, i), times = u_get(track, "times");
    if (!op) {
      duration = fmax(duration, u_at_number(times, u_length(times) - 1));
    }
    if (op == 1) {
      zxv_call2(u_get(track, "trim"), zxv_number(0), u_get(self, "duration"));
    }
    if (op == 2 && !zxv_truth(zxv_call0(u_get(track, "validate")))) {
      return zxv_boolean(0);
    }
    if (op == 3) {
      zxv_call0(u_get(track, "optimize"));
    }
    if (op == 4) {
      u_push(clones, zxv_call0(u_get(track, "clone")));
    }
  }
  if (!op) {
    u_number(self, "duration", duration);
  }
  if (op == 2) {
    return zxv_boolean(1);
  }
  if (op == 4) {
    return motion_item(CLIP, zxv_list(u_get(self, "name"), u_get(self, "duration"),
                                      clones, u_get(self, "blendMode")));
  }
  return self;
}

static zx_value sort_keys(zx_value which, zx_value args) {
  zx_value input = u_at(args, 0), out = zxv_array(), order = u_at(args, 2);
  int stride = u_int(args, 1);
  if (zxv_as_number(which) == 0) {
    for (int i = 0; i < (int)u_length(input); i++) {
      int pos = i;
      while (pos && u_at_number(input, u_int(out, pos - 1)) > u_at_number(input, i)) {
        write_index(out, pos, u_at(out, pos - 1));
        pos--;
      }
      write_index(out, pos, zxv_number(i));
    }
  } else {
    for (size_t i = 0; i < u_length(order); i++) {
      for (int j = 0; j < stride; j++) {
        u_push(out, u_at(input, u_int(order, i) * stride + j));
      }
    }
  }
  return out;
}

#include "playback.h"

static zx_value motion_item(int kind, zx_value args) {
  zx_value a = u_at(args, 0), b = u_at(args, 1), d = u_at(args, 2), opt = u_at(args, 3);
  if (kind <= SLERP) {
    return interpolant(kind, a, b, d, opt);
  }
  if (kind <= STRING_KEY) {
    if (!u_length(b)) {
      zxv_throw(zxv_string("KeyframeTrack requires at least one time"));
    }
    const char *types[] = {"",           "number", "vector", "color",
                           "quaternion", "bool",   "string"};
    zx_value obj =
        zxv_record("name", a, "times", floats(b), "values",
                   kind >= BOOL_KEY ? zxv_method0(d, "slice") : floats(d),
                   "ValueTypeName", zxv_string(types[kind - KEY]), "_interpolation",
                   three_option(opt, kind >= BOOL_KEY ? 2300 : 2301));
    const char *names[] = {"getValueSize",
                           "getInterpolation",
                           "setInterpolation",
                           "createInterpolant",
                           "shift",
                           "scale",
                           "trim",
                           "validate",
                           "clone",
                           "optimize"};
    motion_methods(obj, names, u_count(names), kind, track_op);
    return obj;
  }
  if (kind == CLIP) {
    zx_value obj = zxv_record("name", a, "duration", three_option(b, -1), "tracks",
                              zxv_is_array(d) ? d : zxv_array(), "blendMode",
                              three_option(opt, 2500));
    u_set(obj, "uuid", three_uuid());
    const char *names[] = {"resetDuration", "trim", "validate", "optimize", "clone"};
    motion_methods(obj, names, u_count(names), kind, clip_op);
    if (u_num(obj, "duration") < 0) {
      zxv_call0(u_get(obj, "resetDuration"));
    }
    return obj;
  }
  return playback_item(kind, args);
}

static zx_value build_motion(zx_value kind, zx_value args) {
  return motion_item((int)zxv_as_number(kind), args);
}

zx_value three_motion(void) {
  zx_value api = zxv_object();
  for (int i = 0; i <= ACTION; i++) {
    u_set(api, motion_name(i), zxv_bind(build_motion, zxv_number(i)));
  }
  u_set(api, "AnimationUtils",
        zxv_record("getKeyframeOrder", zxv_bind(sort_keys, zxv_number(0)),
                   "sortedArray", zxv_bind(sort_keys, zxv_number(1))));
  return api;
}
