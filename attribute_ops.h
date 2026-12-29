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

static zx_value array_type(zx_value array) {
  const char *names[] = {
      "Array",       "Int8Array",  "Uint8Array",  "Uint8ClampedArray", "Int16Array",
      "Uint16Array", "Int32Array", "Uint32Array", "Uint16Array",       "Float32Array"};
  int format = storage_format(array);
  if (format < RAW || format > F32) {
    zxv_throw(zxv_string("Unknown attribute storage format"));
  }
  return zxv_string(names[format]);
}

static zx_value attribute_json(zx_value self, zx_value args) {
  (void)args;
  zx_value array = u_get(self, "array"), name = u_get(self, "name"),
           usage = u_get(self, "usage");
  zx_value output = zxv_record("itemSize", u_get(self, "itemSize"), "type",
                               array_type(array), "array", zxv_method0(array, "slice"),
                               "normalized", u_get(self, "normalized"));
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

// Snapshot layout once per operation. Replacing an interleaved buffer between
// calls must still change the array, stride and storage format together.
typedef struct {
  zx_value attr, array;
  int offset, stride, format, count;
} VertexRows;

static VertexRows vertex_rows(zx_value attr) {
  VertexRows rows;
  rows.attr = attr;
  rows.array = u_get(attr, "array");
  rows.format = (int)u_num(attr, "_format");
  rows.count = (int)u_num(attr, "count");
  rows.offset = element_index(attr, 0);
  rows.stride = element_index(attr, 1) - rows.offset;
  return rows;
}

static ZxMathVec3 vertex_read(VertexRows rows, int i) {
  int k = rows.offset + i * rows.stride;
  if (rows.format == F32 || rows.format == RAW) {
    return zx_vec3(u_at_number(rows.array, k), u_at_number(rows.array, k + 1),
                   u_at_number(rows.array, k + 2));
  }
  return zx_vec3(read_component(rows.attr, k), read_component(rows.attr, k + 1),
                 read_component(rows.attr, k + 2));
}

static void vertex_write(VertexRows rows, int i, ZxMathVec3 value) {
  int k = rows.offset + i * rows.stride;
  if ((rows.format == F32 || rows.format == RAW) && k >= 0 &&
      (size_t)k + 2 < u_length(rows.array)) {
    zxv_set(rows.array, zxv_number(k), zxv_number(stored(value.x, rows.format)));
    zxv_set(rows.array, zxv_number(k + 1), zxv_number(stored(value.y, rows.format)));
    zxv_set(rows.array, zxv_number(k + 2), zxv_number(stored(value.z, rows.format)));
  } else {
    write_component(rows.attr, k, value.x);
    write_component(rows.attr, k + 1, value.y);
    write_component(rows.attr, k + 2, value.z);
  }
}

static zx_value transform_rows(zx_value captured, zx_value args) {
  zx_value attr = u_at(captured, 0), method = u_at(captured, 1), matrix = u_at(args, 0);
  int point = u_is(method, "applyMatrix4"),
      direction = u_is(method, "transformDirection"),
      normal = u_is(method, "applyNormalMatrix");
  if ((point || direction || normal || (int)u_num(attr, "itemSize") == 3) &&
      (int)u_num(attr, "_format") == F32) {
    VertexRows rows = vertex_rows(attr);
    if (rows.stride >= 3 && rows.offset >= 0 &&
        rows.offset + ((double)rows.count - 1) * rows.stride + 3 <=
            u_length(rows.array)) {
      zx_value data = rows.array, e = u_get(matrix, "elements");
      int rank = point || direction ? 4 : 3;
      int stride = rows.stride, start = rows.offset, count = rows.count;
      // Hoist the column-major coefficients. Normals and directions use
      // only the linear part, followed by normalization before F32 storage.
      double xx = u_at_number(e, 0), xy = u_at_number(e, rank),
             xz = u_at_number(e, 2 * rank);
      double yx = u_at_number(e, 1), yy = u_at_number(e, rank + 1),
             yz = u_at_number(e, 2 * rank + 1);
      double zx = u_at_number(e, 2), zy = u_at_number(e, rank + 2),
             zz = u_at_number(e, 2 * rank + 2);
      if (point) {
        double tx = u_at_number(e, 12), ty = u_at_number(e, 13),
               tz = u_at_number(e, 14);
        double wx = u_at_number(e, 3), wy = u_at_number(e, 7), wz = u_at_number(e, 11),
               tw = u_at_number(e, 15);
        for (int i = 0; i < count; i++) {
          int k = start + i * stride;
          double x = zxv_as_number(u_at(data, k)), y = zxv_as_number(u_at(data, k + 1)),
                 z = zxv_as_number(u_at(data, k + 2));
          double inv = 1 / (wx * x + wy * y + wz * z + tw);
          zxv_set(data, zxv_number(k),
                  zxv_number((float)((xx * x + xy * y + xz * z + tx) * inv)));
          zxv_set(data, zxv_number(k + 1),
                  zxv_number((float)((yx * x + yy * y + yz * z + ty) * inv)));
          zxv_set(data, zxv_number(k + 2),
                  zxv_number((float)((zx * x + zy * y + zz * z + tz) * inv)));
        }
      } else {
        int normalize = normal || direction;
        for (int i = 0; i < count; i++) {
          int k = start + i * stride;
          double x = zxv_as_number(u_at(data, k)), y = zxv_as_number(u_at(data, k + 1)),
                 z = zxv_as_number(u_at(data, k + 2));
          double a = xx * x + xy * y + xz * z, b = yx * x + yy * y + yz * z,
                 c = zx * x + zy * y + zz * z;
          double length = normalize ? sqrt(a * a + b * b + c * c) : 1;
          double inv = length ? 1 / length : 1;
          zxv_set(data, zxv_number(k), zxv_number((float)(a * inv)));
          zxv_set(data, zxv_number(k + 1), zxv_number((float)(b * inv)));
          zxv_set(data, zxv_number(k + 2), zxv_number((float)(c * inv)));
        }
      }
      return attr;
    }
  }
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
