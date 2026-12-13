/* Portable numeric storage shared by all frontends. Attributes can point into
 * an interleaved buffer. Only the renderer-facing view is deinterleaved. */
#include "../ui/components.h"

enum Format { RAW, I8, U8, CLAMPED, I16, U16, I32, U32, F16, F32 };

static double single_precision(double v) {
  if (v == 0 || !isfinite(v)) {
    return v;
  }
  int exponent;
  frexp(fabs(v), &exponent);
  double step = ldexp(1, exponent < -125 ? -149 : exponent - 24);
  double rounded = rint(v / step) * step;
  return fabs(rounded) > 3.4028234663852886e38 ? copysign(INFINITY, v) : rounded;
}

/* Three's conversion truncates the low bits of a float32 mantissa and
 * saturates magnitudes outside the finite binary16 range. */
static int half_bits(double v) {
  if (isnan(v)) {
    return 0x7e00;
  }
  int sign = signbit(v) ? 0x8000 : 0;
  double x = single_precision(fmin(65504, fabs(v)));
  if (x < 1.0 / 16384) {
    return sign + (int)floor(x * 16777216);
  }
  int exponent;
  double mantissa = frexp(x, &exponent);
  return sign + (exponent + 14) * 1024 + (int)floor(mantissa * 2048 - 1024);
}

static double half_value(int bits) {
  int exponent = (bits >> 10) & 31, fraction = bits & 1023;
  double sign = bits & 32768 ? -1 : 1;
  if (exponent == 31) {
    return fraction ? NAN : sign * INFINITY;
  }
  if (!exponent) {
    return sign * fraction / 16777216;
  }
  return sign * ldexp(1024 + fraction, exponent - 25);
}

static zx_value convert_half(zx_value direction, zx_value arguments) {
  return zxv_number(zxv_truth(direction) ? half_value(u_int(arguments, 0))
                                         : half_bits(u_at_number(arguments, 0)));
}

zx_value three_data_utils(void) {
  return zxv_record("toHalfFloat", zxv_bind(convert_half, zxv_boolean(0)),
                    "fromHalfFloat", zxv_bind(convert_half, zxv_boolean(1)));
}

static double modulus(int format) {
  if (format == I8 || format == U8 || format == CLAMPED) {
    return 256;
  }
  if (format == I16 || format == U16 || format == F16) {
    return 65536;
  }
  return 4294967296.0;
}

static int is_signed(int format) {
  return format == I8 || format == I16 || format == I32;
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

static void bind_storage(zx_value attr) {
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
  return copy;
}

static zx_value make_attribute(zx_value format_value, zx_value args) {
  int format = (int)u_value_number(format_value);
  zx_value attr = zxv_object(), source = u_at(args, 0), size = u_at(args, 1);
  int interleaved =
      u_is_object(source) && zxv_truth(u_get(source, "isInterleavedBuffer"));
  zx_value array = interleaved ? u_get(source, "array") : typed_copy(source, format);
  u_set(attr, "name", zxv_string(""));
  u_set(attr, "array", array);
  u_set(attr, "itemSize", size);
  u_set(attr, "_format", format_value);
  u_set(attr, "normalized", zxv_boolean(u_int(args, interleaved ? 3 : 2)));
  if (interleaved) {
    u_set(attr, "isInterleavedBufferAttribute", zxv_boolean(1));
    u_set(attr, "data", source);
    u_set(attr, "offset", u_at(args, 2));
    u_set(attr, "count", u_get(source, "count"));
  } else {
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
  u_set(data, "isInterleavedBuffer", zxv_boolean(1));
  u_set(data, "array", u_at(args, 0));
  u_set(data, "stride", u_at(args, 1));
  u_number(data, "count",
           u_at_number(args, 1) > 0 ? u_length(u_at(args, 0)) / u_at_number(args, 1)
                                    : 0);
  if (zxv_truth(instanced)) {
    u_set(data, "isInstancedInterleavedBuffer", zxv_boolean(1));
    u_set(data, "meshPerAttribute",
          u_is_undefined(u_at(args, 2)) ? zxv_number(1) : u_at(args, 2));
  }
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

static void refresh_children(zx_value node) {
  zx_value children = zxv_array(), attrs = u_get(node, "attributes"),
           keys = zxv_keys(attrs);
  for (size_t i = 0; i < u_length(keys); i++) {
    zx_value key = u_at(keys, i), attr = zxv_get(attrs, key);
    if (!u_is_undefined(attr)) {
      attach_attribute(children, zxv_concat(zxv_string("attributes-"), key), attr);
    }
  }
  zx_value index = u_get(node, "index");
  if (!u_is_null(index)) {
    attach_attribute(children, zxv_string("index"), index);
  }
  u_set(node, "children", children);
}

enum GeometryMethod {
  ATTRIBUTE_SET,
  ATTRIBUTE_GET,
  ATTRIBUTE_HAS,
  ATTRIBUTE_REMOVE,
  INDEX_SET,
  INDEX_GET,
  POINTS,
  TRANSLATE,
  SCALE
};

static zx_value geometry_method(zx_value captures, zx_value args) {
  zx_value node = u_at(captures, 0), attrs = u_get(node, "attributes"),
           arg = u_at(args, 0);
  int op = u_int(captures, 1);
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
  } else if (op == SCALE || op == TRANSLATE) {
    zx_value pos = u_get(attrs, "position");
    if (!u_is_undefined(pos)) {
      for (int i = 0; i < (int)u_num(pos, "count"); i++) {
        int start = element_index(pos, i);
        for (int j = 0; j < 3; j++) {
          double value = read_component(pos, start + j), operand = u_at_number(args, j);
          write_component(pos, start + j,
                          op == SCALE ? value * operand : value + operand);
        }
      }
      u_number(pos, "version", u_num(pos, "version") + 1);
    }
    return node;
  } else {
    zxv_set(attrs, arg, op == ATTRIBUTE_SET ? u_at(args, 1) : zxv_undefined());
  }
  refresh_children(node);
  return node;
}

zx_value three_buffer_geometry(zx_value instanced) {
  zx_value node = u_element(zxv_string("bufferGeometry"), zxv_object(), zxv_array());
  u_set(node, "type",
        zxv_truth(instanced) ? zxv_string("InstancedBufferGeometry")
                             : zxv_string("BufferGeometry"));
  u_set(node, "attributes", zxv_object());
  u_set(node, "index", zxv_null());
  u_set(node, "isBufferGeometry", zxv_boolean(1));
  if (zxv_truth(instanced)) {
    u_set(node, "isInstancedBufferGeometry", zxv_boolean(1));
    u_number(node, "instanceCount", INFINITY);
  }
  const char *methods[] = {"setAttribute",    "getAttribute", "hasAttribute",
                           "deleteAttribute", "setIndex",     "getIndex",
                           "setFromPoints",   "translate",    "scale"};
  for (int i = ATTRIBUTE_SET; i <= SCALE; i++) {
    u_set(node, methods[i], u_bind(geometry_method, node, i, 0));
  }
  return node;
}
