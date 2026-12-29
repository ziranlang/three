#ifndef THREE_CLIP_EDIT_H
#define THREE_CLIP_EDIT_H

static zx_value subclip(zx_value unused, zx_value args) {
  (void)unused;
  zx_value out = zxv_method0(u_at(args, 0), "clone"), tracks = u_get(out, "tracks"),
           kept = zxv_array();
  double first = u_at_number(args, 2), end = u_at_number(args, 3),
         fps = u_value_number(three_option(u_at(args, 4), 30)), origin = 0;
  u_set(out, "name", u_at(args, 1));
  for (size_t i = 0; i < u_length(tracks); i++) {
    zx_value track = u_at(tracks, i), times = u_get(track, "times"),
             values = u_get(track, "values"), ts = zxv_array(), vs = zxv_array();
    size_t stride = (size_t)u_value_number(zxv_method0(track, "getValueSize"));
    for (size_t j = 0; j < sample_count(times); j++) {
      double frame = u_at_number(times, j) * fps;
      if (frame < first || frame >= end) {
        continue;
      }
      u_push(ts, u_at(times, j));
      for (size_t c = 0; c < stride; c++) {
        u_push(vs, u_at(values, j * stride + c));
      }
    }
    if (!u_length(ts)) {
      continue;
    }
    if (!u_length(kept) || u_at_number(ts, 0) < origin) {
      origin = u_at_number(ts, 0);
    }
    u_set(track, "times", as_buffer(ts, u_get(track, "TimeBufferType")));
    u_set(track, "values", as_buffer(vs, u_get(track, "ValueBufferType")));
    u_push(kept, track);
  }
  for (size_t i = 0; i < u_length(kept); i++) {
    zxv_method1(u_at(kept, i), "shift", zxv_number(-origin));
  }
  u_set(out, "tracks", kept);
  zxv_method0(out, "resetDuration");
  return out;
}

static void relative_track(zx_value track, zx_value ref, double time, int rotation) {
  zx_value sample = zxv_method1(zxv_method0(ref, "createInterpolant"), "evaluate",
                                zxv_number(time)),
           values = u_get(track, "values");
  int stride = (int)u_value_number(zxv_method0(track, "getValueSize"));
  if (stride <= 0 || u_length(sample) < (size_t)stride || (rotation && stride != 4)) {
    return;
  }
  double inverse[4];
  if (rotation) {
    double norm = 0;
    for (int k = 0; k < 4; k++) {
      double x = u_at_number(sample, k);
      norm += x * x;
    }
    double scale = norm ? 1 / sqrt(norm) : 0;
    for (int k = 0; k < 4; k++) {
      inverse[k] = single_precision(u_at_number(sample, k) * scale * (k == 3 ? 1 : -1));
    }
    if (!norm) {
      inverse[3] = 1;
    }
  }
  for (int j = 0; j + stride <= (int)sample_count(values); j += stride) {
    if (rotation) {
      double right[4], product[4];
      for (int k = 0; k < 4; k++) {
        right[k] = u_at_number(values, j + k);
      }
      zx_quat_product(product, inverse, right);
      for (int k = 0; k < 4; k++) {
        write_index(values, j + k, zxv_number(single_precision(product[k])));
      }
    } else {
      for (int k = 0; k < stride; k++) {
        write_index(
            values, j + k,
            zxv_number(single_precision(u_at_number(values, j + k) -
                                        single_precision(u_at_number(sample, k)))));
      }
    }
  }
}

static zx_value additive_clip(zx_value unused, zx_value args) {
  (void)unused;
  zx_value clip = u_at(args, 0), tracks = u_get(clip, "tracks"), ref = u_at(args, 2),
           refs = u_get(u_is_undefined(ref) ? clip : ref, "tracks");
  double fps = u_value_number(three_option(u_at(args, 3), 30));
  double time = u_value_number(three_option(u_at(args, 1), 0)) / (fps > 0 ? fps : 30);
  for (size_t i = 0; i < u_length(refs); i++) {
    zx_value src = u_at(refs, i), type = u_get(src, "ValueTypeName");
    if (u_is(type, "bool") || u_is(type, "string")) {
      continue;
    }
    for (size_t j = 0; j < u_length(tracks); j++) {
      zx_value dst = u_at(tracks, j);
      if (zxv_equal(type, u_get(dst, "ValueTypeName")) &&
          zxv_equal(u_get(src, "name"), u_get(dst, "name"))) {
        relative_track(dst, src, time, u_is(type, "quaternion"));
        break;
      }
    }
  }
  u_number(clip, "blendMode", 2501);
  return clip;
}

static zx_value morph_sequence(zx_value unused, zx_value args) {
  (void)unused;
  zx_value targets = u_at(args, 1), tracks = zxv_array();
  int n = (int)u_length(targets);
  for (int i = 0; i < n; i++) {
    zx_value times =
        zxv_list(zxv_number((i + n - 1) % n), zxv_number(i), zxv_number((i + 1) % n));
    zx_value order = key_order(times), ts = zxv_array(), vs = zxv_array();
    for (int j = 0; j < 3; j++) {
      int k = u_int(order, j);
      u_push(ts, u_at(times, k));
      u_push(vs, zxv_number(k == 1));
    }
    if (!zxv_truth(u_at(args, 3)) && !u_at_number(ts, 0)) {
      u_push(ts, zxv_number(n));
      u_push(vs, u_at(vs, 0));
    }
    zx_value path = zxv_concat(zxv_concat(zxv_string(".morphTargetInfluences["),
                                          u_get(u_at(targets, i), "name")),
                               zxv_string("]"));
    zx_value track = motion_item(SCALAR_KEY, zxv_list(path, ts, vs));
    u_push(tracks, zxv_method1(track, "scale", zxv_number(1 / u_at_number(args, 2))));
  }
  return motion_item(CLIP, zxv_list(u_at(args, 0), zxv_number(-1), tracks));
}

static zx_value morph_groups(zx_value unused, zx_value args) {
  (void)unused;
  zx_value targets = u_at(args, 0), groups = zxv_object(), clips = zxv_array();
  for (size_t i = 0; i < u_length(targets); i++) {
    zx_value item = u_at(targets, i), name = u_get(item, "name");
    size_t n = u_length(name), cut = n;
    while (cut && u_code(name, cut - 1) >= '0' && u_code(name, cut - 1) <= '9') {
      cut--;
    }
    if (cut == n) {
      continue;
    }
    int valid = 1;
    for (size_t j = 0; j < cut; j++) {
      unsigned c = u_code(name, j);
      if (!(c == '-' || c == '_' || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9'))) {
        valid = 0;
      }
    }
    if (!valid) {
      continue;
    }
    zx_value prefix = zxv_units(name, 0, cut), group = zxv_get(groups, prefix);
    if (!zxv_is_array(group)) {
      group = zxv_array();
      zxv_set(groups, prefix, group);
    }
    u_push(group, item);
  }
  zx_value names = zxv_keys(groups);
  for (size_t i = 0; i < u_length(names); i++) {
    zx_value name = u_at(names, i);
    u_push(clips, morph_sequence(unused, zxv_list(name, zxv_get(groups, name),
                                                  u_at(args, 1), u_at(args, 2))));
  }
  return clips;
}

static zx_value bone_animation(zx_value unused, zx_value args) {
  zx_value data = u_at(args, 0), bones = u_at(args, 1), tracks = zxv_array();
  if (!u_is_object(data)) {
    return zxv_null();
  }
  zx_value hierarchy = u_get(data, "hierarchy");
  const char *fields[] = {"pos", "rot", "scl"},
             *suffix[] = {"].position", "].quaternion", "].scale"};
  for (size_t i = 0; i < u_length(hierarchy); i++) {
    zx_value keys = u_get(u_at(hierarchy, i), "keys");
    if (!u_length(keys)) {
      continue;
    }
    zx_value base = zxv_concat(zxv_string(".bones["), u_get(u_at(bones, i), "name"));
    for (int j = 0; j < 3; j++) {
      zx_value ts = zxv_array(), vs = zxv_array();
      flatten_keys(unused, zxv_list(keys, ts, vs, zxv_string(fields[j])));
      if (u_length(ts)) {
        u_push(tracks,
               motion_item(j == 1 ? QUAT_KEY : VECTOR_KEY,
                           zxv_list(zxv_concat(base, zxv_string(suffix[j])), ts, vs)));
      }
    }
  }
  if (!u_length(tracks)) {
    return zxv_null();
  }
  zx_value name = u_get(data, "name"), duration = u_get(data, "length");
  return motion_item(CLIP, zxv_list(zxv_truth(name) ? name : zxv_string("default"),
                                    zxv_truth(duration) ? duration : zxv_number(-1),
                                    tracks, u_get(data, "blendMode")));
}
#endif
