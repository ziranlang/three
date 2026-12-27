#ifndef THREE_COLOR_SPACES_H
#define THREE_COLOR_SPACES_H

/* r180 uses shared Rec.709 primaries for linear and display sRGB. Custom
 * spaces with different primaries pass through XYZ in linear light. */
static zx_value manage_color(zx_value captured, zx_value args) {
  zx_value manager = u_at(captured, 0), obj = u_at(args, 0),
           spaces = u_get(manager, "spaces");
  int op = u_int(captured, 1);
  zx_value working = u_get(manager, "workingColorSpace");
  zx_value from = op == 2 ? working : u_at(args, 1), to = op == 1   ? working
                                                          : op == 2 ? u_at(args, 1)
                                                                    : u_at(args, 2);
  if (!zxv_truth(u_get(manager, "enabled")) || !zxv_truth(from) || !zxv_truth(to) ||
      zxv_equal(from, to)) {
    return obj;
  }
  zx_value source = zxv_get(spaces, from), target = zxv_get(spaces, to);
  if (!u_is_object(source) || !u_is_object(target)) {
    zxv_throw(zxv_string("Unsupported color space"));
    return obj;
  }
  if (u_is(u_get(source, "transfer"), "srgb")) {
    zxv_method0(obj, "convertSRGBToLinear");
  }
  if (!zxv_equal(u_get(source, "primaries"), u_get(target, "primaries"))) {
    zxv_method1(obj, "applyMatrix3", u_get(source, "toXYZ"));
    zxv_method1(obj, "applyMatrix3", u_get(target, "fromXYZ"));
  }
  if (u_is(u_get(target, "transfer"), "srgb")) {
    zxv_method0(obj, "convertLinearToSRGB");
  }
  return obj;
}

enum { CMS_DEFINE, CMS_PRIMARY, CMS_TRANSFER, CMS_MODE, CMS_LUMINANCE };

static zx_value space_query(zx_value captured, zx_value args) {
  zx_value manager = u_at(captured, 0), arg = u_at(args, 0),
           spaces = u_get(manager, "spaces");
  int op = u_int(captured, 1);
  if (op == CMS_DEFINE) {
    zx_value keys = zxv_keys(arg);
    for (size_t i = 0; i < u_length(keys); i++) {
      zx_value key = u_at(keys, i);
      zxv_set(spaces, key, zxv_get(arg, key));
    }
    return zxv_undefined();
  }
  if (op == CMS_TRANSFER && u_is(arg, "")) {
    return zxv_string("linear");
  }
  zx_value name = op == CMS_LUMINANCE ? u_at(args, 1) : arg;
  if (op == CMS_LUMINANCE && u_is_undefined(name)) {
    name = u_get(manager, "workingColorSpace");
  }
  zx_value space = zxv_get(spaces, name);
  if (!u_is_object(space)) {
    zxv_throw(zxv_string("Unsupported color space"));
    return zxv_undefined();
  }
  if (op == CMS_PRIMARY) {
    return u_get(space, "primaries");
  }
  if (op == CMS_TRANSFER) {
    return u_get(space, "transfer");
  }
  if (op == CMS_LUMINANCE) {
    return zxv_method1(arg, "fromArray", u_get(space, "luminanceCoefficients"));
  }
  zx_value output = u_get(space, "outputColorSpaceConfig");
  if (!u_is_object(output)) {
    zxv_throw(zxv_string("Missing output color space configuration"));
  }
  zx_value mode = u_get(output, "toneMappingMode");
  return zxv_truth(mode) ? mode : zxv_string("standard");
}

static zx_value color_manager(void) {
  zx_value spaces = zxv_object();
  zx_value primaries = zxv_list(zxv_number(.64), zxv_number(.33), zxv_number(.3),
                                zxv_number(.6), zxv_number(.15), zxv_number(.06));
  zx_value d65 = zxv_list(zxv_number(.3127), zxv_number(.329));
  zx_value luminance =
      zxv_list(zxv_number(.2126), zxv_number(.7152), zxv_number(.0722));
  zx_value forward = matrix(
      3, zxv_list(zxv_number(.4123908), zxv_number(.3575843), zxv_number(.1804808),
                  zxv_number(.2126390), zxv_number(.7151687), zxv_number(.0721923),
                  zxv_number(.0193308), zxv_number(.1191948), zxv_number(.9505322)));
  zx_value inverse = matrix(
      3, zxv_list(zxv_number(3.2409699), zxv_number(-1.5373832), zxv_number(-.4986108),
                  zxv_number(-.9692436), zxv_number(1.8759675), zxv_number(.0415551),
                  zxv_number(.0556301), zxv_number(-.2039770), zxv_number(1.0569715)));
  for (int i = 0; i < 2; i++) {
    zx_value space = zxv_record(
        "primaries", primaries, "whitePoint", d65, "transfer",
        zxv_string(i ? "srgb" : "linear"), "toXYZ", forward, "fromXYZ", inverse,
        "luminanceCoefficients", luminance, "outputColorSpaceConfig",
        zxv_record("drawingBufferColorSpace", zxv_string("srgb")));
    if (!i) {
      u_set(space, "workingColorSpaceConfig",
            zxv_record("unpackColorSpace", zxv_string("srgb")));
    }
    u_set(spaces, i ? "srgb" : "srgb-linear", space);
  }
  zx_value manager =
      zxv_record("enabled", zxv_boolean(1), "workingColorSpace",
                 zxv_string("srgb-linear"), "names", color_names(), "spaces", spaces);
  u_set(manager, "convert", u_bind(manage_color, manager, 0, 0));
  u_set(manager, "colorSpaceToWorking", u_bind(manage_color, manager, 1, 0));
  u_set(manager, "workingToColorSpace", u_bind(manage_color, manager, 2, 0));
  u_set(manager, "toWorkingColorSpace", u_get(manager, "colorSpaceToWorking"));
  u_set(manager, "fromWorkingColorSpace", u_get(manager, "workingToColorSpace"));
  const char *names[] = {"define", "getPrimaries", "getTransfer", "getToneMappingMode",
                         "getLuminanceCoefficients"};
  for (int i = 0; i <= CMS_LUMINANCE; i++) {
    u_set(manager, names[i], u_bind(space_query, manager, i, 0));
  }
  /* As in r180, reuse one temporary for non-mutating color queries. */
  u_set(manager, "_conversionColor", color(manager, zxv_array()));
  return manager;
}
#endif
