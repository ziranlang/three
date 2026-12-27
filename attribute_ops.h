#ifndef THREE_ATTRIBUTE_OPS_H
#define THREE_ATTRIBUTE_OPS_H
#include "vectors.h"

static zx_value copy_attribute(zx_value attr, zx_value buffers);

/* A view marks its backing buffer dirty. Only a boolean true is a request
 * to advance the upload version, including on external GL descriptors. */
static zx_value mark_dirty(zx_value target, zx_value args) {
  if (zxv_equal(u_at(args, 0), zxv_boolean(1))) {
    zx_value data = zxv_truth(u_get(target, "isInterleavedBufferAttribute"))
                        ? u_get(target, "data")
                        : target;
    u_number(data, "version", u_num(data, "version") + 1);
  }
  return zxv_undefined();
}

static void bind_dirty(zx_value target) {
  zxv_define_property(target, zxv_string("needsUpdate"),
                      zxv_record("set", zxv_bind(mark_dirty, target)));
}

/* An InterleavedBuffer may replace its storage when copied. Resolve array
 * and count on every access instead of retaining the original allocation. */
static zx_value view_field(zx_value captured, zx_value args) {
  (void)args;
  return zxv_get(u_get(u_at(captured, 0), "data"), u_at(captured, 1));
}

static void link_view_field(zx_value view, const char *key) {
  zx_value field = zxv_string(key);
  zxv_define_property(view, field,
                      zxv_record("get", zxv_bind(view_field, zxv_list(view, field))));
}

static zx_value storage_copy(zx_value self, zx_value args) {
  zx_value source = u_at(args, 0);
  int interleaved = zxv_truth(u_get(self, "isInterleavedBuffer"));
  u_set(self, "array", duplicate_array(u_get(source, "array")));
  u_set(self, "count", u_get(source, "count"));
  u_set(self, "_format", u_get(source, "_format"));
  u_set(self, "usage", u_get(source, "usage"));
  if (interleaved) {
    u_set(self, "stride", u_get(source, "stride"));
  } else {
    const char *fields[] = {"name", "itemSize", "normalized", "gpuType"};
    for (size_t i = 0; i < u_count(fields); i++) {
      u_set(self, fields[i], u_get(source, fields[i]));
    }
  }
  if (zxv_truth(u_get(self, interleaved ? "isInstancedInterleavedBuffer"
                                        : "isInstancedBufferAttribute"))) {
    u_set(self, "meshPerAttribute", u_get(source, "meshPerAttribute"));
  }
  return self;
}

static zx_value storage_row(zx_value self, zx_value args) {
  zx_value other = u_at(args, 1), dest = u_get(self, "array"),
           src = u_get(other, "array");
  const char *width =
      zxv_truth(u_get(self, "isInterleavedBuffer")) ? "stride" : "itemSize";
  int size = (int)u_num(self, width), format = (int)u_num(self, "_format");
  double start = u_at_number(args, 0) * size,
         from = u_at_number(args, 2) * u_num(other, width);
  for (int i = 0; i < size; i++) {
    if (start + i >= 0 && start + i < u_length(dest)) {
      zx_value value = zxv_get(src, zxv_number(from + i));
      zxv_set(dest, zxv_number(start + i),
              zxv_number(stored(u_value_number(value), format)));
    }
  }
  return self;
}

static zx_value attribute_json(zx_value self, zx_value args) {
  (void)args;
  const char *names[] = {
      "Array",       "Int8Array",  "Uint8Array",  "Uint8ClampedArray", "Int16Array",
      "Uint16Array", "Int32Array", "Uint32Array", "Uint16Array",       "Float32Array"};
  zx_value array = u_get(self, "array"), name = u_get(self, "name"),
           usage = u_get(self, "usage");
  int format = storage_format(array);
  if (format < RAW || format > F32) {
    zxv_throw(zxv_string("Unknown attribute storage format"));
  }
  zx_value output = zxv_record(
      "itemSize", u_get(self, "itemSize"), "type", zxv_string(names[format]), "array",
      zxv_method0(array, "slice"), "normalized", u_get(self, "normalized"));
  if (!u_is(name, "")) {
    u_set(output, "name", name);
  }
  if (u_value_number(usage) != 35044) {
    u_set(output, "usage", usage);
  }
  if (zxv_truth(u_get(self, "isInstancedBufferAttribute"))) {
    u_set(output, "meshPerAttribute", u_get(self, "meshPerAttribute"));
    u_set(output, "isInstancedBufferAttribute", zxv_boolean(1));
  }
  return output;
}

static zx_value attribute_clone(zx_value self, zx_value args) {
  (void)args;
  return copy_attribute(self, zxv_array());
}

/* Read and write through the attribute API to preserve the stride, offset,
 * half-precision storage and integer normalization of each component. */
static zx_value transform_rows(zx_value captured, zx_value args) {
  zx_value attr = u_at(captured, 0), method = u_at(captured, 1), matrix = u_at(args, 0);
  int three_by_three = u_is(method, "applyMatrix3"),
      size = (int)u_num(attr, "itemSize");
  if (three_by_three && size != 2 && size != 3) {
    return attr;
  }
  int width = three_by_three && size == 2 ? 2 : 3;
  zx_value v = width == 2 ? vec2(0, 0) : vec3(0, 0, 0);
  const char *keys[] = {"x", "y", "z"};
  for (int i = 0; i < u_num(attr, "count"); i++) {
    zxv_method2(v, "fromBufferAttribute", attr, zxv_number(i));
    zxv_call1(zxv_get(v, method), matrix);
    int start = element_index(attr, i);
    for (int j = 0; j < width; j++) {
      write_component(attr, start + j, u_num(v, keys[j]));
    }
  }
  return attr;
}

static void bind_row_transforms(zx_value attr, int interleaved) {
  const char *names[] = {"applyMatrix3", "applyMatrix4", "applyNormalMatrix",
                         "transformDirection"};
  for (size_t i = interleaved ? 1 : 0; i < u_count(names); i++) {
    u_set(attr, names[i],
          zxv_bind(transform_rows, zxv_list(attr, zxv_string(names[i]))));
  }
}
#endif
