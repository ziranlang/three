#ifndef THREE_CLIP_DATA_H
#define THREE_CLIP_DATA_H

/* AnimationClip and both loader paths share the r180 keyframe format. */
static zx_value flatten_keys(zx_value unused, zx_value args) {
  (void)unused;
  zx_value keys = u_at(args, 0), times = u_at(args, 1), values = u_at(args, 2),
           property = u_at(args, 3);
  for (size_t i = 0; i < u_length(keys); i++) {
    zx_value key = u_at(keys, i), value = zxv_get(key, property);
    if (u_is_undefined(value)) {
      continue;
    }
    u_push(times, u_get(key, "time"));
    if (zxv_is_array(value)) {
      for (size_t j = 0; j < u_length(value); j++) {
        u_push(values, u_at(value, j));
      }
    } else if (u_is_object(value) && u_is_function(u_get(value, "toArray"))) {
      zxv_method2(value, "toArray", values, zxv_number(u_length(values)));
    } else {
      u_push(values, value);
    }
  }
  return zxv_undefined();
}

static zx_value track_data(zx_value unused, zx_value args) {
  (void)unused;
  zx_value track = u_at(args, 0), method = zxv_method0(track, "getInterpolation");
  zx_value result = zxv_record("name", u_get(track, "name"), "times",
                               zxv_method0(u_get(track, "times"), "slice"), "values",
                               zxv_method0(u_get(track, "values"), "slice"));
  if (!zxv_equal(method, u_get(track, "DefaultInterpolation"))) {
    u_set(result, "interpolation", method);
  }
  u_set(result, "type", u_get(track, "ValueTypeName"));
  return result;
}

static zx_value clip_data(zx_value self, zx_value args) {
  zx_value clip = u_is_undefined(self) ? u_at(args, 0) : self;
  zx_value tracks = u_get(clip, "tracks"), items = zxv_array();
  for (size_t i = 0; i < u_length(tracks); i++) {
    u_push(items, track_data(zxv_undefined(), zxv_list(u_at(tracks, i))));
  }
  return zxv_record("name", u_get(clip, "name"), "duration", u_get(clip, "duration"),
                    "tracks", items, "uuid", u_get(clip, "uuid"), "blendMode",
                    u_get(clip, "blendMode"), "userData",
                    zxv_json_stringify(u_get(clip, "userData")));
}

static zx_value clip_metadata(zx_value encoded) {
  zx_value parsed = zxv_json_parse_safe(encoded);
  if (!zxv_truth(u_get(parsed, "ok"))) {
    zxv_throw(zxv_string("Invalid animation clip userData JSON"));
  }
  return u_get(parsed, "value");
}

static int track_kind(zx_value name) {
  if (!zxv_is_string(name)) {
    zxv_throw(zxv_string("Expected a keyframe track type"));
  }
  zx_value type = zxv_method0(name, "toLowerCase");
  if (u_is(type, "scalar") || u_is(type, "double") || u_is(type, "float") ||
      u_is(type, "number") || u_is(type, "integer")) {
    return SCALAR_KEY;
  }
  if (u_is(type, "vector") || u_is(type, "vector2") || u_is(type, "vector3") ||
      u_is(type, "vector4")) {
    return VECTOR_KEY;
  }
  if (u_is(type, "color")) {
    return COLOR_KEY;
  }
  if (u_is(type, "quaternion")) {
    return QUAT_KEY;
  }
  if (u_is(type, "bool") || u_is(type, "boolean")) {
    return BOOL_KEY;
  }
  if (u_is(type, "string")) {
    return STRING_KEY;
  }
  zxv_throw(zxv_string("Unknown keyframe type"));
  return -1;
}

static zx_value read_clip(zx_value unused, zx_value args) {
  (void)unused;
  zx_value json = u_at(args, 0), items = u_get(json, "tracks"), tracks = zxv_array();
  if (!zxv_is_array(items)) {
    zxv_throw(zxv_string("Expected animation tracks"));
  }
  double fps = u_num(json, "fps");
  for (size_t i = 0; i < u_length(items); i++) {
    zx_value t = u_at(items, i);
    int kind = track_kind(u_get(t, "type"));
    if (u_is_undefined(u_get(t, "times"))) {
      zx_value times = zxv_array(), values = zxv_array();
      flatten_keys(zxv_undefined(),
                   zxv_list(u_get(t, "keys"), times, values, zxv_string("value")));
      u_set(t, "times", times);
      u_set(t, "values", values);
    }
    zx_value track =
        motion_item(kind, zxv_list(u_get(t, "name"), u_get(t, "times"),
                                   u_get(t, "values"), u_get(t, "interpolation")));
    if (fps) {
      zxv_method1(track, "scale", zxv_number(1 / fps));
    }
    u_push(tracks, track);
  }
  zx_value clip =
      motion_item(CLIP, zxv_list(u_get(json, "name"), u_get(json, "duration"), tracks,
                                 u_get(json, "blendMode")));
  u_set(clip, "uuid", u_get(json, "uuid"));
  zx_value data = u_get(json, "userData");
  if (zxv_truth(data)) {
    u_set(clip, "userData", clip_metadata(data));
  }
  return clip;
}

static zx_value clip_by_name(zx_value unused, zx_value args) {
  (void)unused;
  zx_value obj = u_at(args, 0), clips = obj, name = u_at(args, 1);
  if (!zxv_is_array(obj)) {
    zx_value geometry = u_get(obj, "geometry");
    clips = zxv_truth(geometry) ? u_get(geometry, "animations") : zxv_undefined();
    if (!zxv_truth(clips)) {
      clips = u_get(obj, "animations");
    }
  }
  for (size_t i = 0; i < u_length(clips); i++) {
    zx_value clip = u_at(clips, i);
    if (zxv_equal(u_get(clip, "name"), name)) {
      return clip;
    }
  }
  return zxv_null();
}
#endif
