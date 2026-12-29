#ifndef THREE_GROUP_BINDING_H
#define THREE_GROUP_BINDING_H

/* A subscription returns a live array. Keep the array identity when group
 * mutations swap the cached prefix and active suffix, including reactivation. */
static void refresh_subscription(zx_value group, zx_value row) {
  zx_value objects = u_get(group, "_objects"), bindings = u_get(row, "bindings"),
           by_id = zxv_object();
  size_t cached = (size_t)u_num(group, "nCachedObjects_");
  for (size_t i = 0; i < u_length(bindings); i++) {
    zx_value old = u_at(bindings, i);
    if (u_is_object(old)) {
      zxv_set(by_id, u_get(u_get(old, "rootNode"), "uuid"), old);
    }
  }
  for (size_t i = 0; i < u_length(objects); i++) {
    zx_value object = u_at(objects, i), binding = zxv_get(by_id, u_get(object, "uuid"));
    if (i >= cached && u_is_undefined(binding)) {
      binding = motion_item(BINDING,
                            zxv_list(object, u_get(row, "path"), u_get(row, "parsed")));
    }
    write_index(bindings, i, binding);
  }
  while (u_length(bindings) > u_length(objects)) {
    zxv_method0(bindings, "pop");
  }
}

static zx_value subscription(zx_value cap, zx_value args) {
  zx_value group = u_at(cap, 0), path = u_at(args, 0),
           rows = u_get(group, "_subscriptions"), row = zxv_get(rows, path);
  int remove = u_int(cap, 1);
  if (remove) {
    zxv_delete_property(rows, path);
  } else if (!u_is_object(row)) {
    row = zxv_record("bindings", zxv_array(), "path", path, "parsed",
                     zxv_truth(u_at(args, 1)) ? u_at(args, 1) : parse_track_name(path));
    zxv_set(rows, path, row);
    refresh_subscription(group, row);
  }
  u_number(u_get(group, "stats"), "bindingsPerObject", u_length(zxv_keys(rows)));
  return remove ? zxv_undefined() : u_get(row, "bindings");
}

static zx_value composite_op(zx_value cap, zx_value args) {
  zx_value self = u_at(cap, 0), bindings = u_get(self, "_bindings");
  size_t first = (size_t)u_num(u_get(self, "_targetGroup"), "nCachedObjects_");
  int op = u_int(cap, 1);
  const char *methods[] = {"bind", "setValue", "bind", "unbind"};
  for (size_t i = first; i < u_length(bindings); i++) {
    zxv_call(u_get(u_at(bindings, i), methods[op]), args);
  }
  if (!op && first < u_length(bindings)) {
    zxv_call(u_get(u_at(bindings, first), "getValue"), args);
  }
  return zxv_undefined();
}

static zx_value create_binding(zx_value unused, zx_value args) {
  (void)unused;
  zx_value root = u_at(args, 0);
  if (!zxv_truth(u_get(root, "isAnimationObjectGroup"))) {
    return motion_item(BINDING, args);
  }
  zx_value bindings = zxv_method2(root, "subscribe_", u_at(args, 1), u_at(args, 2));
  zx_value obj = zxv_record("_targetGroup", root, "_bindings", bindings);
  const char *methods[] = {"getValue", "setValue", "bind", "unbind"};
  motion_methods(obj, methods, u_count(methods), BINDING, composite_op);
  return obj;
}
#endif
