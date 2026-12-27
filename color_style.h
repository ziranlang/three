#ifndef THREE_COLOR_STYLE_H
#define THREE_COLOR_STYLE_H

/* Three r180 CSS functional syntax uses comma-separated unsigned components.
 * Invalid styles leave the original color intact. Alpha does not affect RGB. */
static void color_space_skip(zx_value text, int *index) {
  while (*index < (int)u_length(text)) {
    unsigned ch = u_code(text, *index);
    if (ch != ' ' && (ch < 9 || ch > 13) && ch != 160 && ch != 0xfeff && ch != 0x1680 &&
        !(ch >= 0x2000 && ch <= 0x200a) && ch != 0x2028 && ch != 0x2029 &&
        ch != 0x202f && ch != 0x205f && ch != 0x3000) {
      break;
    }
    (*index)++;
  }
}

static int color_component(zx_value text, int *index, int decimal, double *value) {
  int digits = 0, fraction = 0;
  double v = 0, divisor = 1;
  while (*index < (int)u_length(text)) {
    unsigned c = u_code(text, *index);
    if (c == '.' && decimal && !fraction) {
      fraction = 1;
      digits = 0;
    } else if (c >= '0' && c <= '9') {
      v = 10 * v + (c - '0');
      if (fraction) {
        divisor *= 10;
      }
      digits++;
    } else {
      break;
    }
    (*index)++;
  }
  if (!digits) {
    return 0;
  }
  *value = v / divisor;
  return 1;
}

static zx_value functional_color(zx_value obj, zx_value text, zx_value space, int hsl,
                                 int start) {
  int percent = 0, at = start;
  double values[4];
  for (int i = 0; i < 4; i++) {
    color_space_skip(text, &at);
    if (!color_component(text, &at, hsl || i == 3, &values[i])) {
      return obj;
    }
    int suffix = u_code(text, at) == '%';
    if (i == 0) {
      percent = suffix;
    }
    if (suffix != (i == 3 ? 0 : hsl ? i > 0 : percent)) {
      return obj;
    }
    at += suffix;
    color_space_skip(text, &at);
    if (i >= 2 && u_code(text, at) == ')') {
      if (hsl) {
        return zxv_invoke(u_get(obj, "setHSL"), zxv_number(values[0] / 360),
                          zxv_number(values[1] / 100), zxv_number(values[2] / 100),
                          space);
      }
      double max = percent ? 100 : 255;
      return zxv_invoke(u_get(obj, "setRGB"), zxv_number(fmin(values[0], max) / max),
                        zxv_number(fmin(values[1], max) / max),
                        zxv_number(fmin(values[2], max) / max), space);
    }
    if (u_code(text, at) != ',') {
      return obj;
    }
    at++;
  }
  return obj;
}

static zx_value color_json(zx_value obj, zx_value args) {
  (void)args;
  return zxv_method0(obj, "getHex");
}

static zx_value color_style(zx_value obj, zx_value manager, int op, zx_value args) {
  zx_value arg = u_at(args, 0), second = u_at(args, 1), space = second;
  const char *keys[] = {"r", "g", "b"};
  if (op == COLOR_NAME || op == COLOR_STYLE) {
    if (u_is_undefined(space)) {
      space = zxv_string("srgb");
    }
    if (op == COLOR_NAME) {
      zx_value value =
          zxv_get(u_get(manager, "names"), zxv_method0(arg, "toLowerCase"));
      return zxv_is_number(value) ? zxv_method2(obj, "setHex", value, space) : obj;
    }
    const char *prefix[] = {"rgb(", "rgba(", "hsl(", "hsla("};
    for (int i = 0; i < 4; i++) {
      if (zxv_truth(zxv_method1(arg, "startsWith", zxv_string(prefix[i])))) {
        return functional_color(obj, arg, space, i >= 2, 4 + i % 2);
      }
    }
    int packed = color_value(manager, arg);
    return packed < 0 ? obj : zxv_method2(obj, "setHex", zxv_number(packed), space);
  }
  if (op == COLOR_MATRIX) {
    zx_value m = u_get(arg, "elements");
    double r = u_num(obj, "r"), g = u_num(obj, "g"), b = u_num(obj, "b");
    for (int i = 0; i < 3; i++) {
      u_number(obj, keys[i],
               u_at_number(m, i) * r + u_at_number(m, i + 3) * g +
                   u_at_number(m, i + 6) * b);
    }
    return obj;
  }
  if (op == COLOR_HSL) {
    double hls[] = {zx_color_unit(u_at_number(args, 0)),
                    zx_color_clamp(u_at_number(args, 2)),
                    zx_color_clamp(u_at_number(args, 1))},
           rgb[3];
    zx_color_convert(ZX_HLS_TO_RGB, hls, rgb);
    return zxv_invoke(u_get(obj, "setRGB"), zxv_number(rgb[0]), zxv_number(rgb[1]),
                      zxv_number(rgb[2]), u_at(args, 3));
  }
  if (op == COLOR_HSL_ADD || op == COLOR_HSL_MIX) {
    zx_value a = zxv_method1(obj, "getHSL", zxv_object());
    zx_value b = op == COLOR_HSL_MIX ? zxv_method1(arg, "getHSL", zxv_object())
                                     : zxv_undefined();
    const char *fields[] = {"h", "s", "l"};
    double result[3];
    for (int i = 0; i < 3; i++) {
      double v = u_num(a, fields[i]), t = u_at_number(args, 1);
      result[i] = op == COLOR_HSL_MIX ? (1 - t) * v + t * u_num(b, fields[i])
                                      : v + u_at_number(args, i);
    }
    return zxv_method3(obj, "setHSL", zxv_number(result[0]), zxv_number(result[1]),
                       zxv_number(result[2]));
  }
  if (op == COLOR_STYLE_OUT) {
    space = u_is_undefined(arg) ? zxv_string("srgb") : arg;
  }
  if (u_is_undefined(space)) {
    space = u_get(manager, "workingColorSpace");
  }
  zx_value converted =
      zxv_method2(manager, "workingToColorSpace",
                  zxv_method1(u_get(manager, "_conversionColor"), "copy", obj), space);
  if (op == COLOR_RGB_OUT) {
    for (int i = 0; i < 3; i++) {
      u_set(arg, keys[i], u_get(converted, keys[i]));
    }
    return arg;
  }
  if (op == COLOR_STYLE_OUT) {
    int srgb = u_is(space, "srgb");
    zx_value output =
        srgb ? zxv_string("rgb(") : zxv_concat(zxv_string("color("), space);
    for (int i = 0; i < 3; i++) {
      double v = u_num(converted, keys[i]);
      if (srgb) {
        output = u_number_suffix(output, floor(v * 255 + .5), i < 2 ? "," : "");
      } else {
        output = zxv_concat(u_suffix(output, " "),
                            zxv_method1(zxv_number(v), "toFixed", zxv_number(3)));
      }
    }
    return u_suffix(output, ")");
  }
  double rgb[] = {u_num(converted, "r"), u_num(converted, "g"), u_num(converted, "b")},
         hls[3];
  zx_color_convert(ZX_RGB_TO_HLS, rgb, hls);
  u_number(arg, "h", hls[0]);
  u_number(arg, "s", hls[2]);
  u_number(arg, "l", hls[1]);
  return arg;
}
#endif
