#ifndef THREE_UNIFORMS_H
#define THREE_UNIFORMS_H
#include "color.h"
#include "matrices.h"

static zx_value clone_value(zx_value value) {
  if (u_is_object(value) && u_is_function(u_get(value, "clone"))) {
    return zxv_call0(u_get(value, "clone"));
  }
  return value;
}

static zx_value make_uniform(zx_value context, zx_value args);

static zx_value uniform_clone(zx_value obj, zx_value args) {
  (void)args;
  return make_uniform(zxv_null(), zxv_list(clone_value(u_get(obj, "value"))));
}

static zx_value make_uniform(zx_value context, zx_value args) {
  (void)context;
  zx_value obj = zxv_record("value", u_at(args, 0));
  u_set(obj, "clone", zxv_bind(uniform_clone, obj));
  return obj;
}

static zx_value copy_uniforms(zx_value merge, zx_value args) {
  zx_value result = zxv_object(), sources = zxv_truth(merge) ? u_at(args, 0) : args;
  for (size_t i = 0; i < u_length(sources); i++) {
    zx_value source = u_at(sources, i), names = zxv_keys(source);
    for (size_t j = 0; j < u_length(names); j++) {
      zx_value name = u_at(names, j), uniform = zxv_get(source, name),
               keys = zxv_keys(uniform), copy = zxv_object();
      for (size_t k = 0; k < u_length(keys); k++) {
        zx_value key = u_at(keys, k), value = zxv_get(uniform, key);
        if (zxv_is_array(value)) {
          value = zxv_method0(value, "slice");
        } else if (u_is_object(value)) {
          value = zxv_truth(u_get(value, "isRenderTargetTexture")) ? zxv_null()
                                                                   : clone_value(value);
        }
        zxv_set(copy, key, value);
      }
      zxv_set(result, name, copy);
    }
  }
  return result;
}

enum {
  GROUP_ADD,
  GROUP_REMOVE,
  GROUP_NAME,
  GROUP_USAGE,
  GROUP_CLONE,
  GROUP_COPY,
  GROUP_DISPOSE
};

static zx_value uniform_group(zx_value context, zx_value args);

static zx_value group_action(zx_value captured, zx_value args) {
  zx_value obj = u_at(captured, 0), arg = u_at(args, 0),
           members = u_get(obj, "uniforms");
  int op = u_int(captured, 1);
  if (op == GROUP_ADD) {
    u_push(members, arg);
  }
  if (op == GROUP_REMOVE) {
    three_remove(members, three_index(members, arg));
  }
  if (op == GROUP_NAME) {
    u_set(obj, "name", arg);
  }
  if (op == GROUP_USAGE) {
    u_set(obj, "usage", arg);
  }
  if (op == GROUP_DISPOSE) {
    zxv_call1(u_get(obj, "dispatchEvent"), zxv_record("type", zxv_string("dispose")));
    return zxv_undefined();
  }
  if (op == GROUP_CLONE || op == GROUP_COPY) {
    zx_value source = op == GROUP_CLONE ? obj : arg;
    if (op == GROUP_CLONE) {
      obj = uniform_group(zxv_null(), zxv_array());
    }
    u_set(obj, "name", u_get(source, "name"));
    u_set(obj, "usage", u_get(source, "usage"));
    zx_value items = u_get(source, "uniforms"), result = zxv_array();
    for (size_t i = 0; i < u_length(items); i++) {
      zx_value row = u_at(items, i);
      if (zxv_is_array(row)) {
        for (size_t j = 0; j < u_length(row); j++) {
          u_push(result, clone_value(u_at(row, j)));
        }
      } else {
        u_push(result, clone_value(row));
      }
    }
    u_set(obj, "uniforms", result);
  }
  return obj;
}

static zx_value uniform_group(zx_value context, zx_value args) {
  (void)context;
  (void)args;
  zx_value obj = attach_events(zxv_record("name", zxv_string(""), "usage",
                                          zxv_number(35044), "isUniformsGroup",
                                          zxv_boolean(1), "uniforms", zxv_array()));
  static unsigned next_group_id;
  zxv_define_property(obj, zxv_string("id"),
                      zxv_record("value", zxv_number(next_group_id++)));
  const char *methods[] = {"add",   "remove", "setName", "setUsage",
                           "clone", "copy",   "dispose"};
  for (int i = 0; i <= GROUP_DISPOSE; i++) {
    u_set(obj, methods[i], u_bind(group_action, obj, i, 0));
  }
  return obj;
}

static zx_value uniform_slot(zx_value value) {
  return zxv_record("value", value);
}

static void register_uniforms(zx_value api, zx_value manager) {
  u_set(api, "Uniform", zxv_bind(make_uniform, zxv_null()));
  u_set(api, "UniformsGroup", zxv_bind(uniform_group, zxv_null()));
  u_set(api, "UniformsUtils",
        zxv_record("clone", zxv_bind(copy_uniforms, zxv_boolean(0)), "merge",
                   zxv_bind(copy_uniforms, zxv_boolean(1))));
  zx_value common = zxv_record(
      "diffuse", uniform_slot(color(manager, zxv_array())), "opacity",
      uniform_slot(zxv_number(1)), "map", uniform_slot(zxv_null()), "mapTransform",
      uniform_slot(matrix(3, zxv_array())), "alphaMap", uniform_slot(zxv_null()),
      "alphaMapTransform", uniform_slot(matrix(3, zxv_array())), "alphaTest",
      uniform_slot(zxv_number(0)));
  zx_value fog =
      zxv_record("fogDensity", uniform_slot(zxv_number(.00025)), "fogNear",
                 uniform_slot(zxv_number(1)), "fogFar", uniform_slot(zxv_number(2000)),
                 "fogColor", uniform_slot(color(manager, zxv_array())));
  u_set(api, "UniformsLib", zxv_record("common", common, "fog", fog));
}
#endif
