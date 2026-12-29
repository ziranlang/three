#include "core.h"

enum { CLOCK_START, CLOCK_STOP, CLOCK_ELAPSED, CLOCK_DELTA };

static zx_value clock_action(zx_value captures, zx_value args) {
  (void)args;
  zx_value obj = u_at(captures, 0);
  int action = u_int(captures, 1), running = zxv_truth(u_get(obj, "running"));
  double now = zxv_now(), delta = 0;
  if (action == CLOCK_START || (!running && zxv_truth(u_get(obj, "autoStart")))) {
    u_number(obj, "startTime", now);
    u_number(obj, "oldTime", now);
    u_number(obj, "elapsedTime", 0);
    u_set(obj, "running", zxv_boolean(1));
  } else if (running) {
    delta = (now - u_num(obj, "oldTime")) / 1000;
    u_number(obj, "oldTime", now);
    u_number(obj, "elapsedTime", u_num(obj, "elapsedTime") + delta);
  }
  if (action == CLOCK_STOP) {
    u_set(obj, "running", zxv_boolean(0));
    u_set(obj, "autoStart", zxv_boolean(0));
  }
  if (action == CLOCK_ELAPSED) {
    return u_get(obj, "elapsedTime");
  }
  if (action == CLOCK_DELTA) {
    return zxv_number(delta);
  }
  return zxv_undefined();
}

enum {
  TIMER_UPDATE,
  TIMER_RESET,
  TIMER_SCALE,
  TIMER_SET_SCALE,
  TIMER_DELTA,
  TIMER_ELAPSED
};

static zx_value timer_visibility(zx_value obj, zx_value args) {
  (void)args;
  if (zxv_equal(u_get(u_get(obj, "_document"), "hidden"), zxv_boolean(0))) {
    zxv_method0(obj, "reset");
  }
  return zxv_undefined();
}

static zx_value timer_connection(zx_value obj, zx_value args) {
  zx_value doc = u_get(obj, "_document"),
           handler = u_get(obj, "_pageVisibilityHandler");
  if (u_is_function(handler)) {
    zxv_method2(doc, "removeEventListener", zxv_string("visibilitychange"), handler);
  }
  doc = u_at(args, 0);
  u_set(obj, "_document", u_is_object(doc) ? doc : zxv_null());
  u_set(obj, "_pageVisibilityHandler", zxv_null());
  if (u_is_object(doc) && !u_is_undefined(u_get(doc, "hidden"))) {
    handler = zxv_bind(timer_visibility, obj);
    u_set(obj, "_pageVisibilityHandler", handler);
    zxv_call3(u_get(doc, "addEventListener"), zxv_string("visibilitychange"), handler,
              zxv_boolean(0));
  }
  return zxv_undefined();
}

static zx_value timer_action(zx_value captures, zx_value args) {
  zx_value obj = u_at(captures, 0);
  int action = u_int(captures, 1);
  if (action == TIMER_UPDATE && u_is_function(u_get(obj, "_pageVisibilityHandler")) &&
      zxv_truth(u_get(u_get(obj, "_document"), "hidden"))) {
    u_number(obj, "_delta", 0);
    return obj;
  }
  if (action == TIMER_SCALE) {
    return u_get(obj, "_timescale");
  }
  if (action == TIMER_DELTA) {
    return zxv_number(u_num(obj, "_delta") / 1000);
  }
  if (action == TIMER_ELAPSED) {
    return zxv_number(u_num(obj, "_elapsed") / 1000);
  }
  if (action == TIMER_SET_SCALE) {
    u_set(obj, "_timescale", u_at(args, 0));
  } else {
    double now = action == TIMER_RESET || u_is_undefined(u_at(args, 0))
                     ? zxv_now()
                     : u_at_number(args, 0);
    double elapsed = now - u_num(obj, "_startTime");
    if (action == TIMER_UPDATE) {
      double delta = (elapsed - u_num(obj, "_currentTime")) * u_num(obj, "_timescale");
      u_number(obj, "_delta", delta);
      u_number(obj, "_elapsed", u_num(obj, "_elapsed") + delta);
    }
    u_number(obj, "_currentTime", elapsed);
  }
  return obj;
}

static zx_value make_core(zx_value kind, zx_value args) {
  int which = (int)zxv_as_number(kind);
  if (which == 0) {
    return attach_events(zxv_object());
  }
  if (which == 1) {
    return make_layers();
  }
  if (which == 2) {
    zx_value obj = zxv_record(
        "autoStart",
        zxv_boolean(u_is_undefined(u_at(args, 0)) || zxv_truth(u_at(args, 0))),
        "running", zxv_boolean(0), "startTime", zxv_number(0), "oldTime", zxv_number(0),
        "elapsedTime", zxv_number(0));
    const char *methods[] = {"start", "stop", "getElapsedTime", "getDelta"};
    for (int i = 0; i < 4; i++) {
      u_set(obj, methods[i], u_bind(clock_action, obj, i, 0));
    }
    return obj;
  }
  zx_value obj = zxv_record("_timescale", zxv_number(1), "_startTime",
                            zxv_number(zxv_now()), "_currentTime", zxv_number(0),
                            "_delta", zxv_number(0), "_elapsed", zxv_number(0));
  u_set(obj, "connect", zxv_bind(timer_connection, obj));
  u_set(obj, "disconnect", zxv_bind(timer_connection, obj));
  u_set(obj, "dispose", zxv_bind(timer_connection, obj));
  const char *methods[] = {"update",       "reset",    "getTimescale",
                           "setTimescale", "getDelta", "getElapsed"};
  for (int i = 0; i < 6; i++) {
    u_set(obj, methods[i], u_bind(timer_action, obj, i, 0));
  }
  return obj;
}

zx_value three_core(void) {
  const char *names[] = {"EventDispatcher", "Layers", "Clock", "Timer"};
  zx_value api = zxv_object();
  for (int i = 0; i < 4; i++) {
    u_set(api, names[i], zxv_bind(make_core, zxv_number(i)));
  }
  return api;
}
