/* Audio graph control shared by all frontends. The host supplies a context with
 * the Web Audio node interface through AudioContext.setContext. These objects
 * issue the graph commands; decoding, mixing and output stay with the host. */
#include "core.h"
#include "world.h"

#define TIME_CONSTANT 0.01

enum { CONTEXT_GET, CONTEXT_SET };

static zx_value context_action(zx_value captures, zx_value args) {
  zx_value holder = u_at(captures, 0);
  if (u_int(captures, 1) == CONTEXT_SET) {
    u_set(holder, "_context", u_at(args, 0));
    return zxv_undefined();
  }
  zx_value context = u_get(holder, "_context");
  if (u_is_undefined(context)) {
    zxv_throw(zxv_string("AudioContext has no host context. Call setContext first"));
  }
  return context;
}

static zx_value current_time(zx_value node) {
  return u_get(u_get(node, "context"), "currentTime");
}

static void ramp(zx_value param, double value, zx_value end_time) {
  zxv_method2(param, "linearRampToValueAtTime", zxv_number(value), end_time);
}

static void ramp3(zx_value target, const char *x, const char *y, const char *z,
                  XYZ value, zx_value end_time) {
  ramp(u_get(target, x), value.x, end_time);
  ramp(u_get(target, y), value.y, end_time);
  ramp(u_get(target, z), value.z, end_time);
}

static int has_position_params(zx_value target) {
  zx_value param = u_get(target, "positionX");
  return !u_is_undefined(param) && !u_is_null(param);
}

enum {
  LISTENER_INPUT,
  LISTENER_REMOVE_FILTER,
  LISTENER_GET_FILTER,
  LISTENER_SET_FILTER,
  LISTENER_GET_VOLUME,
  LISTENER_SET_VOLUME,
  LISTENER_UPDATE
};

/* Seconds since the previous listener update. The first update reports zero. */
static double listener_delta(zx_value node) {
  double now = zxv_now(), delta = 0;
  if (!u_is_undefined(u_get(node, "_updatedAt"))) {
    delta = (now - u_num(node, "_updatedAt")) / 1000;
  }
  u_number(node, "_updatedAt", now);
  u_number(node, "timeDelta", delta);
  return delta;
}

static void update_listener(zx_value node) {
  zx_value context = u_get(node, "context"), listener = u_get(context, "listener");
  double delta = listener_delta(node), world[16];
  XYZ x, y, z;
  world_matrix(node, world);
  world_axes(world, &x, &y, &z);
  XYZ position = world_column(world, 3), forward = scale3(z, -1);
  if (has_position_params(listener)) {
    zx_value end_time = zxv_number(u_num(context, "currentTime") + delta);
    ramp3(listener, "positionX", "positionY", "positionZ", position, end_time);
    ramp3(listener, "forwardX", "forwardY", "forwardZ", forward, end_time);
    ramp3(listener, "upX", "upY", "upZ", y, end_time);
    return;
  }
  zxv_method3(listener, "setPosition", zxv_number(position.x), zxv_number(position.y),
              zxv_number(position.z));
  zxv_invoke(u_get(listener, "setOrientation"), zxv_number(forward.x),
             zxv_number(forward.y), zxv_number(forward.z), zxv_number(y.x),
             zxv_number(y.y), zxv_number(y.z));
}

static zx_value listener_action(zx_value captures, zx_value args) {
  zx_value node = u_at(captures, 0), context = u_get(node, "context"),
           gain = u_get(node, "gain"), filter = u_get(node, "filter"),
           destination = u_get(context, "destination");
  switch (u_int(captures, 1)) {
  case LISTENER_INPUT:
    return gain;
  case LISTENER_GET_FILTER:
    return filter;
  case LISTENER_GET_VOLUME:
    return u_get(u_get(gain, "gain"), "value");
  case LISTENER_SET_VOLUME:
    zxv_method3(u_get(gain, "gain"), "setTargetAtTime", u_at(args, 0),
                current_time(node), zxv_number(TIME_CONSTANT));
    return node;
  case LISTENER_REMOVE_FILTER:
    if (!u_is_null(filter)) {
      zxv_method1(gain, "disconnect", filter);
      zxv_method1(filter, "disconnect", destination);
      zxv_method1(gain, "connect", destination);
      u_set(node, "filter", zxv_null());
    }
    return node;
  case LISTENER_SET_FILTER:
    if (!u_is_null(filter)) {
      zxv_method1(gain, "disconnect", filter);
      zxv_method1(filter, "disconnect", destination);
    } else {
      zxv_method1(gain, "disconnect", destination);
    }
    filter = u_at(args, 0);
    u_set(node, "filter", filter);
    zxv_method1(gain, "connect", filter);
    zxv_method1(filter, "connect", destination);
    return node;
  case LISTENER_UPDATE:
    update_listener(node);
    return zxv_undefined();
  }
  return zxv_undefined();
}

static zx_value make_listener(zx_value api, zx_value args) {
  (void)args;
  zx_value node = zxv_call0(u_get(api, "Object3D"));
  zx_value context = zxv_method0(u_get(api, "AudioContext"), "getContext");
  zx_value gain = zxv_method0(context, "createGain");
  u_set(node, "type", zxv_string("AudioListener"));
  u_set(node, "context", context);
  u_set(node, "gain", gain);
  zxv_method1(gain, "connect", u_get(context, "destination"));
  u_set(node, "filter", zxv_null());
  u_number(node, "timeDelta", 0);
  const char *methods[] = {"getInput",         "removeFilter",    "getFilter",
                           "setFilter",        "getMasterVolume", "setMasterVolume",
                           "updateMatrixWorld"};
  for (int i = 0; i <= LISTENER_UPDATE; i++) {
    u_set(node, methods[i], u_bind(listener_action, node, i, 0));
  }
  return node;
}

enum {
  AUDIO_OUTPUT,
  AUDIO_NODE_SOURCE,
  AUDIO_ELEMENT_SOURCE,
  AUDIO_STREAM_SOURCE,
  AUDIO_SET_BUFFER,
  AUDIO_PLAY,
  AUDIO_PAUSE,
  AUDIO_STOP,
  AUDIO_CONNECT,
  AUDIO_DISCONNECT,
  AUDIO_GET_FILTERS,
  AUDIO_SET_FILTERS,
  AUDIO_SET_DETUNE,
  AUDIO_GET_DETUNE,
  AUDIO_GET_FILTER,
  AUDIO_SET_FILTER,
  AUDIO_SET_RATE,
  AUDIO_GET_RATE,
  AUDIO_ENDED,
  AUDIO_GET_LOOP,
  AUDIO_SET_LOOP,
  AUDIO_LOOP_START,
  AUDIO_LOOP_END,
  AUDIO_GET_VOLUME,
  AUDIO_SET_VOLUME,
  AUDIO_UPDATE,
  AUDIO_METHODS
};

static int is_positional(zx_value node) {
  return u_is_object(u_get(node, "panner"));
}

static zx_value audio_output(zx_value node) {
  return is_positional(node) ? u_get(node, "panner") : u_get(node, "gain");
}

static int is_playing(zx_value node) {
  return zxv_truth(u_get(node, "isPlaying"));
}

static int has_playback_control(zx_value node) {
  return zxv_truth(u_get(node, "hasPlaybackControl"));
}

static void link(zx_value from, zx_value to, int connect) {
  if (connect) {
    zxv_method1(from, "connect", to);
  } else {
    zxv_method1(from, "disconnect", to);
  }
}

/* Link source, filters and output in order, or unlink the same chain. */
static void link_chain(zx_value node, int connect) {
  zx_value source = u_get(node, "source"), filters = u_get(node, "filters"),
           output = audio_output(node);
  size_t count = u_length(filters);
  if (count) {
    link(source, u_at(filters, 0), connect);
    for (size_t i = 1; i < count; i++) {
      link(u_at(filters, i - 1), u_at(filters, i), connect);
    }
    link(u_at(filters, count - 1), output, connect);
  } else {
    link(source, output, connect);
  }
  if (is_positional(node)) {
    link(u_get(node, "panner"), u_get(node, "gain"), connect);
  }
}

static zx_value connect_audio(zx_value node) {
  link_chain(node, 1);
  u_set(node, "_connected", zxv_boolean(1));
  return node;
}

static zx_value disconnect_audio(zx_value node) {
  if (!zxv_truth(u_get(node, "_connected"))) {
    return zxv_undefined();
  }
  link_chain(node, 0);
  u_set(node, "_connected", zxv_boolean(0));
  return node;
}

static void retarget(zx_value node, const char *param, const char *field) {
  zxv_method3(u_get(u_get(node, "source"), param), "setTargetAtTime",
              u_get(node, field), current_time(node), zxv_number(TIME_CONSTANT));
}

static zx_value set_detune(zx_value node, zx_value value) {
  u_set(node, "detune", value);
  if (is_playing(node) && !u_is_undefined(u_get(u_get(node, "source"), "detune"))) {
    retarget(node, "detune", "detune");
  }
  return node;
}

static zx_value set_playback_rate(zx_value node, zx_value value) {
  if (!has_playback_control(node)) {
    return zxv_undefined();
  }
  u_set(node, "playbackRate", value);
  if (is_playing(node)) {
    retarget(node, "playbackRate", "playbackRate");
  }
  return node;
}

static zx_value play_audio(zx_value node, zx_value delay) {
  if (is_playing(node) || !has_playback_control(node)) {
    return zxv_undefined();
  }
  zx_value context = u_get(node, "context");
  double started = u_num(context, "currentTime") + u_value_number(delay);
  u_number(node, "_startedAt", started);
  zx_value source = zxv_method0(context, "createBufferSource");
  const char *copied[] = {"buffer", "loop", "loopStart", "loopEnd"};
  for (size_t i = 0; i < u_count(copied); i++) {
    u_set(source, copied[i], u_get(node, copied[i]));
  }
  u_set(source, "onended", u_get(node, "onEnded"));
  zxv_method3(source, "start", zxv_number(started),
              zxv_number(u_num(node, "_progress") + u_num(node, "offset")),
              u_get(node, "duration"));
  u_set(node, "isPlaying", zxv_boolean(1));
  u_set(node, "source", source);
  set_detune(node, u_get(node, "detune"));
  set_playback_rate(node, u_get(node, "playbackRate"));
  return connect_audio(node);
}

static zx_value pause_audio(zx_value node) {
  if (!has_playback_control(node)) {
    return zxv_undefined();
  }
  if (is_playing(node)) {
    double elapsed =
        u_num(u_get(node, "context"), "currentTime") - u_num(node, "_startedAt");
    double progress =
        u_num(node, "_progress") + fmax(elapsed, 0) * u_num(node, "playbackRate");
    if (zxv_truth(u_get(node, "loop"))) {
      zx_value duration = u_get(node, "duration");
      if (!zxv_truth(duration)) {
        duration = u_get(u_get(node, "buffer"), "duration");
      }
      progress = fmod(progress, u_value_number(duration));
    }
    u_number(node, "_progress", progress);
    zx_value source = u_get(node, "source");
    zxv_method0(source, "stop");
    u_set(source, "onended", zxv_null());
    u_set(node, "isPlaying", zxv_boolean(0));
  }
  return node;
}

static zx_value stop_audio(zx_value node, zx_value delay) {
  if (!has_playback_control(node)) {
    return zxv_undefined();
  }
  u_number(node, "_progress", 0);
  zx_value source = u_get(node, "source");
  if (!u_is_null(source)) {
    double when = u_num(u_get(node, "context"), "currentTime") + u_value_number(delay);
    zxv_method1(source, "stop", zxv_number(when));
    u_set(source, "onended", zxv_null());
  }
  u_set(node, "isPlaying", zxv_boolean(0));
  return node;
}

static zx_value set_filters(zx_value node, zx_value value) {
  zx_value filters = zxv_is_array(value) ? zxv_method0(value, "slice") : zxv_array();
  if (zxv_truth(u_get(node, "_connected"))) {
    disconnect_audio(node);
    u_set(node, "filters", filters);
    connect_audio(node);
  } else {
    u_set(node, "filters", filters);
  }
  return node;
}

static zx_value set_source(zx_value node, const char *type, zx_value source) {
  u_set(node, "hasPlaybackControl", zxv_boolean(0));
  u_set(node, "sourceType", zxv_string(type));
  u_set(node, "source", source);
  return connect_audio(node);
}

/* A positional source follows its object while it is audible. */
static void update_panner(zx_value node) {
  if (has_playback_control(node) && !is_playing(node)) {
    return;
  }
  zx_value panner = u_get(node, "panner"), context = u_get(node, "context");
  double world[16];
  XYZ x, y, z;
  world_matrix(node, world);
  world_axes(world, &x, &y, &z);
  XYZ position = world_column(world, 3);
  if (has_position_params(panner)) {
    double delta = u_num(u_get(node, "listener"), "timeDelta");
    zx_value end_time = zxv_number(u_num(context, "currentTime") + delta);
    ramp3(panner, "positionX", "positionY", "positionZ", position, end_time);
    ramp3(panner, "orientationX", "orientationY", "orientationZ", z, end_time);
    return;
  }
  zxv_method3(panner, "setPosition", zxv_number(position.x), zxv_number(position.y),
              zxv_number(position.z));
  zxv_method3(panner, "setOrientation", zxv_number(z.x), zxv_number(z.y),
              zxv_number(z.z));
}

static zx_value audio_action(zx_value captures, zx_value args) {
  zx_value node = u_at(captures, 0), value = u_at(args, 0),
           context = u_get(node, "context");
  switch (u_int(captures, 1)) {
  case AUDIO_OUTPUT:
    return audio_output(node);
  case AUDIO_NODE_SOURCE:
    return set_source(node, "audioNode", value);
  case AUDIO_ELEMENT_SOURCE:
    return set_source(node, "mediaNode",
                      zxv_method1(context, "createMediaElementSource", value));
  case AUDIO_STREAM_SOURCE:
    return set_source(node, "mediaStreamNode",
                      zxv_method1(context, "createMediaStreamSource", value));
  case AUDIO_SET_BUFFER:
    u_set(node, "buffer", value);
    u_set(node, "sourceType", zxv_string("buffer"));
    if (zxv_truth(u_get(node, "autoplay"))) {
      play_audio(node, zxv_number(0));
    }
    return node;
  case AUDIO_PLAY:
    return play_audio(node, value);
  case AUDIO_PAUSE:
    return pause_audio(node);
  case AUDIO_STOP:
    return stop_audio(node, value);
  case AUDIO_CONNECT:
    return connect_audio(node);
  case AUDIO_DISCONNECT:
    return disconnect_audio(node);
  case AUDIO_GET_FILTERS:
    return u_get(node, "filters");
  case AUDIO_SET_FILTERS:
    return set_filters(node, value);
  case AUDIO_SET_DETUNE:
    return set_detune(node, value);
  case AUDIO_GET_DETUNE:
    return u_get(node, "detune");
  case AUDIO_GET_FILTER:
    return u_at(u_get(node, "filters"), 0);
  case AUDIO_SET_FILTER:
    return set_filters(node, zxv_truth(value) ? zxv_list(value) : zxv_array());
  case AUDIO_SET_RATE:
    return set_playback_rate(node, value);
  case AUDIO_GET_RATE:
    return u_get(node, "playbackRate");
  case AUDIO_ENDED:
    u_set(node, "isPlaying", zxv_boolean(0));
    u_number(node, "_progress", 0);
    return zxv_undefined();
  case AUDIO_GET_LOOP:
    return has_playback_control(node) ? u_get(node, "loop") : zxv_boolean(0);
  case AUDIO_SET_LOOP:
    if (!has_playback_control(node)) {
      return zxv_undefined();
    }
    u_set(node, "loop", value);
    if (is_playing(node)) {
      u_set(u_get(node, "source"), "loop", value);
    }
    return node;
  case AUDIO_LOOP_START:
    u_set(node, "loopStart", value);
    return node;
  case AUDIO_LOOP_END:
    u_set(node, "loopEnd", value);
    return node;
  case AUDIO_GET_VOLUME:
    return u_get(u_get(u_get(node, "gain"), "gain"), "value");
  case AUDIO_SET_VOLUME:
    zxv_method3(u_get(u_get(node, "gain"), "gain"), "setTargetAtTime", value,
                current_time(node), zxv_number(TIME_CONSTANT));
    return node;
  case AUDIO_UPDATE:
    if (is_positional(node)) {
      update_panner(node);
    }
    return zxv_undefined();
  }
  return zxv_undefined();
}

enum {
  PANNER_GET_REF_DISTANCE,
  PANNER_SET_REF_DISTANCE,
  PANNER_GET_ROLLOFF,
  PANNER_SET_ROLLOFF,
  PANNER_GET_MODEL,
  PANNER_SET_MODEL,
  PANNER_GET_MAX_DISTANCE,
  PANNER_SET_MAX_DISTANCE,
  PANNER_SET_CONE,
  PANNER_METHODS
};

static zx_value panner_action(zx_value captures, zx_value args) {
  zx_value node = u_at(captures, 0), panner = u_get(node, "panner");
  int op = u_int(captures, 1);
  if (op == PANNER_SET_CONE) {
    u_set(panner, "coneInnerAngle", u_at(args, 0));
    u_set(panner, "coneOuterAngle", u_at(args, 1));
    u_set(panner, "coneOuterGain", u_at(args, 2));
    return node;
  }
  const char *fields[] = {"refDistance", "rolloffFactor", "distanceModel",
                          "maxDistance"};
  const char *field = fields[op / 2];
  if (op % 2 == 0) {
    return u_get(panner, field);
  }
  u_set(panner, field, u_at(args, 0));
  return node;
}

static zx_value make_audio(zx_value captures, zx_value args);

static zx_value audio_copy(zx_value cap, zx_value args) {
  zx_value dst = u_at(cap, 0), src = u_at(args, 0);
  zxv_call(u_at(cap, 1), args);
  // Playback nodes belong to their audio context. Only a reusable decoded
  // buffer can cross to a new source, and playing state stays with the owner.
  if (u_is(u_get(src, "sourceType"), "buffer")) {
    const char *keys[] = {
        "autoplay",  "buffer", "detune",   "loop",         "loopStart",
        "loopEnd",   "offset", "duration", "playbackRate", "hasPlaybackControl",
        "sourceType"};
    for (size_t i = 0; i < u_count(keys); i++) {
      u_set(dst, keys[i], u_get(src, keys[i]));
    }
    u_set(dst, "filters", zxv_method0(u_get(src, "filters"), "slice"));
  }
  return dst;
}

static zx_value audio_clone(zx_value cap, zx_value args) {
  zx_value src = u_at(cap, 0),
           copy = make_audio(u_at(cap, 1), zxv_list(u_get(src, "listener")));
  return zxv_method2(copy, "copy", src, u_at(args, 0));
}

static zx_value make_audio(zx_value captures, zx_value args) {
  zx_value api = u_at(captures, 0), listener = u_at(args, 0);
  int positional = u_int(captures, 1);
  zx_value node = zxv_call0(u_get(api, "Object3D")),
           context = u_get(listener, "context");
  zx_value gain = zxv_method0(context, "createGain");
  u_set(node, "copy", zxv_bind(audio_copy, zxv_list(node, u_get(node, "copy"))));
  u_set(node, "clone", zxv_bind(audio_clone, zxv_list(node, captures)));
  u_set(node, "type", zxv_string("Audio"));
  u_set(node, "listener", listener);
  u_set(node, "context", context);
  u_set(node, "gain", gain);
  zxv_method1(gain, "connect", zxv_method0(listener, "getInput"));
  u_set(node, "autoplay", zxv_boolean(0));
  u_set(node, "buffer", zxv_null());
  u_number(node, "detune", 0);
  u_set(node, "loop", zxv_boolean(0));
  u_number(node, "loopStart", 0);
  u_number(node, "loopEnd", 0);
  u_number(node, "offset", 0);
  u_set(node, "duration", zxv_undefined());
  u_number(node, "playbackRate", 1);
  u_set(node, "isPlaying", zxv_boolean(0));
  u_set(node, "hasPlaybackControl", zxv_boolean(1));
  u_set(node, "source", zxv_null());
  u_set(node, "sourceType", zxv_string("empty"));
  u_number(node, "_startedAt", 0);
  u_number(node, "_progress", 0);
  u_set(node, "_connected", zxv_boolean(0));
  u_set(node, "filters", zxv_array());
  const char *methods[] = {"getOutput",
                           "setNodeSource",
                           "setMediaElementSource",
                           "setMediaStreamSource",
                           "setBuffer",
                           "play",
                           "pause",
                           "stop",
                           "connect",
                           "disconnect",
                           "getFilters",
                           "setFilters",
                           "setDetune",
                           "getDetune",
                           "getFilter",
                           "setFilter",
                           "setPlaybackRate",
                           "getPlaybackRate",
                           "onEnded",
                           "getLoop",
                           "setLoop",
                           "setLoopStart",
                           "setLoopEnd",
                           "getVolume",
                           "setVolume",
                           "updateMatrixWorld"};
  for (int i = 0; i < AUDIO_METHODS; i++) {
    u_set(node, methods[i], u_bind(audio_action, node, i, 0));
  }
  if (!positional) {
    return node;
  }
  zx_value panner = zxv_method0(context, "createPanner");
  u_set(panner, "panningModel", zxv_string("HRTF"));
  zxv_method1(panner, "connect", gain);
  u_set(node, "panner", panner);
  const char *panning[] = {
      "getRefDistance",   "setRefDistance",   "getRolloffFactor",
      "setRolloffFactor", "getDistanceModel", "setDistanceModel",
      "getMaxDistance",   "setMaxDistance",   "setDirectionalCone"};
  for (int i = 0; i < PANNER_METHODS; i++) {
    u_set(node, panning[i], u_bind(panner_action, node, i, 0));
  }
  return node;
}

enum { ANALYSER_DATA, ANALYSER_AVERAGE };

static zx_value analyser_action(zx_value captures, zx_value args) {
  (void)args;
  zx_value self = u_at(captures, 0), data = u_get(self, "data");
  zxv_method1(u_get(self, "analyser"), "getByteFrequencyData", data);
  if (u_int(captures, 1) == ANALYSER_DATA) {
    return data;
  }
  double sum = 0;
  size_t count = u_length(data);
  for (size_t i = 0; i < count; i++) {
    sum += u_at_number(data, i);
  }
  return zxv_number(sum / count);
}

static zx_value make_analyser(zx_value api, zx_value args) {
  (void)api;
  zx_value audio = u_at(args, 0), size = three_option(u_at(args, 1), 2048);
  zx_value analyser = zxv_method0(u_get(audio, "context"), "createAnalyser");
  u_set(analyser, "fftSize", size);
  zx_value data = zxv_array();
  int bins = (int)u_num(analyser, "frequencyBinCount");
  for (int i = 0; i < bins; i++) {
    u_push(data, zxv_number(0));
  }
  zx_value self = zxv_record("analyser", analyser, "data", data);
  zxv_method1(zxv_method0(audio, "getOutput"), "connect", analyser);
  u_set(self, "getFrequencyData", u_bind(analyser_action, self, ANALYSER_DATA, 0));
  u_set(self, "getAverageFrequency",
        u_bind(analyser_action, self, ANALYSER_AVERAGE, 0));
  return self;
}

zx_value three_audio(zx_value api) {
  zx_value holder = zxv_object();
  u_set(holder, "getContext", u_bind(context_action, holder, CONTEXT_GET, 0));
  u_set(holder, "setContext", u_bind(context_action, holder, CONTEXT_SET, 0));
  zx_value scope =
      zxv_record("Object3D", u_get(api, "Object3D"), "AudioContext", holder);
  return zxv_record(
      "AudioContext", holder, "AudioListener", zxv_bind(make_listener, scope), "Audio",
      u_bind(make_audio, scope, 0, 0), "PositionalAudio",
      u_bind(make_audio, scope, 1, 0), "AudioAnalyser", zxv_bind(make_analyser, scope));
}
