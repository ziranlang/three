#ifndef THREE_BUFFER_JSON_H
#define THREE_BUFFER_JSON_H

static zx_value buffer_table(zx_value context, const char *key) {
  zx_value table = u_get(context, key);
  if (!u_is_object(table)) {
    table = zxv_object();
    u_set(context, key, table);
  }
  return table;
}

/* The r180 wire format stores the backing bytes as unsigned 32-bit words.
 * Encode IEEE binary32 directly so portable ZX needs no pointer casts. */
static double float_word(double value) {
  if (isnan(value)) {
    return 2143289344.;
  }
  double sign = signbit(value) ? 2147483648. : 0;
  if (!isfinite(value)) {
    return sign + 2139095040.;
  }
  int exp;
  double mantissa = frexp(fabs(value), &exp);
  if (exp < -125 || !value) {
    return sign + ldexp(fabs(value), 149);
  }
  return sign + (exp + 126) * 8388608. + (mantissa * 2 - 1) * 8388608.;
}

static zx_value buffer_words(zx_value array) {
  int format = storage_format(array), width = format <= CLAMPED ? 8
                                              : format <= U16   ? 16
                                                                : 32;
  int per = 32 / width;
  if (u_length(array) % per) {
    zxv_throw(zxv_string("Interleaved buffer byte length must be divisible by four"));
  }
  zx_value out = zxv_array();
  for (size_t i = 0; i < u_length(array); i += per) {
    double word = 0;
    for (int j = 0; j < per; j++) {
      double x = u_at_number(array, i + j);
      if (format == F32) {
        x = float_word(single_precision(x));
      } else if (x < 0) {
        x += modulus(format);
      }
      word += ldexp(x, width * j);
    }
    u_push(out, zxv_number(word));
  }
  return out;
}

static zx_value interleaved_op(zx_value cap, zx_value args) {
  zx_value obj = u_at(cap, 0), context = u_at(args, 0), array = u_get(obj, "array");
  int json = u_int(cap, 1);
  if (zxv_truth(u_get(obj, "isInterleavedBufferAttribute"))) {
    zx_value data = u_get(obj, "data"), size = u_get(obj, "itemSize"),
             offset = u_get(obj, "offset"), norm = u_get(obj, "normalized");
    if (u_is_undefined(context)) {
      zx_value packed = zxv_array();
      int count = (int)u_num(obj, "count"), width = (int)u_value_number(size);
      for (int i = 0; i < count; i++) {
        int start = element_index(obj, i);
        for (int j = 0; j < width; j++) {
          u_push(packed, u_at(array, start + j));
        }
      }
      describe_storage(packed, storage_format(array));
      zx_value flat = make_attribute(zxv_number(RAW), zxv_list(packed, size, norm));
      return json ? attribute_json(flat, args) : flat;
    }
    zx_value table = buffer_table(context, "interleavedBuffers"),
             id = u_get(data, "uuid");
    if (u_is_undefined(zxv_get(table, id))) {
      zxv_set(table, id, zxv_call1(u_get(data, json ? "toJSON" : "clone"), context));
    }
    if (json) {
      return zxv_record("isInterleavedBufferAttribute", zxv_boolean(1), "itemSize",
                        size, "data", id, "offset", offset, "normalized", norm);
    }
    return make_attribute(zxv_number(RAW),
                          zxv_list(zxv_get(table, id), size, offset, norm));
  }
  zx_value table = buffer_table(context, "arrayBuffers"),
           id = u_get(array, "_bufferUUID");
  if (u_is_undefined(id)) {
    id = three_uuid();
    zxv_define_property(array, zxv_string("_bufferUUID"), zxv_record("value", id));
  }
  if (u_is_undefined(zxv_get(table, id))) {
    zxv_set(table, id, json ? buffer_words(array) : duplicate_array(array));
  }
  zx_value instanced = u_get(obj, "isInstancedInterleavedBuffer"),
           step = u_get(obj, "meshPerAttribute"), stride = u_get(obj, "stride");
  if (!json) {
    zx_value copy =
        interleaved_buffer(instanced, zxv_list(zxv_get(table, id), stride, step));
    u_set(copy, "usage", u_get(obj, "usage"));
    return copy;
  }
  zx_value record = zxv_record("uuid", u_get(obj, "uuid"), "buffer", id, "type",
                               array_type(array), "stride", stride);
  if (zxv_truth(instanced)) {
    u_set(record, "isInstancedInterleavedBuffer", instanced);
    u_set(record, "meshPerAttribute", step);
  }
  return record;
}

static zx_value geometry_json(zx_value obj, zx_value args) {
  (void)args;
  zx_value meta =
      zxv_record("version", zxv_number(4.7), "type", zxv_string("BufferGeometry"),
                 "generator", zxv_string("BufferGeometry.toJSON"));
  zx_value out = zxv_record("metadata", meta, "uuid", u_get(obj, "uuid"), "type",
                            u_get(obj, "type"));
  if (zxv_truth(u_get(obj, "name"))) {
    u_set(out, "name", u_get(obj, "name"));
  }
  if (u_length(zxv_keys(u_get(obj, "userData")))) {
    u_set(out, "userData", u_get(obj, "userData"));
  }
  if (zxv_truth(u_get(obj, "isInstancedBufferGeometry"))) {
    u_set(out, "instanceCount", u_get(obj, "instanceCount"));
    u_set(out, "isInstancedBufferGeometry", zxv_boolean(1));
  }
  zx_value params = u_get(obj, "parameters");
  if (u_is_object(params)) {
    zx_value keys = zxv_keys(params);
    for (size_t i = 0; i < u_length(keys); i++) {
      zx_value k = u_at(keys, i);
      if (!u_is_undefined(zxv_get(params, k))) {
        zxv_set(out, k, zxv_get(params, k));
      }
    }
    return out;
  }
  zx_value attrs = zxv_object(), data = zxv_record("attributes", attrs),
           index = u_get(obj, "index");
  u_set(out, "data", data);
  if (u_is_object(index)) {
    zx_value array = u_get(index, "array");
    u_set(data, "index",
          zxv_record("type", array_type(array), "array", zxv_method0(array, "slice")));
  }
  zx_value source = u_get(obj, "attributes"), keys = zxv_keys(source);
  for (size_t i = 0; i < u_length(keys); i++) {
    zx_value k = u_at(keys, i);
    zxv_set(attrs, k, zxv_method1(zxv_get(source, k), "toJSON", data));
  }
  zx_value morph = u_get(obj, "morphAttributes"), names = zxv_keys(morph);
  for (size_t i = 0; i < u_length(names); i++) {
    zx_value k = u_at(names, i), list = zxv_get(morph, k), records = zxv_array();
    if (!u_length(list)) {
      continue;
    }
    for (size_t j = 0; j < u_length(list); j++) {
      u_push(records, zxv_method1(u_at(list, j), "toJSON", data));
    }
    zxv_set(buffer_table(data, "morphAttributes"), k, records);
    u_set(data, "morphTargetsRelative", u_get(obj, "morphTargetsRelative"));
  }
  zx_value groups = u_get(obj, "groups"), bounds = u_get(obj, "boundingSphere");
  if (u_length(groups)) {
    zx_value copied = zxv_array();
    for (size_t i = 0; i < u_length(groups); i++) {
      u_push(copied, three_shallow_copy(u_at(groups, i)));
    }
    u_set(data, "groups", copied);
  }
  if (u_is_object(bounds)) {
    u_set(data, "boundingSphere", zxv_method0(bounds, "toJSON"));
  }
  return out;
}
#endif
