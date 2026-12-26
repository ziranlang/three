#ifndef THREE_PLAYBACK_H
#define THREE_PLAYBACK_H

/* Bind clip paths to mutable scene values. The binding keeps a reference to
 * its target so a running clip need not parse a path on every frame. */
static zx_value binding_node(zx_value obj, zx_value name) {
  if (zxv_equal(u_get(obj, "name"), name) || zxv_equal(u_get(obj, "uuid"), name)) {
    return obj;
  }
  zx_value children = u_get(obj, "children");
  for (size_t i = 0; i < u_length(children); i++) {
    zx_value node = binding_node(u_at(children, i), name);
    if (u_is_object(node)) {
      return node;
    }
  }
  return zxv_null();
}

static void bind_path(zx_value obj) {
  zx_value root = u_get(obj, "rootNode"), path = u_get(obj, "path"),
           keys = zxv_method1(path, "split", zxv_string("."));
  int n = (int)u_length(keys), i = 0;
  if (n > 1) {
    zx_value first = u_at(keys, 0);
    if (u_length(first)) {
      root = binding_node(root, first);
    }
    i++;
  }
  for (; i < n - 1; i++) {
    root = zxv_get(root, u_at(keys, i));
  }
  zx_value key = u_at(keys, n - 1);
  int bracket = (int)zxv_as_number(zxv_method1(key, "indexOf", zxv_string("[")));
  if (bracket >= 0) {
    root = zxv_get(root, zxv_method2(key, "slice", zxv_number(0), zxv_number(bracket)));
    key = zxv_method2(key, "slice", zxv_number(bracket + 1), zxv_number(-1));
  }
  if (!u_is_object(root) && !zxv_is_array(root)) {
    zxv_throw(zxv_string("Cannot find animation binding target"));
  }
  u_set(obj, "_target", root);
  u_set(obj, "_key", key);
}

static zx_value binding_op(zx_value cap, zx_value args) {
  zx_value obj = u_at(cap, 0), buf = u_at(args, 0);
  int op = u_int(cap, 1), offset = u_int(args, 1);
  if (op == 3) {
    u_set(obj, "_target", zxv_null());
    return zxv_undefined();
  }
  if (!zxv_truth(u_get(obj, "_target"))) {
    bind_path(obj);
  }
  if (op == 2) {
    return zxv_undefined();
  }
  zx_value target = u_get(obj, "_target"), key = u_get(obj, "_key"),
           v = zxv_get(target, key);
  if (u_is_object(v) && u_is_function(u_get(v, op ? "fromArray" : "toArray"))) {
    zxv_call2(u_get(v, op ? "fromArray" : "toArray"), buf, zxv_number(offset));
  } else if (zxv_is_array(v)) {
    for (int i = 0; i < (int)u_length(v); i++) {
      if (op) {
        write_index(v, i, u_at(buf, i + offset));
      } else {
        write_index(buf, i + offset, u_at(v, i));
      }
    }
  } else if (op) {
    zxv_set(target, key, u_at(buf, offset));
  } else {
    write_index(buf, offset, v);
  }
  return zxv_undefined();
}

static void blend_values(zx_value obj, int dest, int src, double t) {
  zx_value buf = u_get(obj, "buffer"), type = u_get(obj, "_type");
  int size = (int)u_num(obj, "valueSize");
  if (u_is(type, "quaternion") && t > 0 && t < 1) {
    blend_quaternion(buf, dest, buf, dest, buf, src, t);
    return;
  }
  for (int j = 0; j < size; j++) {
    zx_value value = u_at(buf, src + j);
    if (u_is(type, "bool") || u_is(type, "string")) {
      if (t < .5) {
        continue;
      }
    } else if (t != 1) {
      value = zxv_number(u_at_number(buf, dest + j) * (1 - t) +
                         u_at_number(buf, src + j) * t);
    }
    write_index(buf, dest + j, value);
  }
}

static zx_value property_op(zx_value cap, zx_value args) {
  zx_value obj = u_at(cap, 0), buf = u_get(obj, "buffer"),
           binding = u_get(obj, "binding");
  int op = u_int(cap, 1), size = (int)u_num(obj, "valueSize"),
      offset = (u_int(args, 0) + 1) * size;
  double total = u_num(obj, "cumulativeWeight");
  if (!op) {
    zxv_call2(u_get(binding, "getValue"), buf, zxv_number(size * 3));
    blend_values(obj, size, size * 3, 1);
    blend_values(obj, size * 2, size * 3, 1);
    u_number(obj, "cumulativeWeight", 0);
  }
  if (op == 1) {
    zxv_call2(u_get(binding, "setValue"), buf, zxv_number(size * 3));
  }
  if (op == 2) {
    double weight = u_at_number(args, 1);
    if (weight > 0) {
      blend_values(obj, offset, 0, weight / (weight + total));
      u_number(obj, "cumulativeWeight", weight + total);
    }
  }
  if (op == 3) {
    if (total < 1) {
      blend_values(obj, offset, size * 3, 1 - total);
    }
    zxv_call2(u_get(binding, "setValue"), buf, zxv_number(offset));
    u_number(obj, "cumulativeWeight", 0);
  }
  return zxv_undefined();
}

/* The front of the group holds cached objects, followed by active objects.
 * Keep a UUID index so activation and removal move only the boundary item. */
static void group_put(zx_value objects, zx_value indices, int slot, zx_value item) {
  write_index(objects, slot, item);
  zxv_set(indices, u_get(item, "uuid"), zxv_number(slot));
}

static zx_value group_op(zx_value cap, zx_value args) {
  zx_value self = u_at(cap, 0), objects = u_get(self, "_objects"),
           indices = u_get(self, "_indicesByUUID");
  int op = u_int(cap, 1), cached = (int)u_num(self, "nCachedObjects_");
  for (size_t i = 0; i < u_length(args); i++) {
    zx_value item = u_at(args, i), id = u_get(item, "uuid"),
             index = zxv_get(indices, id);
    if (u_is_undefined(index)) {
      if (op == 0) {
        group_put(objects, indices, (int)u_length(objects), item);
      }
      continue;
    }
    int slot = (int)zxv_as_number(index);
    if (op == 0 && slot < cached) {
      --cached;
      group_put(objects, indices, slot, u_at(objects, cached));
      group_put(objects, indices, cached, item);
    } else if (op == 1 && slot >= cached) {
      group_put(objects, indices, slot, u_at(objects, cached));
      group_put(objects, indices, cached, item);
      cached++;
    } else if (op == 2) {
      zxv_delete_property(indices, id);
      int last = (int)u_length(objects) - 1;
      if (slot < cached) {
        --cached;
        group_put(objects, indices, slot, u_at(objects, cached));
        group_put(objects, indices, cached, u_at(objects, last));
      } else if (last > 0) {
        /* r180 also indexes the last active object when it is itself
         * the item being uncached. This affects a later add of that UUID. */
        group_put(objects, indices, slot, u_at(objects, last));
      }
      zxv_method0(objects, "pop");
    }
  }
  u_number(self, "nCachedObjects_", cached);
  zx_value stats = u_get(u_get(self, "stats"), "objects");
  u_number(stats, "total", u_length(objects));
  u_number(stats, "inUse", (double)u_length(objects) - cached);
  return zxv_undefined();
}

static zx_value action_root(zx_value action) {
  zx_value root = u_get(action, "_localRoot");
  return u_is_object(root) ? root : u_get(u_get(action, "_mixer"), "_root");
}

static void action_stop(zx_value action) {
  zx_value properties = u_get(action, "_bindings");
  for (size_t i = 0; i < u_length(properties); i++) {
    zx_value mix = u_at(properties, i);
    double uses = u_num(mix, "useCount");
    if (uses <= 1) {
      zxv_call0(u_get(mix, "restoreOriginalState"));
    }
    u_number(mix, "useCount", fmax(0, uses - 1));
  }
  u_set(action, "_bindings", zxv_array());
  u_set(action, "_playing", zxv_boolean(0));
}

static void action_start(zx_value action) {
  if (zxv_truth(u_get(action, "_playing"))) {
    return;
  }
  zx_value mixer = u_get(action, "_mixer"), properties = u_get(mixer, "_properties"),
           actions = u_get(mixer, "_actions"),
           tracks = u_get(u_get(action, "_clip"), "tracks"), root = action_root(action),
           bindings = u_get(action, "_bindings"), samples = zxv_array();
  if (three_index(actions, action) < 0) {
    u_push(actions, action);
  }
  for (size_t i = 0; i < u_length(tracks); i++) {
    zx_value track = u_at(tracks, i), path = u_get(track, "name"), mix = zxv_null();
    for (size_t j = 0; j < u_length(properties); j++) {
      zx_value item = u_at(properties, j), binding = u_get(item, "binding");
      if (zxv_equal(u_get(binding, "rootNode"), root) &&
          zxv_equal(u_get(binding, "path"), path)) {
        mix = item;
        break;
      }
    }
    if (u_is_null(mix)) {
      zx_value binding = motion_item(BINDING, zxv_list(root, path));
      mix = motion_item(PROPERTY_MIXER,
                        zxv_list(binding, u_get(track, "ValueTypeName"),
                                 zxv_call0(u_get(track, "getValueSize"))));
      u_push(properties, mix);
    }
    if (!u_num(mix, "useCount")) {
      zxv_call0(u_get(mix, "saveOriginalState"));
    }
    u_number(mix, "useCount", 1 + u_num(mix, "useCount"));
    u_push(bindings, mix);
    u_push(samples, zxv_call1(u_get(track, "createInterpolant"), u_get(mix, "buffer")));
  }
  u_set(action, "_samples", samples);
  u_set(action, "_playing", zxv_boolean(1));
}

static zx_value action_op(zx_value cap, zx_value args) {
  zx_value self = u_at(cap, 0), arg = u_at(args, 0);
  int op = u_int(cap, 1);
  if (op == 0) {
    action_start(self);
  }
  if (op == 1) {
    action_stop(self);
  }
  if (op == 1 || op == 2) {
    u_number(self, "time", 0);
    u_number(self, "_cycles", 0);
    u_set(self, "enabled", zxv_boolean(1));
    u_set(self, "paused", zxv_boolean(0));
  }
  if (op == 3) {
    return zxv_boolean(
        zxv_truth(u_get(self, "_playing")) && !zxv_truth(u_get(self, "paused")) &&
        zxv_truth(u_get(self, "enabled")) && u_num(self, "timeScale") != 0);
  }
  if (op == 4) {
    return u_get(self, "_playing");
  }
  if (op == 5) {
    u_set(self, "loop", arg);
    u_set(self, "repetitions", u_at(args, 1));
  }
  if (op == 6) {
    u_set(self, "weight", arg);
  }
  if (op == 7) {
    return zxv_truth(u_get(self, "enabled")) ? u_get(self, "weight") : zxv_number(0);
  }
  if (op == 8) {
    u_set(self, "timeScale", arg);
  }
  if (op == 9) {
    return zxv_truth(u_get(self, "paused")) ? zxv_number(0) : u_get(self, "timeScale");
  }
  if (op == 10) {
    u_number(self, "timeScale",
             u_num(u_get(self, "_clip"), "duration") / u_value_number(arg));
  }
  if (op == 11) {
    return u_get(self, "_mixer");
  }
  if (op == 12) {
    return u_get(self, "_clip");
  }
  if (op == 13) {
    return action_root(self);
  }
  return self;
}

static void tick(zx_value action, double delta) {
  if (!zxv_truth(u_get(action, "_playing")) || !zxv_truth(u_get(action, "enabled"))) {
    return;
  }
  zx_value mixer = u_get(action, "_mixer"), clip = u_get(action, "_clip"),
           samples = u_get(action, "_samples"), bindings = u_get(action, "_bindings");
  double time = u_num(action, "time"), duration = u_num(clip, "duration"),
         cycles = u_num(action, "_cycles");
  int loop = (int)u_num(action, "loop");
  if (!zxv_truth(u_get(action, "paused"))) {
    time += delta * u_num(action, "timeScale");
    if (duration > 0 && (time >= duration || time < 0)) {
      double turns = floor(time / duration);
      cycles += fabs(turns);
      u_number(action, "_cycles", cycles);
      if (loop == 2200 || cycles >= u_num(action, "repetitions")) {
        time = time < 0 ? 0 : duration;
        if (zxv_truth(u_get(action, "clampWhenFinished"))) {
          u_set(action, "paused", zxv_boolean(1));
        } else {
          u_set(action, "enabled", zxv_boolean(0));
        }
        zxv_call1(u_get(mixer, "dispatchEvent"),
                  zxv_record("type", zxv_string("finished"), "action", action,
                             "direction", zxv_number(delta < 0 ? -1 : 1)));
      } else {
        time -= turns * duration;
        zxv_call1(u_get(mixer, "dispatchEvent"),
                  zxv_record("type", zxv_string("loop"), "action", action, "loopDelta",
                             zxv_number(turns)));
      }
    }
    u_number(action, "time", time);
  }
  if (loop == 2202 && fmod(cycles, 2) == 1) {
    time = duration - time;
  }
  if (!zxv_truth(u_get(action, "enabled"))) {
    return;
  }
  for (size_t i = 0; i < u_length(samples); i++) {
    zxv_call1(u_get(u_at(samples, i), "evaluate"), zxv_number(time));
    zxv_call2(u_get(u_at(bindings, i), "accumulate"), zxv_number(0),
              u_get(action, "weight"));
  }
}

static zx_value mixer_op(zx_value cap, zx_value args) {
  zx_value self = u_at(cap, 0), arg = u_at(args, 0), actions = u_get(self, "_actions"),
           props = u_get(self, "_properties"), root = u_at(args, 1);
  int op = u_int(cap, 1);
  if (op <= 1) {
    if (!u_is_object(root)) {
      root = u_get(self, "_root");
    }
    for (size_t i = 0; i < u_length(actions); i++) {
      zx_value action = u_at(actions, i), clip = u_get(action, "_clip");
      if ((zxv_equal(arg, clip) || zxv_equal(arg, u_get(clip, "name"))) &&
          zxv_equal(root, action_root(action))) {
        return action;
      }
    }
    if (op == 1 || !u_is_object(arg)) {
      return zxv_null();
    }
    zx_value action = motion_item(ACTION, zxv_list(self, arg, root));
    u_push(actions, action);
    return action;
  }
  if (op == 2) {
    return u_get(self, "_root");
  }
  if (op == 3) {
    for (size_t i = 0; i < u_length(actions); i++) {
      zxv_call0(u_get(u_at(actions, i), "stop"));
    }
    return self;
  }
  double delta = u_value_number(arg) * u_num(self, "timeScale");
  if (op == 5) {
    u_number(self, "time", 0);
    for (size_t i = 0; i < u_length(actions); i++) {
      u_number(u_at(actions, i), "time", 0);
      u_number(u_at(actions, i), "_cycles", 0);
    }
  }
  u_number(self, "time", u_num(self, "time") + delta);
  for (size_t i = 0; i < u_length(actions); i++) {
    tick(u_at(actions, i), delta);
  }
  for (size_t i = 0; i < u_length(props); i++) {
    zx_value mix = u_at(props, i);
    if (u_num(mix, "useCount")) {
      zxv_call1(u_get(mix, "apply"), zxv_number(0));
    }
  }
  return self;
}

static zx_value playback_item(int kind, zx_value args) {
  zx_value a = u_at(args, 0), b = u_at(args, 1), d = u_at(args, 2), obj = zxv_object();
  if (kind == BINDING) {
    u_set(obj, "rootNode", a);
    u_set(obj, "path", b);
    const char *names[] = {"getValue", "setValue", "bind", "unbind"};
    motion_methods(obj, names, u_count(names), kind, binding_op);
  }
  if (kind == PROPERTY_MIXER) {
    u_set(obj, "binding", a);
    u_set(obj, "_type", b);
    u_set(obj, "valueSize", d);
    u_number(obj, "useCount", 0);
    u_number(obj, "cumulativeWeight", 0);
    zx_value buffer = zxv_array();
    for (int i = 0; i < u_int(args, 2) * (u_is(b, "quaternion") ? 6 : 5); i++) {
      u_push(buffer, zxv_number(0));
    }
    u_set(obj, "buffer", buffer);
    const char *names[] = {"saveOriginalState", "restoreOriginalState", "accumulate",
                           "apply"};
    motion_methods(obj, names, u_count(names), kind, property_op);
  }
  if (kind == GROUP_ANIM) {
    u_set(obj, "isAnimationObjectGroup", zxv_boolean(1));
    u_set(obj, "stats", zxv_record("objects", zxv_object()));
    u_set(obj, "uuid", three_uuid());
    u_number(obj, "nCachedObjects_", 0);
    u_set(obj, "_objects", zxv_array());
    u_set(obj, "_indicesByUUID", zxv_object());
    const char *names[] = {"add", "remove", "uncache"};
    motion_methods(obj, names, u_count(names), kind, group_op);
    group_op(zxv_list(obj, zxv_number(0)), args);
  }
  if (kind == MIXER) {
    attach_events(obj);
    u_set(obj, "_root", a);
    u_set(obj, "_actions", zxv_array());
    u_set(obj, "_properties", zxv_array());
    u_number(obj, "time", 0);
    u_number(obj, "timeScale", 1);
    const char *names[] = {"clipAction",    "existingAction", "getRoot",
                           "stopAllAction", "update",         "setTime"};
    motion_methods(obj, names, u_count(names), kind, mixer_op);
  }
  if (kind == ACTION) {
    u_set(obj, "_mixer", a);
    u_set(obj, "_clip", b);
    u_set(obj, "_localRoot", d);
    u_set(obj, "_bindings", zxv_array());
    u_number(obj, "time", 0);
    u_number(obj, "timeScale", 1);
    u_number(obj, "weight", 1);
    u_number(obj, "loop", 2201);
    u_number(obj, "repetitions", INFINITY);
    u_number(obj, "_cycles", 0);
    u_set(obj, "_playing", zxv_boolean(0));
    u_set(obj, "paused", zxv_boolean(0));
    u_set(obj, "enabled", zxv_boolean(1));
    u_set(obj, "clampWhenFinished", zxv_boolean(0));
    const char *names[] = {"play",
                           "stop",
                           "reset",
                           "isRunning",
                           "isScheduled",
                           "setLoop",
                           "setEffectiveWeight",
                           "getEffectiveWeight",
                           "setEffectiveTimeScale",
                           "getEffectiveTimeScale",
                           "setDuration",
                           "getMixer",
                           "getClip",
                           "getRoot"};
    motion_methods(obj, names, u_count(names), kind, action_op);
  }
  return obj;
}
#endif
