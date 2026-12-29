/* Portable numeric storage shared by all frontends. Attributes can point into
 * an interleaved buffer. Only the renderer-facing view is deinterleaved. */
#include "core.h"

#include "storage_format.h"
#include "precision.h"

static zx_value convert_half(zx_value direction, zx_value arguments) {
  return zxv_number(zxv_truth(direction) ? half_value(u_int(arguments, 0))
                                         : half_bits(u_at_number(arguments, 0)));
}

zx_value three_data_utils(void) {
  return zxv_record("toHalfFloat", zxv_bind(convert_half, zxv_boolean(0)),
                    "fromHalfFloat", zxv_bind(convert_half, zxv_boolean(1)));
}

static double stored(double x, int format) {
  if (format == RAW) {
    return x;
  }
  if (format == F32) {
    return single_precision(x);
  }
  if (format == CLAMPED) {
    return isnan(x) ? 0 : rint(fmax(0, fmin(x, 255)));
  }
  if (!isfinite(x)) {
    return 0;
  }
  double range = modulus(format);
  double value = fmod(trunc(x), range);
  if (value < 0) {
    value += range;
  }
  if (is_signed(format) && value >= range / 2) {
    value -= range;
  }
  return value;
}

static double scale(zx_value attr, int format) {
  if (format == RAW || format == F32 || !zxv_truth(u_get(attr, "normalized"))) {
    return 1;
  }
  return modulus(format) / (is_signed(format) ? 2 : 1) - 1;
}

/* An attribute array can be passed to another view or instanced buffer.
 * Keep its storage format separate from a Float16 attribute's decoding. */
static void describe_storage(zx_value array, int format) {
  zxv_define_property(array, zxv_string("_threeStorage"),
                      zxv_record("value", zxv_number(format == F16 ? U16 : format)));
}

static zx_value duplicate_array(zx_value array) {
  zx_value copy = zxv_method0(array, "slice");
  describe_storage(copy, storage_format(array));
  return copy;
}

static double read_component(zx_value attr, int index) {
  int format = (int)u_num(attr, "_format");
  double value = u_at_number(u_get(attr, "array"), index);
  if (format == F16) {
    value = half_value((int)value);
  }
  double factor = scale(attr, format);
  return factor == 1 ? value : fmax(value / factor, -1);
}

static void write_component(zx_value attr, int index, double value) {
  int format = (int)u_num(attr, "_format");
  double factor = scale(attr, format);
  if (factor != 1) {
    value = floor(value * factor + 0.5);
  }
  zx_value array = u_get(attr, "array");
  if (index >= 0 && (size_t)index < u_length(array)) {
    zxv_set(array, zxv_number(index),
            zxv_number(format == F16 ? half_bits(value) : stored(value, format)));
  }
}

static int element_index(zx_value attr, int item) {
  if (zxv_truth(u_get(attr, "isInterleavedBufferAttribute"))) {
    return item * (int)u_num(u_get(attr, "data"), "stride") +
           (int)u_num(attr, "offset");
  }
  return item * (int)u_num(attr, "itemSize");
}

static zx_value access_component(zx_value captures, zx_value args) {
  zx_value attr = u_at(captures, 0);
  int width = u_int(captures, 1), channel = u_int(captures, 2);
  int first =
      element_index(attr, u_int(args, 0)) + (channel < 0 ? u_int(args, 1) : channel);
  if (!width) {
    if (first < 0 || (size_t)first >= u_length(u_get(attr, "array"))) {
      return zxv_undefined();
    }
    return zxv_number(read_component(attr, first));
  }
  for (int i = 0; i < width; i++) {
    write_component(attr, first + i, u_at_number(args, i + (channel < 0 ? 2 : 1)));
  }
  return attr;
}

#include "attribute_ops.h"

enum Operation { USAGE, RANGE, CLEAR, SET, GL_BUFFER, GL_TYPE, GL_SIZE, GL_COUNT };

static zx_value modify_buffer(zx_value captures, zx_value args) {
  zx_value attr = u_at(captures, 0), first = u_at(args, 0);
  switch (u_int(captures, 1)) {
  case USAGE:
    u_set(attr, "usage", first);
    break;
  case RANGE:
    u_push(u_get(attr, "updateRanges"),
           zxv_record("start", first, "count", u_at(args, 1)));
    return zxv_undefined();
  case CLEAR:
    u_set(attr, "updateRanges", zxv_array());
    return zxv_undefined();
  case SET: {
    int start = u_int(args, 1), format = (int)u_num(attr, "_format");
    zx_value array = u_get(attr, "array");
    if (start < 0 || start + u_length(first) > u_length(array)) {
      zxv_throw(zxv_string("Buffer write exceeds capacity"));
    }
    for (size_t i = 0; i < u_length(first); i++) {
      zxv_set(array, zxv_number(i + start),
              zxv_number(stored(u_at_number(first, i), format)));
    }
    break;
  }
  case GL_BUFFER:
    u_set(attr, "buffer", first);
    break;
  case GL_TYPE:
    u_set(attr, "type", first);
    u_set(attr, "elementSize", u_at(args, 1));
    break;
  case GL_SIZE:
    u_set(attr, "itemSize", first);
    break;
  case GL_COUNT:
    u_set(attr, "count", first);
    break;
  }
  return attr;
}

zx_value three_gl_attribute(zx_value args) {
  zx_value a = zxv_record("isGLBufferAttribute", zxv_boolean(1), "name", zxv_string(""),
                          "version", zxv_number(0));
  bind_dirty(a);
  u_set(a, "buffer", u_at(args, 0));
  u_set(a, "type", u_at(args, 1));
  u_set(a, "itemSize", u_at(args, 2));
  u_set(a, "elementSize", u_at(args, 3));
  u_set(a, "count", u_at(args, 4));
  u_set(a, "normalized", zxv_boolean(u_int(args, 5)));
  u_set(a, "setBuffer", u_bind(modify_buffer, a, GL_BUFFER, 0));
  u_set(a, "setType", u_bind(modify_buffer, a, GL_TYPE, 0));
  u_set(a, "setItemSize", u_bind(modify_buffer, a, GL_SIZE, 0));
  u_set(a, "setCount", u_bind(modify_buffer, a, GL_COUNT, 0));
  return a;
}

static zx_value upload_callback(zx_value attr, zx_value args) {
  if (!u_is_undefined(attr)) {
    u_set(attr, "onUploadCallback", u_at(args, 0));
  }
  return attr;
}

static void bind_storage(zx_value attr) {
  u_set(attr, "onUploadCallback", zxv_bind(upload_callback, zxv_undefined()));
  u_set(attr, "onUpload", zxv_bind(upload_callback, attr));
  bind_dirty(attr);
  u_set(attr, "copy", zxv_bind(storage_copy, attr));
  u_set(attr, "copyAt", zxv_bind(storage_row, attr));
  u_number(attr, "version", 0);
  u_number(attr, "usage", 35044);
  u_set(attr, "updateRanges", zxv_array());
  u_set(attr, "setUsage", u_bind(modify_buffer, attr, USAGE, 0));
  u_set(attr, "addUpdateRange", u_bind(modify_buffer, attr, RANGE, 0));
  u_set(attr, "clearUpdateRanges", u_bind(modify_buffer, attr, CLEAR, 0));
  u_set(attr, "set", u_bind(modify_buffer, attr, SET, 0));
}

static zx_value typed_copy(zx_value input, int format) {
  if (format == RAW) {
    return input;
  }
  zx_value copy = zxv_array();
  if (zxv_is_number(input)) {
    double count = zxv_as_number(input);
    if (!isfinite(count) || count < 0 || count > 2147483647.0) {
      zxv_throw(zxv_string("Invalid attribute length"));
    }
    for (int i = 0; i < (int)count; i++) {
      u_push(copy, zxv_number(0));
    }
  } else {
    for (size_t i = 0; i < u_length(input); i++) {
      u_push(copy, zxv_number(stored(u_at_number(input, i), format)));
    }
  }
  describe_storage(copy, format);
  return copy;
}

static zx_value interleaved_op(zx_value cap, zx_value args);

static zx_value make_attribute(zx_value format_value, zx_value args) {
  int format = (int)u_value_number(format_value);
  zx_value attr = zxv_object(), source = u_at(args, 0), size = u_at(args, 1);
  int interleaved =
      u_is_object(source) && zxv_truth(u_get(source, "isInterleavedBuffer"));
  bind_row_transforms(attr, interleaved);
  u_set(attr, "name", zxv_string(""));
  u_set(attr, "itemSize", size);
  u_set(attr, "normalized", zxv_boolean(u_int(args, interleaved ? 3 : 2)));
  if (interleaved) {
    u_set(attr, "clone", u_bind(interleaved_op, attr, 0, 0));
    u_set(attr, "toJSON", u_bind(interleaved_op, attr, 1, 0));
    u_set(attr, "isInterleavedBufferAttribute", zxv_boolean(1));
    u_set(attr, "data", source);
    u_set(attr, "offset", u_at(args, 2));
    link_view_field(attr, "_format");
    link_view_field(attr, "array");
    link_view_field(attr, "count");
    bind_dirty(attr);
  } else {
    static unsigned next_attribute_id;
    zxv_define_property(attr, zxv_string("id"),
                        zxv_record("value", zxv_number(next_attribute_id++)));
    zx_value array = typed_copy(source, format);
    u_set(attr, "array", array);
    u_number(attr, "_format", format == RAW ? storage_format(array) : format);
    u_number(attr, "gpuType", 1015);
    u_set(attr, "copyArray", u_bind(modify_buffer, attr, SET, 0));
    u_set(attr, "clone", zxv_bind(attribute_clone, attr));
    u_set(attr, "toJSON", zxv_bind(attribute_json, attr));
    u_set(attr, "isBufferAttribute", zxv_boolean(1));
    u_number(attr, "count",
             u_value_number(size) > 0 ? u_length(array) / u_value_number(size) : 0);
    if (format == F16) {
      u_set(attr, "isFloat16BufferAttribute", zxv_boolean(1));
    }
    bind_storage(attr);
  }
  const char *gets[] = {"getX", "getY", "getZ", "getW"};
  const char *sets[] = {"setX", "setY", "setZ", "setW"};
  const char *tuples[] = {"setXY", "setXYZ", "setXYZW"};
  for (int i = 0; i < 4; i++) {
    u_set(attr, gets[i], u_bind(access_component, attr, 0, i));
    u_set(attr, sets[i], u_bind(access_component, attr, 1, i));
    if (i > 0) {
      u_set(attr, tuples[i - 1], u_bind(access_component, attr, i + 1, 0));
    }
  }
  u_set(attr, "getComponent", u_bind(access_component, attr, 0, -1));
  u_set(attr, "setComponent", u_bind(access_component, attr, 1, -1));
  return attr;
}

static zx_value interleaved_buffer(zx_value instanced, zx_value args) {
  zx_value data = zxv_object();
  u_set(data, "uuid", three_uuid());
  u_set(data, "isInterleavedBuffer", zxv_boolean(1));
  u_set(data, "array", u_at(args, 0));
  u_number(data, "_format", storage_format(u_at(args, 0)));
  u_set(data, "stride", u_at(args, 1));
  u_number(data, "count",
           u_at_number(args, 1) > 0 ? u_length(u_at(args, 0)) / u_at_number(args, 1)
                                    : 0);
  if (zxv_truth(instanced)) {
    u_set(data, "isInstancedInterleavedBuffer", zxv_boolean(1));
    u_set(data, "meshPerAttribute",
          u_is_undefined(u_at(args, 2)) ? zxv_number(1) : u_at(args, 2));
  }
  u_set(data, "clone", u_bind(interleaved_op, data, 0, 0));
  u_set(data, "toJSON", u_bind(interleaved_op, data, 1, 0));
  bind_storage(data);
  return data;
}

static zx_value instanced_attribute(zx_value format, zx_value args) {
  zx_value attr = make_attribute(format, args);
  u_set(attr, "isInstancedBufferAttribute", zxv_boolean(1));
  u_set(attr, "meshPerAttribute",
        u_is_undefined(u_at(args, 3)) ? zxv_number(1) : u_at(args, 3));
  return attr;
}

zx_value three_attributes(void) {
  zx_value api = zxv_object();
  const char *names[] = {"BufferAttribute",        "Int8BufferAttribute",
                         "Uint8BufferAttribute",   "Uint8ClampedBufferAttribute",
                         "Int16BufferAttribute",   "Uint16BufferAttribute",
                         "Int32BufferAttribute",   "Uint32BufferAttribute",
                         "Float16BufferAttribute", "Float32BufferAttribute"};
  for (int i = RAW; i <= F32; i++) {
    u_set(api, names[i], zxv_bind(make_attribute, zxv_number(i)));
  }
  u_set(api, "InstancedBufferAttribute",
        zxv_bind(instanced_attribute, zxv_number(RAW)));
  u_set(api, "InterleavedBufferAttribute", zxv_bind(make_attribute, zxv_number(RAW)));
  u_set(api, "InterleavedBuffer", zxv_bind(interleaved_buffer, zxv_boolean(0)));
  u_set(api, "InstancedInterleavedBuffer",
        zxv_bind(interleaved_buffer, zxv_boolean(1)));
  return api;
}

static zx_value attribute_values(zx_value attr, zx_value args) {
  (void)args;
  if (!zxv_truth(u_get(attr, "isInterleavedBufferAttribute")) &&
      !zxv_truth(u_get(attr, "normalized")) &&
      !zxv_truth(u_get(attr, "isFloat16BufferAttribute"))) {
    return u_get(attr, "array");
  }
  zx_value values = zxv_array();
  int n = (int)u_num(attr, "count"), width = (int)u_num(attr, "itemSize");
  for (int i = 0; i < n; i++) {
    int start = element_index(attr, i);
    for (int j = 0; j < width; j++) {
      u_push(values, zxv_number(read_component(attr, start + j)));
    }
  }
  return values;
}

static void attach_attribute(zx_value children, zx_value key, zx_value attr) {
  zx_value props = zxv_record("attach", key, "itemSize", u_get(attr, "itemSize"),
                              "array", zxv_bind(attribute_values, attr));
  u_push(children, u_element(zxv_string("bufferAttribute"), props, zxv_array()));
}

/* Forward only attributes understood by the scene parser. */
static int is_drawn_attribute(zx_value key, zx_value attr) {
  int size = (int)u_num(attr, "itemSize");
  if (u_is(key, "position") || u_is(key, "normal") || u_is(key, "color")) {
    return size == 3;
  }
  if (u_is(key, "skinIndex") || u_is(key, "skinWeight")) {
    return size == 4;
  }
  return (u_is(key, "uv") && size == 2) || (u_is(key, "lineDistance") && size == 1);
}

static void refresh_children(zx_value node) {
  zx_value children = zxv_array(), attrs = u_get(node, "attributes"),
           keys = zxv_keys(attrs);
  for (size_t i = 0; i < u_length(keys); i++) {
    zx_value key = u_at(keys, i), attr = zxv_get(attrs, key);
    if (!u_is_undefined(attr) && is_drawn_attribute(key, attr)) {
      attach_attribute(children, zxv_concat(zxv_string("attributes-"), key), attr);
    }
  }
  zx_value index = u_get(node, "index");
  if (!u_is_null(index)) {
    attach_attribute(children, zxv_string("index"), index);
  }
  u_set(node, "children", children);
}

static zx_value copy_fields(zx_value src) {
  zx_value keys = zxv_keys(src), out = zxv_object();
  for (size_t i = 0; i < u_length(keys); ++i) {
    zx_value key = u_at(keys, i);
    zxv_set(out, key, zxv_get(src, key));
  }
  return out;
}

static zx_value copy_attribute(zx_value attr, zx_value buffers) {
  zx_value size = u_get(attr, "itemSize"), norm = u_get(attr, "normalized");
  zx_value format = u_get(attr, "_format");
  if (zxv_truth(u_get(attr, "isInterleavedBufferAttribute"))) {
    /* Retain sharing between views, but never with the original geometry. */
    zx_value source = u_get(attr, "data"), clone = zxv_null();
    for (size_t i = 0; i < u_length(buffers); i += 2) {
      if (zxv_equal(source, u_at(buffers, i))) {
        clone = u_at(buffers, i + 1);
        break;
      }
    }
    if (!u_is_object(clone)) {
      zx_value array = duplicate_array(u_get(source, "array"));
      clone = interleaved_buffer(
          u_get(source, "isInstancedInterleavedBuffer"),
          zxv_list(array, u_get(source, "stride"), u_get(source, "meshPerAttribute")));
      u_set(clone, "usage", u_get(source, "usage"));
      u_push(buffers, source);
      u_push(buffers, clone);
    }
    return make_attribute(format, zxv_list(clone, size, u_get(attr, "offset"), norm));
  }
  zx_value data = u_get(attr, "array");
  if (u_value_number(format) == RAW) {
    data = zxv_method0(data, "slice");
  }
  zx_value copy =
      zxv_truth(u_get(attr, "isInstancedBufferAttribute"))
          ? instanced_attribute(
                format, zxv_list(data, size, norm, u_get(attr, "meshPerAttribute")))
          : make_attribute(format, zxv_list(data, size, norm));
  u_set(copy, "name", u_get(attr, "name"));
  u_set(copy, "usage", u_get(attr, "usage"));
  u_set(copy, "gpuType", u_get(attr, "gpuType"));
  return copy;
}

/* Expand indexed storage using raw components. This preserves integer
 * normalization and the offset/stride of interleaved views. */
static zx_value expand_attribute(zx_value attr, zx_value indices) {
  int size = (int)u_num(attr, "itemSize");
  zx_value src = u_get(attr, "array"), data = zxv_array();
  for (size_t i = 0; i < u_length(indices); i++) {
    int start = element_index(attr, u_int(indices, i));
    for (int j = 0; j < size; j++) {
      u_push(data, u_at(src, start + j));
    }
  }
  return make_attribute(u_get(attr, "_format"),
                        zxv_list(data, zxv_number(size), u_get(attr, "normalized")));
}

static zx_value geometry_attributes(zx_value attrs, zx_value buffers, zx_value indices,
                                    int morph) {
  zx_value keys = zxv_keys(attrs), result = zxv_object();
  for (size_t i = 0; i < u_length(keys); i++) {
    zx_value key = u_at(keys, i), source = zxv_get(attrs, key);
    if (u_is_undefined(source)) {
      continue;
    }
    zx_value list = zxv_array();
    size_t count = morph ? u_length(source) : 1;
    for (size_t j = 0; j < count; j++) {
      zx_value attr = morph ? u_at(source, j) : source;
      zx_value out = u_is_null(indices) ? copy_attribute(attr, buffers)
                                        : expand_attribute(attr, indices);
      if (morph) {
        u_push(list, out);
      } else {
        zxv_set(result, key, out);
      }
    }
    if (morph) {
      zxv_set(result, key, list);
    }
  }
  return result;
}

static zx_value copy_geometry(zx_value geo, zx_value src, int expand) {
  zx_value buffers = zxv_array(), index = u_get(src, "index");
  zx_value indices = expand ? u_get(index, "array") : zxv_null();
  u_set(geo, "attributes",
        geometry_attributes(u_get(src, "attributes"), buffers, indices, 0));
  u_set(geo, "morphAttributes",
        geometry_attributes(u_get(src, "morphAttributes"), buffers, indices, 1));
  u_set(geo, "morphTargetsRelative", u_get(src, "morphTargetsRelative"));
  zx_value old = u_get(src, "groups"), groups = zxv_array();
  for (size_t i = 0; i < u_length(old); i++) {
    u_push(groups, copy_fields(u_at(old, i)));
  }
  u_set(geo, "groups", groups);
  if (!expand) {
    u_set(geo, "index",
          u_is_object(index) ? copy_attribute(index, buffers) : zxv_null());
    u_set(geo, "name", u_get(src, "name"));
    u_set(geo, "userData", u_get(src, "userData"));
    zx_value from = u_get(src, "drawRange"), range = u_get(geo, "drawRange");
    u_set(range, "start", u_get(from, "start"));
    u_set(range, "count", u_get(from, "count"));
    if (zxv_truth(u_get(geo, "isInstancedBufferGeometry"))) {
      u_set(geo, "instanceCount", u_get(src, "instanceCount"));
    }
    const char *bounds[] = {"boundingBox", "boundingSphere"};
    for (int i = 0; i < 2; i++) {
      zx_value value = u_get(src, bounds[i]);
      u_set(geo, bounds[i],
            u_is_object(value) ? zxv_method0(value, "clone") : zxv_null());
    }
  }
  refresh_children(geo);
  return geo;
}

enum GeometryMethod {
  ATTRIBUTE_SET,
  ATTRIBUTE_GET,
  ATTRIBUTE_HAS,
  ATTRIBUTE_REMOVE,
  INDEX_SET,
  INDEX_GET,
  POINTS,
  INDIRECT_SET,
  INDIRECT_GET,
  ADD_GROUP,
  CLEAR_GROUPS,
  DRAW_RANGE,
  GEOMETRY_COPY,
  GEOMETRY_CLONE,
  NON_INDEXED,
  GEOMETRY_DISPOSE,
  GEOMETRY_NORMALS,
  GEOMETRY_UNIT_NORMALS,
  GEOMETRY_TANGENTS
};

zx_value three_buffer_geometry(zx_value instanced, zx_value attach);

// r180 accumulates area-weighted face normals in the destination format.
// Preserve rounding after each addition, including for shared vertices.
static zx_value geometry_normals(zx_value node, int compute) {
  zx_value attrs = u_get(node, "attributes"), normal = u_get(attrs, "normal"),
           position = u_get(attrs, "position");
  if (compute && u_is_undefined(position)) {
    return zxv_undefined();
  }
  if (compute && u_is_undefined(normal)) {
    normal = make_attribute(
        zxv_number(F32),
        zxv_list(zxv_number(3 * u_num(position, "count")), zxv_number(3)));
    zxv_method2(node, "setAttribute", zxv_string("normal"), normal);
  }
  if (u_is_undefined(normal)) {
    zxv_throw(zxv_string("Missing normal attribute"));
  }
  VertexRows normals = vertex_rows(normal);
  if (compute) {
    VertexRows positions = vertex_rows(position);
    zx_value index = u_get(node, "index");
    int indexed = zxv_truth(index),
        count = indexed ? (int)u_num(index, "count") : positions.count;
    for (int i = 0; i < normals.count; i++) {
      vertex_write(normals, i, zx_vec3(0, 0, 0));
    }
    for (int i = 0; i + 2 < count; i += 3) {
      int ids[3];
      ZxMathVec3 points[3];
      for (int j = 0; j < 3; j++) {
        ids[j] =
            indexed ? (int)read_component(index, element_index(index, i + j)) : i + j;
        if (ids[j] < 0 || ids[j] >= positions.count || ids[j] >= normals.count) {
          zxv_throw(zxv_string("Vertex index out of range"));
        }
        points[j] = vertex_read(positions, ids[j]);
      }
      ZxMathVec3 face = zx_vec3_cross(zx_vec3_sub(points[2], points[1]),
                                      zx_vec3_sub(points[0], points[1]));
      for (int j = 0; j < 3; j++) {
        int id = ids[j];
        vertex_write(normals, id,
                     indexed ? zx_vec3_add(vertex_read(normals, id), face) : face);
      }
    }
  }
  for (int i = 0; i < normals.count; i++) {
    vertex_write(normals, i, zx_vec3_unit(vertex_read(normals, i)));
  }
  if (compute) {
    u_set(normal, "needsUpdate", zxv_boolean(1));
  }
  return zxv_undefined();
}

#include "tangents.h"

static zx_value geometry_method(zx_value captures, zx_value args) {
  zx_value node = u_at(captures, 0), attrs = u_get(node, "attributes"),
           arg = u_at(args, 0);
  int op = u_int(captures, 1);
  switch (op) {
  case GEOMETRY_TANGENTS:
    return geometry_tangents(node);
  case GEOMETRY_NORMALS:
  case GEOMETRY_UNIT_NORMALS:
    return geometry_normals(node, op == GEOMETRY_NORMALS);
  case INDIRECT_SET:
    u_set(node, "indirect", arg);
    return node;
  case INDIRECT_GET:
    return u_get(node, "indirect");
  case ADD_GROUP:
    u_push(u_get(node, "groups"),
           zxv_record("start", arg, "count", u_at(args, 1), "materialIndex",
                      three_option(u_at(args, 2), 0)));
    return zxv_undefined();
  case CLEAR_GROUPS:
    u_set(node, "groups", zxv_array());
    return zxv_undefined();
  case DRAW_RANGE: {
    zx_value range = u_get(node, "drawRange");
    u_set(range, "start", arg);
    u_set(range, "count", u_at(args, 1));
    return zxv_undefined();
  }
  case GEOMETRY_COPY:
    return copy_geometry(node, arg, 0);
  case GEOMETRY_CLONE: {
    zx_value dest = three_buffer_geometry(u_get(node, "isInstancedBufferGeometry"),
                                          u_at(captures, 2));
    return copy_geometry(dest, node, 0);
  }
  case NON_INDEXED:
    if (u_is_null(u_get(node, "index"))) {
      return node;
    }
    return copy_geometry(three_buffer_geometry(zxv_boolean(0), u_at(captures, 2)), node,
                         1);
  case GEOMETRY_DISPOSE:
    return zxv_call1(u_get(node, "dispatchEvent"),
                     zxv_record("type", zxv_string("dispose")));
  }
  if (op == ATTRIBUTE_GET) {
    return zxv_get(attrs, arg);
  }
  if (op == ATTRIBUTE_HAS) {
    return zxv_boolean(!u_is_undefined(zxv_get(attrs, arg)));
  }
  if (op == INDEX_GET) {
    return u_get(node, "index");
  }
  if (op == INDEX_SET) {
    if (zxv_is_array(arg)) {
      int format = U16;
      for (size_t i = 0; i < u_length(arg); i++) {
        if (u_at_number(arg, i) >= 65535) {
          format = U32;
        }
      }
      arg = make_attribute(zxv_number(format), zxv_list(arg, zxv_number(1)));
    }
    u_set(node, "index", arg);
  } else if (op == POINTS) {
    zx_value positions = zxv_array();
    for (size_t i = 0; i < u_length(arg); i++) {
      zx_value p = u_at(arg, i);
      u_push(positions, u_get(p, "x"));
      u_push(positions, u_get(p, "y"));
      u_push(positions, zxv_number(u_num(p, "z")));
    }
    u_set(attrs, "position",
          make_attribute(zxv_number(F32), zxv_list(positions, zxv_number(3))));
  } else {
    zxv_set(attrs, arg, op == ATTRIBUTE_SET ? u_at(args, 1) : zxv_undefined());
  }
  refresh_children(node);
  return node;
}

#include "buffer_json.h"
static int next_geometry_id;

zx_value three_buffer_geometry(zx_value instanced, zx_value attach) {
  zx_value node = u_element(zxv_string("bufferGeometry"), zxv_object(), zxv_array());
  u_set(node, "type",
        zxv_truth(instanced) ? zxv_string("InstancedBufferGeometry")
                             : zxv_string("BufferGeometry"));
  attach_events(node);
  zxv_define_property(node, zxv_string("id"),
                      zxv_record("value", zxv_number(next_geometry_id++)));
  u_set(node, "uuid", three_uuid());
  u_set(node, "name", zxv_string(""));
  u_set(node, "userData", zxv_object());
  u_set(node, "indirect", zxv_null());
  u_set(node, "morphAttributes", zxv_object());
  u_set(node, "morphTargetsRelative", zxv_boolean(0));
  u_set(node, "groups", zxv_array());
  u_set(node, "drawRange",
        zxv_record("start", zxv_number(0), "count", zxv_number(INFINITY)));
  u_set(node, "boundingBox", zxv_null());
  u_set(node, "boundingSphere", zxv_null());
  u_set(node, "attributes", zxv_object());
  u_set(node, "index", zxv_null());
  u_set(node, "isBufferGeometry", zxv_boolean(1));
  u_set(node, "toJSON", zxv_bind(geometry_json, node));
  if (zxv_truth(instanced)) {
    u_set(node, "isInstancedBufferGeometry", zxv_boolean(1));
    u_number(node, "instanceCount", INFINITY);
  }
  const char *methods[] = {"setAttribute",
                           "getAttribute",
                           "hasAttribute",
                           "deleteAttribute",
                           "setIndex",
                           "getIndex",
                           "setFromPoints",
                           "setIndirect",
                           "getIndirect",
                           "addGroup",
                           "clearGroups",
                           "setDrawRange",
                           "copy",
                           "clone",
                           "toNonIndexed",
                           "dispose",
                           "computeVertexNormals",
                           "normalizeNormals",
                           "computeTangents"};
  for (int i = ATTRIBUTE_SET; i <= GEOMETRY_TANGENTS; i++) {
    u_set(node, methods[i],
          zxv_bind(geometry_method, zxv_list(node, zxv_number(i), attach)));
  }
  return zxv_call1(attach, node);
}

#include "solids.h"
