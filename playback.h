#ifndef THREE_PLAYBACK_H
#define THREE_PLAYBACK_H
#include "action_controls.h"
#include <stdlib.h>
#include "../math/ziran_rotation3.h"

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

static zx_value find_binding_node(zx_value root, zx_value name) {
  if (u_is_undefined(name) || u_is(name, "") || u_is(name, ".") ||
      zxv_equal(name, zxv_number(-1)) || zxv_equal(name, u_get(root, "name")) ||
      zxv_equal(name, u_get(root, "uuid"))) {
    return root;
  }
  zx_value skeleton = u_get(root, "skeleton");
  if (zxv_truth(skeleton)) {
    zx_value bone = zxv_method1(skeleton, "getBoneByName", name);
    if (!u_is_undefined(bone)) {
      return bone;
    }
  }
  return binding_node(root, name);
}

static zx_value track_field(zx_value text, zx_value offsets, int group) {
  int at = 2 * group;
  if (at + 1 >= (int)u_length(offsets) || u_int(offsets, at) < 0) {
    return zxv_undefined();
  }
  int start = u_int(offsets, at);
  return zxv_units(text, start, u_int(offsets, at + 1) - start);
}

/* Track names follow the r180 grammar. Directories are discarded, while
 * dotted node names stay intact unless their suffix names a known object. */
static zx_value parse_track_name(zx_value path) {
  zx_value pattern =
      zxv_pattern_compile(zxv_string("^(?:[^\\[\\].:/]+[/:])*([^\\[\\]:/]+)?"
                                     "(?:\\.([^\\[\\].:/]+)(?:\\[(.+)\\])?)?"
                                     "\\.([^\\[\\].:/]+)(?:\\[(.+)\\])?\\z"),
                          0);
  if (zxv_is_string(pattern)) {
    zxv_throw(pattern);
  }
  zx_value match = zxv_pattern_match(pattern, path, 0, 0);
  if (u_is_null(match)) {
    zxv_throw(
        zxv_concat(zxv_string("PropertyBinding: Cannot parse trackName: "), path));
  }
  zx_value name = track_field(path, match, 1), object = track_field(path, match, 2);
  if (u_length(name)) {
    int dot = (int)u_value_number(zxv_method1(name, "lastIndexOf", zxv_string(".")));
    if (dot >= 0) {
      zx_value suffix = zxv_units(name, dot + 1, u_length(name) - dot - 1);
      if (u_is(suffix, "material") || u_is(suffix, "materials") ||
          u_is(suffix, "bones") || u_is(suffix, "map")) {
        object = suffix;
        name = zxv_units(name, 0, dot);
      }
    }
  }
  return zxv_record("nodeName", name, "objectName", object, "objectIndex",
                    track_field(path, match, 3), "propertyName",
                    track_field(path, match, 4), "propertyIndex",
                    track_field(path, match, 5));
}

static zx_value binding_static(zx_value op, zx_value args) {
  zx_value text = u_at(args, 0);
  if (zxv_as_number(op) == 0) {
    return parse_track_name(text);
  }
  if (zxv_as_number(op) == 1) {
    return find_binding_node(text, u_at(args, 1));
  }
  size_t n = u_length(text), length = 0;
  unsigned short *units = malloc((n + 1) * sizeof(*units));
  if (!units) {
    zxv_throw(zxv_string("Cannot allocate node name"));
  }
  for (size_t i = 0; i < n; i++) {
    unsigned c = u_code(text, i);
    if (c != '[' && c != ']' && c != '.' && c != ':' && c != '/') {
      units[length++] = u_length(zxv_method0(zxv_units(text, i, 1), "trim")) ? c : '_';
    }
  }
  zx_value clean = zxv_units_from(units, length);
  free(units);
  return clean;
}

static void bind_path(zx_value obj) {
  zx_value root = u_get(obj, "node"), parsed = u_get(obj, "parsedPath");
  if (!zxv_truth(root)) {
    root = find_binding_node(u_get(obj, "rootNode"), u_get(parsed, "nodeName"));
    u_set(obj, "node", root);
  }
  zx_value object = u_get(parsed, "objectName"), index = u_get(parsed, "objectIndex");
  if (zxv_truth(object) && u_is_object(root)) {
    if (u_is(object, "bones")) {
      zx_value skeleton = u_get(root, "skeleton");
      root = zxv_truth(skeleton) ? u_get(skeleton, "bones") : zxv_undefined();
      for (size_t i = 0; i < u_length(root); i++) {
        if (zxv_equal(u_get(u_at(root, i), "name"), index)) {
          index = zxv_number(i);
          break;
        }
      }
    } else if (u_is(object, "materials") ||
               (u_is(object, "map") && u_is_undefined(u_get(root, "map")))) {
      zx_value material = u_get(root, "material");
      root = zxv_truth(material) ? zxv_get(material, object) : zxv_undefined();
    } else {
      root = zxv_get(root, object);
    }
    if (!u_is_undefined(index) && zxv_truth(root)) {
      root = zxv_get(root, index);
    }
  }
  if (!u_is_object(root) && !zxv_is_array(root)) {
    zxv_throw(zxv_string("Cannot find animation binding target"));
  }
  u_set(obj, "targetObject", root);
  zx_value key = u_get(parsed, "propertyName"),
           element = u_get(parsed, "propertyIndex");
  if (!u_is_undefined(element)) {
    if (u_is(key, "morphTargetInfluences")) {
      zx_value names = u_get(root, "morphTargetDictionary");
      if (u_is_object(names) && !u_is_undefined(zxv_get(names, element))) {
        element = zxv_get(names, element);
      }
    }
    root = zxv_get(root, key);
    key = element;
    if (!u_is_object(root) && !zxv_is_array(root)) {
      zxv_throw(zxv_string("Cannot index animation binding target"));
    }
  }
  zx_value owner = u_get(obj, "targetObject"), property = zxv_get(root, key);
  int version = zxv_truth(u_get(owner, "isMaterial"))   ? 1
                : zxv_truth(u_get(owner, "isObject3D")) ? 2
                                                        : 0;
  int kind = !u_is_undefined(element) ? 2
             : zxv_is_array(property) ? 1
             : u_is_object(property) && u_is_function(u_get(property, "toArray")) &&
                     u_is_function(u_get(property, "fromArray"))
                 ? 3
                 : 0;
  u_set(obj, "propertyName", key);
  u_set(obj, "propertyIndex", element);
  u_set(obj, "resolvedProperty", kind == 2 ? root : property);
  u_set(obj, "getValue", u_at(u_get(obj, "GetterByBindingType"), kind));
  u_set(obj, "setValue",
        u_at(u_at(u_get(obj, "SetterByBindingTypeAndVersioning"), kind), version));
}

/* Resolve the property and invalidation mode once per binding. A frame only
 * performs the selected transfer, including the caller's buffer offset. */
static zx_value transfer_binding(zx_value cap, zx_value args) {
  zx_value obj = u_at(cap, 0), buf = u_at(args, 0), offset = u_at(args, 1);
  int kind = u_int(cap, 1), version = u_int(cap, 2), write = version >= 0;
  zx_value value = u_get(obj, kind ? "resolvedProperty" : "targetObject");
  if (kind == 3) {
    if (write) {
      zxv_method2(value, "fromArray", buf, offset);
    } else {
      zxv_method2(value, "toArray", buf, offset);
    }
  } else if (kind == 1) {
    int start = u_int(args, 1);
    for (int i = 0, n = (int)u_length(value); i < n; i++) {
      if (write) {
        write_index(value, i, u_at(buf, start + i));
      } else {
        write_index(buf, start + i, u_at(value, i));
      }
    }
  } else {
    zx_value key = u_get(obj, kind ? "propertyIndex" : "propertyName");
    if (write) {
      zxv_set(value, key, zxv_get(buf, offset));
    } else {
      zxv_set(buf, offset, zxv_get(value, key));
    }
  }
  if (version > 0) {
    u_set(u_get(obj, "targetObject"),
          version == 1 ? "needsUpdate" : "matrixWorldNeedsUpdate", zxv_boolean(1));
  }
  return zxv_undefined();
}

static void binding_tables(zx_value obj) {
  u_set(obj, "BindingType",
        zxv_record("Direct", zxv_number(0), "EntireArray", zxv_number(1),
                   "ArrayElement", zxv_number(2), "HasFromToArray", zxv_number(3)));
  u_set(obj, "Versioning",
        zxv_record("None", zxv_number(0), "NeedsUpdate", zxv_number(1),
                   "MatrixWorldNeedsUpdate", zxv_number(2)));
  zx_value getters = zxv_array(), setters = zxv_array();
  for (int i = 0; i < 4; i++) {
    u_push(getters, u_bind(transfer_binding, obj, i, -1));
    zx_value row = zxv_array();
    for (int j = 0; j < 3; j++) {
      u_push(row, u_bind(transfer_binding, obj, i, j));
    }
    u_push(setters, row);
  }
  u_set(obj, "GetterByBindingType", getters);
  u_set(obj, "SetterByBindingTypeAndVersioning", setters);
}

static zx_value binding_op(zx_value cap, zx_value args) {
  zx_value obj = u_at(cap, 0);
  int op = u_int(cap, 1);
  if (op == 3) {
    u_set(obj, "node", zxv_null());
    u_set(obj, "getValue", u_bind(binding_op, obj, 0, BINDING));
    u_set(obj, "setValue", u_bind(binding_op, obj, 1, BINDING));
    return zxv_undefined();
  }
  bind_path(obj);
  if (op < 2) {
    zxv_call(u_get(obj, op ? "setValue" : "getValue"), args);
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

/* Keep additive contributions separate from normalized weighted samples.
 * The fourth region holds the original value, the fifth the additive term. */
static void additive_identity(zx_value obj, int size) {
  zx_value buf = u_get(obj, "buffer"), type = u_get(obj, "_type");
  for (int i = 0; i < size; i++) {
    zx_value value = u_is(type, "bool") || u_is(type, "string")
                         ? u_at(buf, 3 * size + i)
                         : zxv_number(u_is(type, "quaternion") && i == 3 ? 1 : 0);
    write_index(buf, 4 * size + i, value);
  }
}

static void additive_mix(zx_value obj, int dest, int src, double weight) {
  zx_value buf = u_get(obj, "buffer"), type = u_get(obj, "_type");
  int size = (int)u_num(obj, "valueSize");
  if (u_is(type, "bool") || u_is(type, "string")) {
    blend_values(obj, dest, src, weight);
  } else if (u_is(type, "quaternion")) {
    double left[4], right[4], product[4];
    for (int i = 0; i < 4; i++) {
      left[i] = u_at_number(buf, dest + i);
      right[i] = u_at_number(buf, src + i);
    }
    zx_quat_product(product, left, right);
    for (int i = 0; i < 4; i++) {
      write_index(buf, 5 * size + i, zxv_number(product[i]));
    }
    blend_quaternion(buf, dest, buf, dest, buf, 5 * size, weight);
  } else {
    for (int i = 0; i < size; i++) {
      write_index(
          buf, dest + i,
          zxv_number(u_at_number(buf, dest + i) + weight * u_at_number(buf, src + i)));
    }
  }
}

static zx_value property_op(zx_value cap, zx_value args) {
  zx_value obj = u_at(cap, 0), buf = u_get(obj, "buffer"),
           binding = u_get(obj, "binding");
  int op = u_int(cap, 1), size = (int)u_num(obj, "valueSize"),
      offset = (u_int(args, 0) + 1) * size;
  double total = u_num(obj, "cumulativeWeight"),
         additive = u_num(obj, "cumulativeWeightAdditive");
  if (op == 4) {
    double weight = u_at_number(args, 0);
    if (!additive) {
      additive_identity(obj, size);
    }
    additive_mix(obj, 4 * size, 0, weight);
    u_number(obj, "cumulativeWeightAdditive", additive + weight);
  }
  if (!op) {
    zxv_call2(u_get(binding, "getValue"), buf, zxv_number(size * 3));
    blend_values(obj, size, size * 3, 1);
    blend_values(obj, size * 2, size * 3, 1);
    additive_identity(obj, size);
    u_number(obj, "cumulativeWeightAdditive", 0);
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
    if (additive > 0) {
      additive_mix(obj, offset, 4 * size, 1);
    }
    u_number(obj, "cumulativeWeightAdditive", 0);
    zxv_call2(u_get(binding, "setValue"), buf, zxv_number(offset));
    u_number(obj, "cumulativeWeight", 0);
  }
  return zxv_undefined();
}

#include "group_binding.h"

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
  zx_value rows = u_get(self, "_subscriptions"), paths = zxv_keys(rows);
  for (size_t i = 0; i < u_length(paths); i++) {
    refresh_subscription(self, zxv_get(rows, u_at(paths, i)));
  }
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
      zx_value binding = create_binding(zxv_undefined(), zxv_list(root, path));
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
    zx_value sampler = zxv_method1(track, "createInterpolant", u_get(mix, "buffer"));
    u_set(sampler, "settings", u_get(action, "_settings"));
    u_push(samples, sampler);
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
    u_set(self, "_startTime", zxv_null());
    u_set(self, "_fade", zxv_null());
    u_set(self, "_warp", zxv_null());
  }
  if (op == 3) {
    return zxv_boolean(
        zxv_truth(u_get(self, "_playing")) && !zxv_truth(u_get(self, "paused")) &&
        zxv_truth(u_get(self, "enabled")) && u_num(self, "timeScale") != 0 &&
        u_is_null(u_get(self, "_startTime")));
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
    u_set(self, "_effectiveWeight",
          zxv_truth(u_get(self, "enabled")) ? arg : zxv_number(0));
    u_set(self, "_fade", zxv_null());
  }
  if (op == 7) {
    return u_get(self, "_effectiveWeight");
  }
  if (op == 8) {
    u_set(self, "timeScale", arg);
    u_set(self, "_effectiveTimeScale",
          zxv_truth(u_get(self, "paused")) ? zxv_number(0) : arg);
    u_set(self, "_warp", zxv_null());
  }
  if (op == 9) {
    return u_get(self, "_effectiveTimeScale");
  }
  if (op == 10) {
    u_set(self, "_warp", zxv_null());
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
  if (!zxv_truth(u_get(action, "_playing"))) {
    return;
  }
  zx_value mixer = u_get(action, "_mixer"), clip = u_get(action, "_clip"),
           samples = u_get(action, "_samples"), bindings = u_get(action, "_bindings");
  double time = u_num(action, "time"), duration = u_num(clip, "duration"),
         cycles = u_num(action, "_cycles");
  double now = u_num(mixer, "time");
  if (!zxv_truth(u_get(action, "enabled"))) {
    effective_value(action, now, 0);
    return;
  }
  zx_value start = u_get(action, "_startTime");
  if (!u_is_null(start)) {
    double elapsed = now - u_value_number(start);
    if (!delta || elapsed * delta < 0) {
      delta = 0;
    } else {
      u_set(action, "_startTime", zxv_null());
      delta = elapsed;
    }
  }
  double rate = effective_value(action, now, 1);
  int loop = (int)u_num(action, "loop");
  if (!zxv_truth(u_get(action, "paused"))) {
    time += delta * rate;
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
  if (delta && rate) {
    int once = loop == 2200, ping = loop == 2202;
    int first = cycles == 0, last = cycles + 1 >= u_num(action, "repetitions");
    int reverse = delta * rate < 0;
    int start = once || (reverse ? last : first),
        end = once || (reverse ? first : last);
    zx_value settings = u_get(action, "_settings");
    u_number(settings, "endingStart",
             ping                                           ? 2401
             : !start                                       ? 2402
             : zxv_truth(u_get(action, "zeroSlopeAtStart")) ? 2401
                                                            : 2400);
    u_number(settings, "endingEnd",
             ping                                         ? 2401
             : !end                                       ? 2402
             : zxv_truth(u_get(action, "zeroSlopeAtEnd")) ? 2401
                                                          : 2400);
  }
  double weight = effective_value(action, now, 0);
  if (!(weight > 0)) {
    return;
  }
  for (size_t i = 0; i < u_length(samples); i++) {
    zxv_call1(u_get(u_at(samples, i), "evaluate"), zxv_number(time));
    if (u_num(action, "blendMode") == 2501) {
      zxv_method1(u_at(bindings, i), "accumulateAdditive", zxv_number(weight));
    } else {
      zxv_method2(u_at(bindings, i), "accumulate", zxv_number(0), zxv_number(weight));
    }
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
    for (int i = (int)u_length(actions) - 1; i >= 0; i--) {
      zx_value action = u_at(actions, i), clip = u_get(action, "_clip");
      if ((zxv_equal(arg, clip) || zxv_equal(arg, u_get(clip, "name"))) &&
          zxv_equal(root, action_root(action))) {
        zx_value mode =
            u_is_undefined(u_at(args, 2)) ? u_get(clip, "blendMode") : u_at(args, 2);
        if (op == 1 || zxv_equal(mode, u_get(action, "blendMode"))) {
          return action;
        }
        arg = clip;
        break;
      }
    }
    if (op == 1 || !u_is_object(arg)) {
      return zxv_null();
    }
    zx_value action = motion_item(ACTION, zxv_list(self, arg, root, u_at(args, 2)));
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
  if (op >= 6) {
    if (!u_is_object(root)) {
      root = u_get(self, "_root");
    }
    for (int i = (int)u_length(actions) - 1; i >= 0; i--) {
      zx_value action = u_at(actions, i), clip = u_get(action, "_clip");
      int selected = op == 8 ? zxv_equal(action_root(action), arg)
                             : zxv_equal(clip, arg) &&
                                   (op == 7 || zxv_equal(action_root(action), root));
      if (selected) {
        action_stop(action);
        three_remove(actions, i);
      }
    }
    for (int i = (int)u_length(props) - 1; i >= 0; i--) {
      if (!u_num(u_at(props, i), "useCount")) {
        three_remove(props, i);
      }
    }
    return zxv_undefined();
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
    binding_tables(obj);
    u_set(obj, "rootNode", a);
    u_set(obj, "path", b);
    zx_value parsed = zxv_truth(d) ? d : parse_track_name(b);
    u_set(obj, "parsedPath", parsed);
    u_set(obj, "node", find_binding_node(a, u_get(parsed, "nodeName")));
    const char *names[] = {"getValue", "setValue", "bind", "unbind"};
    motion_methods(obj, names, u_count(names), kind, binding_op);
  }
  if (kind == PROPERTY_MIXER) {
    u_set(obj, "binding", a);
    u_set(obj, "_type", b);
    u_set(obj, "valueSize", d);
    u_number(obj, "useCount", 0);
    u_number(obj, "referenceCount", 0);
    u_number(obj, "cumulativeWeightAdditive", 0);
    u_number(obj, "cumulativeWeight", 0);
    zx_value buffer = zxv_array();
    for (int i = 0; i < u_int(args, 2) * (u_is(b, "quaternion") ? 6 : 5); i++) {
      u_push(buffer, zxv_number(0));
    }
    u_set(obj, "buffer", buffer);
    const char *names[] = {"saveOriginalState", "restoreOriginalState", "accumulate",
                           "apply", "accumulateAdditive"};
    motion_methods(obj, names, u_count(names), kind, property_op);
  }
  if (kind == GROUP_ANIM) {
    u_set(obj, "isAnimationObjectGroup", zxv_boolean(1));
    u_set(obj, "stats",
          zxv_record("objects", zxv_object(), "bindingsPerObject", zxv_number(0)));
    u_set(obj, "_subscriptions", zxv_object());
    u_set(obj, "subscribe_", u_bind(subscription, obj, 0, 0));
    u_set(obj, "unsubscribe_", u_bind(subscription, obj, 1, 0));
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
                           "stopAllAction", "update",         "setTime",
                           "uncacheAction", "uncacheClip",    "uncacheRoot"};
    motion_methods(obj, names, u_count(names), kind, mixer_op);
  }
  if (kind == ACTION) {
    u_set(obj, "_mixer", a);
    u_set(obj, "_clip", b);
    u_set(obj, "_localRoot", d);
    action_controls(obj);
    u_set(obj, "_settings",
          zxv_record("endingStart", zxv_number(2400), "endingEnd", zxv_number(2400)));
    u_set(obj, "blendMode",
          u_is_undefined(u_at(args, 3)) ? u_get(b, "blendMode") : u_at(args, 3));
    u_set(obj, "zeroSlopeAtStart", zxv_boolean(1));
    u_set(obj, "zeroSlopeAtEnd", zxv_boolean(1));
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
