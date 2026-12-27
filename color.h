#ifndef THREE_COLOR_H
#define THREE_COLOR_H
#include "core.h"
#include "color_names.h"
#include "matrices.h"
#include "../color/ziran_color.h"

/* Three r180 works in linear sRGB. The coefficients and rounding match
 * the r180 transfer functions, including their approximation of 1/2.4. */
static double decode_srgb(double x) {
  return x < .04045 ? x * .0773993808 : pow(x * .9478672986 + .0521327014, 2.4);
}

static double encode_srgb(double x) {
  return x < .0031308 ? 12.92 * x : 1.055 * pow(x, .41666) - .055;
}

static int color_value(zx_value manager, zx_value input) {
  if (zxv_is_number(input)) {
    return (int)floor(u_value_number(input)) & 0xffffff;
  }
  if (!zxv_is_string(input)) {
    return -1;
  }
  if (u_code(input, 0) != '#') {
    zx_value named =
        zxv_get(u_get(manager, "names"), zxv_method0(input, "toLowerCase"));
    return zxv_is_number(named) ? (int)u_value_number(named) : -1;
  }
  int length = (int)u_length(input) - 1;
  if (length != 3 && length != 6) {
    return -1;
  }
  int value = 0;
  for (int i = 1; i <= length; i++) {
    int c = u_code(input, i);
    if (c >= 'A' && c <= 'F') {
      c += 'a' - 'A';
    }
    if (c >= '0' && c <= '9') {
      c -= '0';
    } else if (c >= 'a' && c <= 'f') {
      c = c - 'a' + 10;
    } else {
      return -1;
    }
    value = length == 3 ? value * 256 + c * 17 : value * 16 + c;
  }
  return value;
}

static zx_value hex_string(int value) {
  zx_value result = zxv_string("");
  for (int i = 20; i >= 0; i -= 4) {
    int c = (value >> i) & 15;
    result = zxv_concat(result, zxv_char(c < 10 ? '0' + c : 'a' + c - 10));
  }
  return result;
}

enum {
  COLOR_SET,
  COLOR_RGB,
  COLOR_HEX,
  COLOR_COPY,
  COLOR_CLONE,
  COLOR_GET,
  COLOR_STRING,
  COLOR_LINEAR,
  COLOR_SRGB,
  COLOR_ADD,
  COLOR_SUB,
  COLOR_MUL,
  COLOR_SCALE,
  COLOR_LERP,
  COLOR_ARRAY,
  COLOR_FROM,
  COLOR_EQUAL,
  COLOR_SCALAR,
  COLOR_ADD_SCALAR,
  COLOR_ADD_TWO,
  COLOR_INTERPOLATE,
  COLOR_FROM_VECTOR,
  COLOR_ATTRIBUTE,
  COLOR_DECODE,
  COLOR_ENCODE,
  COLOR_RGB_OUT,
  COLOR_MATRIX,
  COLOR_NAME,
  COLOR_STYLE,
  COLOR_STYLE_OUT,
  COLOR_HSL,
  COLOR_HSL_OUT,
  COLOR_HSL_ADD,
  COLOR_HSL_MIX
};

static zx_value color(zx_value manager, zx_value args);

#include "color_style.h"

static zx_value color_op(zx_value captured, zx_value args) {
  zx_value obj = u_at(captured, 0), manager = u_at(captured, 1), arg = u_at(args, 0);
  int op = u_int(captured, 2), enabled = zxv_truth(u_get(manager, "enabled"));
  const char *keys[] = {"r", "g", "b"};
  if (op == COLOR_CLONE) {
    return color(manager, zxv_list(obj));
  }
  if (op == COLOR_SET) {
    if (!u_is_undefined(u_at(args, 1)) && !u_is_undefined(u_at(args, 2))) {
      op = COLOR_RGB;
    } else if (u_is_object(arg) && zxv_truth(u_get(arg, "isColor"))) {
      op = COLOR_COPY;
    } else if (zxv_is_string(arg)) {
      op = COLOR_STYLE;
    } else {
      op = COLOR_HEX;
    }
  }
  if (op >= COLOR_RGB_OUT) {
    return color_style(obj, manager, op, args);
  }
  int packed = 0;
  if (op == COLOR_HEX) {
    packed = color_value(manager, arg);
    if (packed < 0) {
      return obj;
    }
  }
  if (op == COLOR_ARRAY && u_is_undefined(arg)) {
    arg = zxv_array();
  }
  zx_value source = obj;
  if (op == COLOR_GET || op == COLOR_STRING) {
    zx_value to = u_is_undefined(arg) ? zxv_string("srgb") : arg;
    if (enabled && !zxv_equal(to, u_get(manager, "workingColorSpace"))) {
      source =
          zxv_method2(manager, "workingToColorSpace",
                      zxv_method1(u_get(manager, "_conversionColor"), "copy", obj), to);
    }
  }
  for (int i = 0; i < 3; i++) {
    double v = u_num(source, keys[i]);
    double input = u_is_object(arg) ? u_num(arg, keys[i]) : u_value_number(arg);
    if (op == COLOR_GET || op == COLOR_STRING) {
      packed = packed * 256 + (int)floor(u_max(0, u_min(1, v)) * 255 + .5);
      continue;
    }
    switch (op) {
    case COLOR_RGB:
      v = u_at_number(args, i);
      break;
    case COLOR_HEX:
      v = ((packed >> (16 - i * 8)) & 255) / 255.;
      break;
    case COLOR_SCALAR:
    case COLOR_COPY:
      v = input;
      break;
    case COLOR_DECODE:
      v = decode_srgb(input);
      break;
    case COLOR_ENCODE:
      v = encode_srgb(input);
      break;
    case COLOR_ADD_TWO:
      v = input + u_num(u_at(args, 1), keys[i]);
      break;
    case COLOR_INTERPOLATE:
      v = input + (u_num(u_at(args, 1), keys[i]) - input) * u_at_number(args, 2);
      break;
    case COLOR_FROM_VECTOR: {
      const char *axis[] = {"x", "y", "z"};
      v = u_num(arg, axis[i]);
      break;
    }
    case COLOR_ATTRIBUTE: {
      const char *getter[] = {"getX", "getY", "getZ"};
      v = u_value_number(zxv_call1(u_get(arg, getter[i]), u_at(args, 1)));
      break;
    }
    case COLOR_LINEAR:
      v = decode_srgb(v);
      break;
    case COLOR_SRGB:
      v = encode_srgb(v);
      break;
    case COLOR_ADD_SCALAR:
    case COLOR_ADD:
      v += input;
      break;
    case COLOR_SUB:
      v = u_max(0, v - input);
      break;
    case COLOR_MUL:
    case COLOR_SCALE:
      v *= input;
      break;
    case COLOR_LERP:
      v += (input - v) * u_at_number(args, 1);
      break;
    case COLOR_EQUAL:
      if (v != input) {
        return zxv_boolean(0);
      }
      continue;
    case COLOR_FROM:
      v = u_at_number(arg, i + u_int(args, 1));
      break;
    case COLOR_ARRAY:
      zxv_set(arg, zxv_number(i + u_int(args, 1)), zxv_number(v));
      continue;
    }
    u_number(obj, keys[i], v);
  }
  if (op == COLOR_EQUAL) {
    return zxv_boolean(1);
  }
  if (enabled && (op == COLOR_HEX || op == COLOR_RGB)) {
    zx_value space = u_at(args, op == COLOR_HEX ? 1 : 3);
    if (u_is_undefined(space)) {
      space =
          op == COLOR_HEX ? zxv_string("srgb") : u_get(manager, "workingColorSpace");
    }
    return zxv_method2(manager, "colorSpaceToWorking", obj, space);
  }
  if (op == COLOR_GET) {
    return zxv_number(packed);
  }
  if (op == COLOR_STRING) {
    return hex_string(packed);
  }
  return op == COLOR_ARRAY ? arg : obj;
}

static zx_value color(zx_value manager, zx_value args) {
  zx_value obj = zxv_record("isColor", zxv_boolean(1), "r", zxv_number(1), "g",
                            zxv_number(1), "b", zxv_number(1));
  const char *names[] = {"set",
                         "setRGB",
                         "setHex",
                         "copy",
                         "clone",
                         "getHex",
                         "getHexString",
                         "convertSRGBToLinear",
                         "convertLinearToSRGB",
                         "add",
                         "sub",
                         "multiply",
                         "multiplyScalar",
                         "lerp",
                         "toArray",
                         "fromArray",
                         "equals",
                         "setScalar",
                         "addScalar",
                         "addColors",
                         "lerpColors",
                         "setFromVector3",
                         "fromBufferAttribute",
                         "copySRGBToLinear",
                         "copyLinearToSRGB",
                         "getRGB",
                         "applyMatrix3",
                         "setColorName",
                         "setStyle",
                         "getStyle",
                         "setHSL",
                         "getHSL",
                         "offsetHSL",
                         "lerpHSL"};
  for (int i = 0; i <= COLOR_HSL_MIX; i++) {
    u_set(obj, names[i], zxv_bind(color_op, zxv_list(obj, manager, zxv_number(i))));
  }
  u_set(obj, "toJSON", zxv_bind(color_json, obj));
  if (u_length(args)) {
    zxv_call(u_get(obj, "set"), args);
  }
  return obj;
}

#include "color_spaces.h"
#endif
