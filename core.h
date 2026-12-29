#ifndef THREE_CORE_H
#define THREE_CORE_H

#include "../ui/components.h"

/* Object and clip identifiers use the UUID v4 layout, including the variant
 * bits in the first nibble of the fourth group. */
static inline zx_value three_uuid(void) {
  zx_value hex = zxv_random_id();
  unsigned short units[36];
  unsigned j = 0;
  for (unsigned i = 0; i < 36; i++) {
    if (i == 8 || i == 13 || i == 18 || i == 23) {
      units[i] = '-';
      continue;
    }
    unsigned c = u_code(hex, j++);
    if (i == 14) {
      c = '4';
    } else if (i == 19) {
      unsigned value = c <= '9' ? c - '0' : c - 'a' + 10;
      c = "89ab"[value & 3];
    }
    units[i] = (unsigned short)c;
  }
  return zxv_units_from(units, 36);
}

static inline zx_value three_shallow_copy(zx_value src) {
  zx_value out = zxv_object(), keys = zxv_keys(src);
  for (size_t i = 0; i < u_length(keys); i++) {
    zx_value key = u_at(keys, i);
    zxv_set(out, key, zxv_get(src, key));
  }
  return out;
}

static inline zx_value three_option(zx_value value, double initial) {
  return u_is_undefined(value) ? zxv_number(initial) : value;
}

static inline int three_index(zx_value collection, zx_value item) {
  for (size_t i = 0; i < u_length(collection); i++) {
    if (zxv_equal(item, u_at(collection, i))) {
      return (int)i;
    }
  }
  return -1;
}

static inline void three_remove(zx_value array, int i) {
  if (i >= 0) {
    zxv_method2(array, "splice", zxv_number(i), zxv_number(1));
  }
}

enum { ADD_LISTENER, HAS_LISTENER, REMOVE_LISTENER, DISPATCH };

static zx_value event_action(zx_value captures, zx_value args) {
  zx_value owner = u_at(captures, 0), event = u_at(args, 0), callback = u_at(args, 1);
  int action = u_int(captures, 1);
  zx_value listeners = u_get(owner, "_listeners");
  zx_value key = action == DISPATCH ? u_get(event, "type") : event;
  zx_value list = zxv_get(listeners, key);
  int index = three_index(list, callback);
  if (action == HAS_LISTENER) {
    return zxv_boolean(index >= 0);
  }
  if (action == ADD_LISTENER && index < 0) {
    if (!zxv_is_array(list)) {
      list = zxv_array();
      zxv_set(listeners, key, list);
    }
    u_push(list, callback);
  } else if (action == REMOVE_LISTENER) {
    three_remove(list, index);
  } else if (action == DISPATCH && zxv_is_array(list)) {
    /* A callback can unsubscribe another one during delivery. */
    zx_value snapshot = zxv_method0(list, "slice");
    u_set(event, "target", owner);
    for (size_t i = 0; i < u_length(snapshot); i++) {
      zxv_call1(u_at(snapshot, i), event);
    }
    u_set(event, "target", zxv_null());
  }
  return zxv_undefined();
}

static zx_value attach_events(zx_value obj) {
  const char *names[] = {"addEventListener", "hasEventListener", "removeEventListener",
                         "dispatchEvent"};
  u_set(obj, "_listeners", zxv_object());
  for (int i = 0; i < 4; i++) {
    u_set(obj, names[i], u_bind(event_action, obj, i, 0));
  }
  return obj;
}

enum {
  LAYER_SET,
  LAYER_ENABLE,
  LAYER_ENABLE_ALL,
  LAYER_TOGGLE,
  LAYER_DISABLE,
  LAYER_DISABLE_ALL,
  LAYER_TEST,
  LAYER_ENABLED
};

static zx_value layer_action(zx_value captures, zx_value args) {
  zx_value self = u_at(captures, 0);
  int op = u_int(captures, 1);
  uint32_t mask = (uint32_t)(int64_t)u_num(self, "mask");
  uint32_t bit = 1u << (u_int(args, 0) & 31);
  switch (op) {
  case LAYER_SET:
    u_number(self, "mask", (double)bit);
    return zxv_undefined();
  case LAYER_ENABLE:
    mask |= bit;
    break;
  case LAYER_ENABLE_ALL:
    mask = ~0u;
    break;
  case LAYER_TOGGLE:
    mask ^= bit;
    break;
  case LAYER_DISABLE:
    mask &= ~bit;
    break;
  case LAYER_DISABLE_ALL:
    mask = 0;
    break;
  case LAYER_TEST:
    return zxv_boolean((mask & (uint32_t)(int64_t)u_num(u_at(args, 0), "mask")) != 0);
  case LAYER_ENABLED:
    return zxv_boolean((mask & bit) != 0);
  }
  u_number(self, "mask", (int32_t)mask);
  return zxv_undefined();
}

static zx_value make_layers(void) {
  zx_value obj = zxv_record("mask", zxv_number(1));
  const char *names[] = {"set",     "enable",     "enableAll", "toggle",
                         "disable", "disableAll", "test",      "isEnabled"};
  for (int i = 0; i < 8; i++) {
    u_set(obj, names[i], u_bind(layer_action, obj, i, 0));
  }
  return obj;
}
#endif
