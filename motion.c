#include "core.h"
#include <stdlib.h>
#include "precision.h"
#include "quaternion_blend.h"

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

static zx_value motion_buffers;

static size_t sample_count(zx_value values) {
  return zxv_is_array(values) ? u_length(values) : (size_t)u_num(values, "length");
}

static zx_value sample_array(zx_value input) {
  if (zxv_is_array(input)) {
    return zxv_method0(input, "slice");
  }
  zx_value out = zxv_array();
  for (size_t i = 0, n = sample_count(input); i < n; i++) {
    u_push(out, u_at(input, i));
  }
  return out;
}

static zx_value as_buffer(zx_value input, zx_value type) {
  if (!zxv_truth(input) || zxv_equal(u_get(input, "constructor"), type)) {
    return input;
  }
  if (zxv_is_number(u_get(type, "BYTES_PER_ELEMENT"))) {
    return zxv_construct(type, zxv_list(input), type);
  }
  return sample_array(input);
}

static zx_value sample_slice(zx_value data, int start, int end) {
  if (zxv_is_array(data)) {
    return zxv_method2(data, "slice", zxv_number(start), zxv_number(end));
  }
  zx_value ctor = u_get(data, "constructor");
  zx_value out = zxv_construct(ctor, zxv_list(zxv_number(end - start)), ctor);
  for (int i = start; i < end; i++) {
    write_index(out, i - start, u_at(data, i));
  }
  return out;
}

static zx_value floats(zx_value values) {
  return as_buffer(values, u_get(motion_buffers, "float32"));
}

static zx_value animation_buffer(zx_value check, zx_value args) {
  zx_value input = u_at(args, 0);
  if (!zxv_truth(check)) {
    return as_buffer(input, u_at(args, 1));
  }
  return zxv_boolean(zxv_truth(zxv_call1(u_get(motion_buffers, "isView"), input)) &&
                     zxv_is_number(u_get(input, "BYTES_PER_ELEMENT")));
}

/* Select the neighbors used by the existing Hermite sampler. An action
 * may clamp a clip endpoint or wrap to the opposite end of a loop. */
static void cubic_interval(zx_value self, int right, double a, double b) {
  zx_value times = u_get(self, "parameterPositions"),
           settings = zxv_method0(self, "getSettings_");
  int n = (int)sample_count(times), before = right - 2, after = right + 1;
  double prev, next;
  if (before >= 0) {
    prev = u_at_number(times, before);
  } else if (u_num(settings, "endingStart") == 2402) {
    before = n - 2;
    prev = a + u_at_number(times, before) - u_at_number(times, n - 1);
  } else {
    before = right;
    prev = u_num(settings, "endingStart") == 2401 ? 2 * a - b : b;
  }
  if (after < n) {
    next = u_at_number(times, after);
  } else if (u_num(settings, "endingEnd") == 2402) {
    after = 1;
    next = b + u_at_number(times, 1) - u_at_number(times, 0);
  } else if (u_num(settings, "endingEnd") == 2401) {
    after = right;
    next = 2 * b - a;
  } else {
    after = right - 1;
    next = a;
  }
  u_number(self, "_before", before);
  u_number(self, "_after", after);
  u_number(self, "_weightPrev", .5 * (b - a) / (a - prev));
  u_number(self, "_weightNext", .5 * (b - a) / (next - b));
}

enum { EVALUATE, SETTINGS, COPY_SAMPLE, INTERVAL_CHANGED, INTERPOLATE };

static zx_value sample(zx_value c, zx_value args) {
  zx_value self = u_at(c, 0), times = u_get(self, "parameterPositions"),
           values = u_get(self, "sampleValues"), out = u_get(self, "resultBuffer");
  int kind = u_int(c, 2), op = u_int(c, 1), size = (int)u_num(self, "valueSize");
  if (op == SETTINGS) {
    zx_value settings = u_get(self, "settings");
    return zxv_truth(settings) ? settings : u_get(self, "DefaultSettings_");
  }
  if (op == COPY_SAMPLE) {
    int offset = u_int(args, 0) * size;
    for (int i = 0; i < size; i++) {
      write_index(out, i, u_at(values, offset + i));
    }
    return out;
  }
  if (op == INTERVAL_CHANGED) {
    if (kind == CUBIC) {
      cubic_interval(self, u_int(args, 0), u_at_number(args, 1), u_at_number(args, 2));
    }
    return zxv_undefined();
  }
  if (op == EVALUATE) {
    double time = u_at_number(args, 0);
    int n = (int)sample_count(times);
    int left = 0, right = n;
    while (left < right) {
      int mid = (left + right) / 2;
      if (time < u_at_number(times, mid)) {
        right = mid;
      } else {
        left = mid + 1;
      }
    }
    int changed = left != (int)u_num(self, "_cachedIndex");
    u_number(self, "_cachedIndex", left);
    if (left == 0 || left == n) {
      return zxv_method1(self, "copySampleValue_", zxv_number(left ? left - 1 : 0));
    }
    zx_value index = zxv_number(left), lo = u_at(times, left - 1),
             hi = u_at(times, left);
    if (changed) {
      zxv_method3(self, "intervalChanged_", index, lo, hi);
    }
    return zxv_invoke(u_get(self, "interpolate_"), index, lo, u_at(args, 0), hi);
  }
  if (kind == INTERP) {
    zxv_throw(zxv_string("call to abstract method"));
    return zxv_undefined();
  }
  int left = u_int(args, 0), k = left - 1;
  if (kind == STEP) {
    return zxv_method1(self, "copySampleValue_", zxv_number(k));
  }
  double a = u_at_number(args, 1), b = u_at_number(args, 3),
         t = (u_at_number(args, 2) - a) / (b - a);
  if (kind == SLERP) {
    for (int i = 0; i < size; i += 4) {
      blend_quaternion(out, i, values, k * size + i, values, left * size + i, t);
    }
    if (zxv_truth(u_get(self, "_floatResult"))) {
      for (int i = 0; i < size; i++) {
        write_index(out, i, zxv_number(single_precision(u_at_number(out, i))));
      }
    }
    return out;
  }

  for (int i = 0; i < size; i++) {
    double x = u_at_number(values, k * size + i),
           y = u_at_number(values, left * size + i), v = x * (1 - t) + y * t;
    if (kind == CUBIC) {
      int before = (int)u_num(self, "_before"), after = (int)u_num(self, "_after");
      double prev = u_at_number(values, before * size + i),
             next = u_at_number(values, after * size + i);
      double m0 = .5 * (y - x) + u_num(self, "_weightPrev") * (x - prev);
      double m1 = .5 * (y - x) + u_num(self, "_weightNext") * (next - y);
      v = x + (y - x) * t * t * (3 - 2 * t) + t * (1 - t) * ((1 - t) * m0 - t * m1);
    }
    write_index(
        out, i,
        zxv_number(zxv_truth(u_get(self, "_floatResult")) ? single_precision(v) : v));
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
  u_set(obj, "settings", zxv_null());
  u_set(obj, "DefaultSettings_",
        kind == CUBIC
            ? zxv_record("endingStart", zxv_number(2400), "endingEnd", zxv_number(2400))
            : zxv_object());
  u_number(obj, "_cachedIndex", 0);
  const char *methods[] = {"evaluate", "getSettings_", "copySampleValue_",
                           "intervalChanged_", "interpolate_"};
  motion_methods(obj, methods, u_count(methods), kind, sample);
  return obj;
}

enum {
  TRACK_SIZE,
  TRACK_METHOD,
  TRACK_SELECT,
  TRACK_SHIFT,
  TRACK_SCALE,
  TRACK_TRIM,
  TRACK_VALIDATE,
  TRACK_CLONE,
  TRACK_OPTIMIZE
};

/* Factory identity is public. Resolve the active sampler from the track each
 * time, so trims and value-buffer replacements affect new interpolants. */
static zx_value track_factory(zx_value track, int method) {
  switch (method) {
  case 2300:
    return u_get(track, "InterpolantFactoryMethodDiscrete");
  case 2301:
    return u_get(track, "InterpolantFactoryMethodLinear");
  case 2302:
    return u_get(track, "InterpolantFactoryMethodSmooth");
  default:
    return zxv_undefined();
  }
}

static zx_value new_sampler(zx_value cap, zx_value args) {
  zx_value track = u_at(cap, 0);
  zx_value sampler =
      interpolant(u_int(cap, 1), u_get(track, "times"), u_get(track, "values"),
                  zxv_method0(track, "getValueSize"), u_at(args, 0));
  u_set(sampler, "_floatResult", zxv_boolean(u_is_undefined(u_at(args, 0))));
  return sampler;
}

static zx_value track_op(zx_value cap, zx_value args) {
  zx_value self = u_at(cap, 0), arg = u_at(args, 0), times = u_get(self, "times"),
           values = u_get(self, "values");
  int op = u_int(cap, 1), kind = u_int(cap, 2), n = (int)sample_count(times),
      size = n ? (int)sample_count(values) / n : 0;
  if (op == TRACK_SIZE) {
    return zxv_number(size);
  }
  if (op == TRACK_METHOD) {
    zx_value active = u_get(self, "createInterpolant");
    for (int method = 2300; method <= 2302; method++) {
      if (zxv_equal(active, track_factory(self, method))) {
        return zxv_number(method);
      }
    }
    return zxv_undefined();
  }
  if (op == TRACK_SELECT) {
    zx_value factory = track_factory(self, u_int(args, 0));
    if (!u_is_function(factory)) {
      if (u_is_function(u_get(self, "createInterpolant"))) {
        return self;
      }
      factory = track_factory(self, (int)u_num(self, "DefaultInterpolation"));
      if (!u_is_function(factory)) {
        zxv_throw(zxv_string("Invalid default interpolation"));
      }
    }
    u_set(self, "createInterpolant", factory);
    return self;
  }
  if (op == TRACK_SHIFT || op == TRACK_SCALE) {
    double a = u_value_number(arg);
    for (int i = 0; i < n; i++) {
      double t = u_at_number(times, i);
      write_index(times, i,
                  zxv_number(single_precision(op == TRACK_SHIFT ? t + a : t * a)));
    }
  }
  if (op == TRACK_TRIM) {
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
    u_set(self, "times", sample_slice(times, start, end));
    u_set(self, "values", sample_slice(values, start * size, end * size));
  }
  if (op == TRACK_VALIDATE) {
    if (!n || !size || sample_count(values) != (size_t)(n * size)) {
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
  if (op == TRACK_CLONE) {
    return motion_item(kind,
                       zxv_list(u_get(self, "name"), sample_slice(times, 0, n),
                                sample_slice(values, 0, (int)sample_count(values)),
                                zxv_method0(self, "getInterpolation")));
  }
  if (op == TRACK_OPTIMIZE) {
    int smooth = u_value_number(zxv_method0(self, "getInterpolation")) == 2302;
    zx_value ts = zxv_array(), vs = zxv_array();
    for (int i = 0; i < n; i++) {
      int keep = i == 0 || i == n - 1 || smooth;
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
    u_set(self, "times", as_buffer(ts, u_get(self, "TimeBufferType")));
    u_set(self, "values", as_buffer(vs, u_get(self, "ValueBufferType")));
  }
  return self;
}

#include "clip_data.h"

static zx_value clip_op(zx_value cap, zx_value args) {
  (void)args;
  zx_value self = u_at(cap, 0), tracks = u_get(self, "tracks"), clones = zxv_array();
  int op = u_int(cap, 1);
  double duration = 0;
  for (size_t i = 0; i < u_length(tracks); i++) {
    zx_value track = u_at(tracks, i), times = u_get(track, "times");
    if (!op) {
      duration = fmax(duration, u_at_number(times, sample_count(times) - 1));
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
    zx_value copy =
        motion_item(CLIP, zxv_list(u_get(self, "name"), u_get(self, "duration"), clones,
                                   u_get(self, "blendMode")));
    u_set(copy, "userData", clip_metadata(zxv_json_stringify(u_get(self, "userData"))));
    return copy;
  }
  return self;
}

typedef struct {
  double time;
  size_t index;
} FrameIndex;

/* Cache each timestamp once and merge equal keys from the left first. The
 * input array is borrowed and the permutation is the only returned data. */
static zx_value key_order(zx_value input) {
  size_t n = sample_count(input);
  zx_value order = zxv_array();
  if (!n) {
    return order;
  }
  FrameIndex *storage = calloc(n, 2 * sizeof(*storage));
  if (!storage) {
    zxv_throw(zxv_string("Cannot allocate keyframe order"));
  }
  FrameIndex *src = storage, *dst = storage + n;
  int sorted = 1;
  for (size_t i = 0; i < n; i++) {
    src[i].time = u_at_number(input, i);
    src[i].index = i;
    if (i && src[i - 1].time > src[i].time) {
      sorted = 0;
    }
  }
  for (size_t width = 1; !sorted && width < n; width *= 2) {
    for (size_t start = 0; start < n; start += 2 * width) {
      size_t mid = start + width < n ? start + width : n,
             end = mid + width < n ? mid + width : n;
      size_t a = start, b = mid;
      for (size_t i = start; i < end; i++) {
        if (b < end && (a == mid || src[b].time < src[a].time)) {
          dst[i] = src[b];
          b++;
        } else {
          dst[i] = src[a];
          a++;
        }
      }
    }
    FrameIndex *swap = src;
    src = dst;
    dst = swap;
  }
  for (size_t i = 0; i < n; i++) {
    u_push(order, zxv_number(src[i].index));
  }
  free(storage);
  return order;
}

static zx_value sort_keys(zx_value which, zx_value args) {
  zx_value input = u_at(args, 0), out = zxv_array(), order = u_at(args, 2);
  int stride = u_int(args, 1);
  if (zxv_as_number(which) == 0) {
    return key_order(input);
  } else {
    for (size_t i = 0; i < sample_count(order); i++) {
      for (int j = 0; j < stride; j++) {
        u_push(out, u_at(input, u_int(order, i) * stride + j));
      }
    }
  }
  return as_buffer(out, u_get(input, "constructor"));
}

#include "playback.h"
#include "clip_edit.h"

static zx_value motion_item(int kind, zx_value args) {
  zx_value a = u_at(args, 0), b = u_at(args, 1), d = u_at(args, 2), opt = u_at(args, 3);
  if (kind <= SLERP) {
    return interpolant(kind, a, b, d, opt);
  }
  if (kind <= STRING_KEY) {
    if (!sample_count(b)) {
      zxv_throw(zxv_string("KeyframeTrack requires at least one time"));
    }
    const char *types[] = {"",           "number", "vector", "color",
                           "quaternion", "bool",   "string"};
    zx_value timeType = u_get(motion_buffers, "float32"),
             valueType = kind >= BOOL_KEY ? u_get(motion_buffers, "array") : timeType;
    zx_value obj = zxv_record("name", a, "times", as_buffer(b, timeType), "values",
                              as_buffer(d, valueType), "TimeBufferType", timeType,
                              "ValueBufferType", valueType, "ValueTypeName",
                              zxv_string(types[kind - KEY]));
    u_number(obj, "DefaultInterpolation", kind >= BOOL_KEY ? 2300 : 2301);
    const char *names[] = {"getValueSize",
                           "getInterpolation",
                           "setInterpolation",
                           "shift",
                           "scale",
                           "trim",
                           "validate",
                           "clone",
                           "optimize"};
    motion_methods(obj, names, u_count(names), kind, track_op);
    u_set(obj, "InterpolantFactoryMethodDiscrete", u_bind(new_sampler, obj, STEP, 0));
    if (kind < BOOL_KEY) {
      u_set(obj, "InterpolantFactoryMethodLinear",
            u_bind(new_sampler, obj, kind == QUAT_KEY ? SLERP : LINEAR, 0));
      if (kind != QUAT_KEY) {
        u_set(obj, "InterpolantFactoryMethodSmooth",
              u_bind(new_sampler, obj, CUBIC, 0));
      }
    }
    zxv_method1(obj, "setInterpolation",
                u_is_undefined(opt) ? u_get(obj, "DefaultInterpolation") : opt);
    return obj;
  }
  if (kind == CLIP) {
    zx_value obj =
        zxv_record("name", u_is_undefined(a) ? zxv_string("") : a, "duration",
                   three_option(b, -1), "tracks", zxv_is_array(d) ? d : zxv_array(),
                   "blendMode", three_option(opt, 2500));
    u_set(obj, "uuid", three_uuid());
    u_set(obj, "userData", zxv_object());
    u_set(obj, "toJSON", zxv_bind(clip_data, obj));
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

zx_value three_motion(zx_value buffers) {
  motion_buffers = buffers;
  zx_value api = zxv_object();
  for (int i = 0; i <= ACTION; i++) {
    zx_value ctor = zxv_bind(build_motion, zxv_number(i));
    if (i == CLIP) {
      u_set(ctor, "CreateFromMorphTargetSequence",
            zxv_bind(morph_sequence, zxv_undefined()));
      u_set(ctor, "CreateClipsFromMorphTargetSequences",
            zxv_bind(morph_groups, zxv_undefined()));
      u_set(ctor, "parseAnimation", zxv_bind(bone_animation, zxv_undefined()));
      u_set(ctor, "parse", zxv_bind(read_clip, zxv_undefined()));
      u_set(ctor, "toJSON", zxv_bind(clip_data, zxv_undefined()));
      u_set(ctor, "findByName", zxv_bind(clip_by_name, zxv_undefined()));
    } else if (i == BINDING) {
      u_set(ctor, "Composite", zxv_bind(create_binding, zxv_undefined()));
      u_set(ctor, "create", zxv_bind(create_binding, zxv_undefined()));
      u_set(ctor, "parseTrackName", zxv_bind(binding_static, zxv_number(0)));
      u_set(ctor, "findNode", zxv_bind(binding_static, zxv_number(1)));
      u_set(ctor, "sanitizeNodeName", zxv_bind(binding_static, zxv_number(2)));
    } else if (i >= KEY && i <= STRING_KEY) {
      u_set(ctor, "toJSON", zxv_bind(track_data, zxv_undefined()));
    }
    u_set(api, motion_name(i), ctor);
  }
  u_set(api, "AnimationUtils",
        zxv_record("convertArray", zxv_bind(animation_buffer, zxv_boolean(0)),
                   "isTypedArray", zxv_bind(animation_buffer, zxv_boolean(1)),
                   "subclip", zxv_bind(subclip, zxv_undefined()), "makeClipAdditive",
                   zxv_bind(additive_clip, zxv_undefined()), "flattenJSON",
                   zxv_bind(flatten_keys, zxv_undefined()), "getKeyframeOrder",
                   zxv_bind(sort_keys, zxv_number(0)), "sortedArray",
                   zxv_bind(sort_keys, zxv_number(1))));
  return api;
}
