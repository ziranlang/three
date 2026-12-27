#ifndef THREE_ACTION_CONTROLS_H
#define THREE_ACTION_CONTROLS_H

/* Control tracks use mixer time. Like r180's Float32Array tracks, the endpoints
 * and evaluated factor round to single precision, but mixer time stays double. */
static void schedule_control(zx_value self, const char *key, double duration, double a,
                             double b) {
  double now = u_num(u_get(self, "_mixer"), "time");
  zx_value times = floats(zxv_list(zxv_number(now), zxv_number(now + duration)));
  zx_value values = floats(zxv_list(zxv_number(a), zxv_number(b)));
  u_set(self, key, interpolant(LINEAR, times, values, zxv_number(1), zxv_array()));
}

static double effective_value(zx_value self, double now, int warp) {
  const char *key = warp ? "_warp" : "_fade";
  int active =
      warp ? !zxv_truth(u_get(self, "paused")) : zxv_truth(u_get(self, "enabled"));
  double value = active ? u_num(self, warp ? "timeScale" : "weight") : 0;
  zx_value control = u_get(self, key);
  if (active && u_is_object(control)) {
    double factor = single_precision(
        u_at_number(zxv_method1(control, "evaluate", zxv_number(now)), 0));
    value *= factor;
    if (now > u_at_number(u_get(control, "parameterPositions"), 1)) {
      u_set(self, key, zxv_null());
      if (warp && value == 0) {
        u_set(self, "paused", zxv_boolean(1));
      } else if (warp) {
        u_number(self, "timeScale", value);
      } else if (!factor) {
        u_set(self, "enabled", zxv_boolean(0));
      }
    }
  }
  u_number(self, warp ? "_effectiveTimeScale" : "_effectiveWeight", value);
  return value;
}

enum {
  START_AT,
  SYNC_WITH,
  FADE_IN,
  FADE_OUT,
  FADE_FROM,
  FADE_TO,
  STOP_FADING,
  WARP,
  HALT,
  STOP_WARPING
};

static zx_value control_action(zx_value cap, zx_value args) {
  zx_value self = u_at(cap, 0), a = u_at(args, 0), b = u_at(args, 1), c = u_at(args, 2);
  int op = u_int(cap, 1);
  switch (op) {
  case START_AT:
    u_set(self, "_startTime", a);
    break;
  case SYNC_WITH:
    u_set(self, "time", u_get(a, "time"));
    u_set(self, "timeScale", u_get(a, "timeScale"));
    u_set(self, "_warp", zxv_null());
    break;
  case FADE_IN:
  case FADE_OUT:
    schedule_control(self, "_fade", u_value_number(a), op == FADE_OUT, op == FADE_IN);
    break;
  case FADE_FROM:
    zxv_method1(a, "fadeOut", b);
    zxv_method1(self, "fadeIn", b);
    if (zxv_truth(c)) {
      double out = u_num(u_get(a, "_clip"), "duration"),
             in = u_num(u_get(self, "_clip"), "duration");
      zxv_method3(a, "warp", zxv_number(1), zxv_number(out / in), b);
      zxv_method3(self, "warp", zxv_number(in / out), zxv_number(1), b);
    }
    break;
  case FADE_TO:
    return zxv_method3(a, "crossFadeFrom", self, b, c);
  case STOP_FADING:
    u_set(self, "_fade", zxv_null());
    break;
  case WARP: {
    double scale = u_num(self, "timeScale");
    schedule_control(self, "_warp", u_value_number(c), u_value_number(a) / scale,
                     u_value_number(b) / scale);
    break;
  }
  case HALT:
    return zxv_method3(self, "warp", u_get(self, "_effectiveTimeScale"), zxv_number(0),
                       a);
  case STOP_WARPING:
    u_set(self, "_warp", zxv_null());
    break;
  }
  return self;
}

static void action_controls(zx_value obj) {
  const char *controls[] = {"startAt",       "syncWith",    "fadeIn",     "fadeOut",
                            "crossFadeFrom", "crossFadeTo", "stopFading", "warp",
                            "halt",          "stopWarping"};
  motion_methods(obj, controls, u_count(controls), ACTION, control_action);
  u_set(obj, "_startTime", zxv_null());
  u_set(obj, "_warp", zxv_null());
  u_set(obj, "_fade", zxv_null());
  u_number(obj, "_effectiveTimeScale", 1);
  u_number(obj, "_effectiveWeight", 1);
}
#endif
