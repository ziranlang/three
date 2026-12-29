#ifndef THREE_VIEWS_H
#define THREE_VIEWS_H
#include "world.h"
#include "matrices.h"

#define HALF_DEG 0.008726646259971648

enum {
  CAM_BASE,
  CAM_PERSP,
  CAM_ORTHO,
  CAM_ARRAY,
  CAM_STEREO,
  CAM_CUBE,
  CONTROL,
  XR_CONTROL,
  LOD_NODE,
  AREA_LIGHT,
  PROBE_LIGHT
};

static zx_value make_view(zx_value context, zx_value args);

static const char *view_name(int k) {
  const char *names[] = {"Camera",        "PerspectiveCamera", "OrthographicCamera",
                         "ArrayCamera",   "StereoCamera",      "CubeCamera",
                         "Controls",      "WebXRController",   "LOD",
                         "RectAreaLight", "LightProbe"};
  return names[k];
}

static void projection(zx_value cam, int ortho) {
  double n = u_num(cam, "near"), f = u_num(cam, "far"), zoom = u_num(cam, "zoom"), w, h,
         l, t;
  if (ortho) {
    double r = u_num(cam, "right"), b = u_num(cam, "bottom");
    l = u_num(cam, "left");
    t = u_num(cam, "top");
    w = (r - l) / zoom;
    h = (t - b) / zoom;
    l = (l + r - w) / 2;
    t = (t + b + h) / 2;
  } else {
    t = n * tan(u_num(cam, "fov") * HALF_DEG) / zoom;
    h = 2 * t;
    w = h * u_num(cam, "aspect");
    l = -w / 2 + n * u_num(cam, "filmOffset") /
                     (u_num(cam, "filmGauge") * fmin(1, u_num(cam, "aspect")));
  }
  zx_value view = u_get(cam, "view");
  if (u_is_object(view) && zxv_truth(u_get(view, "enabled"))) {
    double dx = w / u_num(view, "fullWidth"), dy = h / u_num(view, "fullHeight");
    l += dx * u_num(view, "offsetX");
    t -= dy * u_num(view, "offsetY");
    w = dx * u_num(view, "width");
    h = dy * u_num(view, "height");
  }
  zx_value proj = u_get(cam, "projectionMatrix");
  matrix_projection(proj, ortho, l, l + w, t, t - h, n, f,
                    u_get(cam, "coordinateSystem"),
                    zxv_truth(u_get(cam, "_reversedDepth")));
  inverse4(u_get(cam, "projectionMatrixInverse"), proj);
}

static zx_value reversed_depth(zx_value camera, zx_value args) {
  (void)args;
  return u_get(camera, "_reversedDepth");
}

/* Unproject both corners, retaining off-axis shifts and custom projections. */
static XYZ view_corner(zx_value inverse, double sign, double distance) {
  zx_value point = vec3(sign, sign, .5);
  zxv_method1(point, "applyMatrix4", inverse);
  return scale3(coord(point), -distance / u_num(point, "z"));
}

static zx_value camera_op(zx_value cap, zx_value args) {
  zx_value self = u_at(cap, 0), a = u_at(args, 0);
  int op = u_int(cap, 1), ortho = u_int(cap, 2) == CAM_ORTHO;
  if (op < 2) {
    if (op == 0) {
      update_object_world(self, 1, zxv_truth(a), 0, 1);
      return zxv_undefined();
    }
    update_object_world(self, 0, 0, 1, 0);
    zx_value e = u_get(u_get(self, "matrixWorld"), "elements");
    return put3(
        a, unit3(xyz(-u_at_number(e, 8), -u_at_number(e, 9), -u_at_number(e, 10))));
  }
  double aspect = u_num(self, "aspect"), gauge = u_num(self, "filmGauge"),
         film = gauge / fmax(1, aspect), slope = tan(u_num(self, "fov") * HALF_DEG);
  if (op == 3) {
    const char *keys[] = {"fullWidth", "fullHeight", "offsetX",
                          "offsetY",   "width",      "height"};
    zx_value v = u_get(self, "view");
    if (!u_is_object(v)) {
      v = zxv_object();
      u_set(self, "view", v);
    }
    u_set(v, "enabled", zxv_boolean(1));
    for (int i = 0; i < 6; i++) {
      u_set(v, keys[i], u_at(args, i));
    }
    if (!ortho) {
      u_number(self, "aspect", u_at_number(args, 0) / u_at_number(args, 1));
    }
  }
  if (op == 4 && u_is_object(u_get(self, "view"))) {
    u_set(u_get(self, "view"), "enabled", zxv_boolean(0));
  }
  if (op == 5) {
    return zxv_number(gauge * fmin(1, aspect));
  }
  if (op == 6) {
    return zxv_number(film);
  }
  if (op == 7) {
    return zxv_number(.5 * film / slope);
  }
  if (op == 8) {
    u_number(self, "fov", atan(.5 * film / u_at_number(args, 0)) / HALF_DEG);
  }
  if (op == 9) {
    return zxv_number(atan(slope / u_num(self, "zoom")) / HALF_DEG);
  }
  if (op == 10 || op == 11) {
    zx_value inverse = u_get(self, "projectionMatrixInverse"), target = u_at(args, 1);
    double distance = u_at_number(args, 0);
    XYZ lower = view_corner(inverse, -1, distance),
        upper = view_corner(inverse, 1, distance);
    if (op == 10) {
      return put3(target, minus3(upper, lower));
    }
    put3(target, lower);
    put3(u_at(args, 2), upper);
    return zxv_undefined();
  }
  projection(self, ortho);
  return zxv_undefined();
}

static zx_value camera(int k, zx_value args);

static zx_value copy_camera(zx_value cap, zx_value args) {
  int k = u_int(cap, 1), clone = u_int(cap, 2);
  zx_value src = clone ? u_at(cap, 0) : u_at(args, 0),
           dest = clone ? camera(k, zxv_array()) : u_at(cap, 0);
  copy_transform(dest, src, u_at(args, clone ? 0 : 1));
  const char *matrices[] = {"matrixWorldInverse", "projectionMatrix",
                            "projectionMatrixInverse"};
  for (size_t i = 0; i < u_count(matrices); i++) {
    zxv_method1(u_get(dest, matrices[i]), "copy", u_get(src, matrices[i]));
  }
  const char *fields[] = {"coordinateSystem",
                          "_reversedDepth",
                          "near",
                          "far",
                          "zoom",
                          "fov",
                          "aspect",
                          "focus",
                          "filmGauge",
                          "filmOffset",
                          "left",
                          "right",
                          "top",
                          "bottom"};
  for (size_t i = 0; i < u_count(fields); i++) {
    if (!u_is_undefined(u_get(src, fields[i]))) {
      u_set(dest, fields[i], u_get(src, fields[i]));
    }
  }
  zx_value view = u_get(src, "view");
  if (u_is_object(view)) {
    zx_value copy = zxv_object(), keys = zxv_keys(view);
    for (size_t i = 0; i < u_length(keys); i++) {
      zxv_set(copy, u_at(keys, i), zxv_get(view, u_at(keys, i)));
    }
    u_set(dest, "view", copy);
  } else if (k != CAM_BASE) {
    u_set(dest, "view", zxv_null());
  }
  return dest;
}

static zx_value camera(int k, zx_value args) {
  int ortho = k == CAM_ORTHO;
  zx_value obj = object3d(
      zxv_string(ortho ? "orthographicCamera" : "perspectiveCamera"), view_name(k));
  u_set(obj, "isCamera", zxv_boolean(1));
  u_set(obj, "copy", u_bind(copy_camera, obj, k, 0));
  u_set(obj, "clone", u_bind(copy_camera, obj, k, 1));
  u_set(obj, "_reversedDepth", zxv_boolean(0));
  zxv_define_property(obj, zxv_string("reversedDepth"),
                      zxv_record("get", zxv_bind(reversed_depth, obj)));
  u_number(obj, "coordinateSystem", 2000);
  const char *matrixKeys[] = {"projectionMatrix", "projectionMatrixInverse",
                              "matrixWorldInverse"};
  for (size_t i = 0; i < u_count(matrixKeys); i++) {
    u_set(obj, matrixKeys[i], matrix(4, zxv_array()));
  }
  const char *names[] = {
      "updateMatrixWorld", "getWorldDirection", "updateProjectionMatrix",
      "setViewOffset",     "clearViewOffset",   "getFilmWidth",
      "getFilmHeight",     "getFocalLength",    "setFocalLength",
      "getEffectiveFOV",   "getViewSize",       "getViewBounds"};
  for (int i = 0; i < (k == CAM_BASE ? 2 : ortho ? 5 : 12); i++) {
    u_set(obj, names[i], u_bind(camera_op, obj, i, k));
  }
  if (k == CAM_BASE) {
    return obj;
  }
  if (k == CAM_ARRAY) {
    u_set(obj, "isMultiViewCamera", zxv_boolean(0));
    u_set(obj, "isArrayCamera", zxv_boolean(1));
    u_set(obj, "cameras", zxv_is_array(u_at(args, 0)) ? u_at(args, 0) : zxv_array());
    args = zxv_array();
  }
  u_set(obj, ortho ? "isOrthographicCamera" : "isPerspectiveCamera", zxv_boolean(1));
  u_set(obj, "view", zxv_null());
  scene_number(obj, "zoom", zxv_undefined(), 1);
  scene_number(obj, "near", u_at(args, ortho ? 4 : 2), .1);
  scene_number(obj, "far", u_at(args, ortho ? 5 : 3), 2000);
  if (ortho) {
    const char *edges[] = {"left", "right", "top", "bottom"};
    for (int i = 0; i < 4; i++) {
      scene_number(obj, edges[i], u_at(args, i), i == 0 || i == 3 ? -1 : 1);
    }
  } else {
    scene_number(obj, "fov", u_at(args, 0), 50);
    scene_number(obj, "aspect", u_at(args, 1), 1);
    u_number(obj, "focus", 10);
    u_number(obj, "filmGauge", 35);
    u_number(obj, "filmOffset", 0);
  }
  projection(obj, ortho);
  return obj;
}

static zx_value stereo_update(zx_value obj, zx_value args) {
  zx_value cam = u_at(args, 0);
  double n = u_num(cam, "near"),
         h = n * tan(u_num(cam, "fov") * HALF_DEG) / u_num(cam, "zoom"),
         w = h * u_num(cam, "aspect") * u_num(obj, "aspect");
  for (int i = 0; i < 2; i++) {
    double shift = (i ? .5 : -.5) * u_num(obj, "eyeSep");
    zx_value eye = u_get(obj, i ? "cameraR" : "cameraL"),
             proj = u_get(eye, "projectionMatrix"), world = u_get(eye, "matrixWorld");
    zxv_call1(u_get(proj, "copy"), u_get(cam, "projectionMatrix"));
    zx_value e = u_get(proj, "elements");
    zxv_set(e, zxv_number(0), zxv_number(n / w));
    zxv_set(e, zxv_number(8), zxv_number(-shift * n / (w * u_num(cam, "focus"))));
    zxv_call1(u_get(world, "copy"), u_get(cam, "matrixWorld"));
    e = u_get(world, "elements");
    for (int j = 0; j < 3; j++) {
      zxv_set(e, zxv_number(12 + j),
              zxv_number(u_at_number(e, 12 + j) + shift * u_at_number(e, j)));
    }
  }
  return zxv_undefined();
}

static zx_value orient_cube(zx_value obj, zx_value args) {
  (void)args;
  int gpu = u_num(obj, "coordinateSystem") == 2001;
  for (int i = 0; i < 6; i++) {
    zx_value cam = u_at(u_get(obj, "children"), i);
    double sign = i % 2 ? -1 : 1, up = gpu ? -1 : 1;
    put3(u_get(cam, "up"), i / 2 == 1 ? xyz(0, 0, -sign * up) : xyz(0, up, 0));
    zxv_call3(u_get(cam, "lookAt"), zxv_number(i < 2 ? sign * up : 0),
              zxv_number(i / 2 == 1 ? sign : 0), zxv_number(i >= 4 ? sign : 0));
    update_object_world(cam, 0, 0, 1, 0);
  }
  return zxv_undefined();
}

static zx_value cube_update(zx_value cube, zx_value args) {
  zx_value renderer = u_at(args, 0), target = u_get(cube, "renderTarget"),
           texture = u_get(target, "texture");
  if (u_is_null(u_get(cube, "parent"))) {
    zxv_method0(cube, "updateMatrixWorld");
  }
  zx_value system = u_get(renderer, "coordinateSystem");
  if (!zxv_equal(system, u_get(cube, "coordinateSystem"))) {
    u_set(cube, "coordinateSystem", system);
    zxv_method0(cube, "updateCoordinateSystem");
  }
  zx_value prior = zxv_method0(renderer, "getRenderTarget"),
           face = zxv_method0(renderer, "getActiveCubeFace"),
           level = zxv_method0(renderer, "getActiveMipmapLevel");
  zx_value xr = u_get(renderer, "xr"), enabled = u_get(xr, "enabled"),
           mipmaps = u_get(texture, "generateMipmaps"),
           mip = u_get(cube, "activeMipmapLevel");
  u_set(xr, "enabled", zxv_boolean(0));
  // Reflect the completed cube into lower levels only on the last face.
  for (int i = 0; i < 6; i++) {
    u_set(texture, "generateMipmaps", i == 5 ? mipmaps : zxv_boolean(0));
    zxv_method3(renderer, "setRenderTarget", target, zxv_number(i), mip);
    zxv_method2(renderer, "render", u_at(args, 1), u_at(u_get(cube, "children"), i));
  }
  zxv_method3(renderer, "setRenderTarget", prior, face, level);
  u_set(xr, "enabled", enabled);
  u_set(texture, "needsPMREMUpdate", zxv_boolean(1));
  return zxv_undefined();
}

static zx_value control_connect(zx_value obj, zx_value args) {
  if (!u_is_undefined(u_at(args, 0))) {
    if (!u_is_null(u_get(obj, "domElement"))) {
      zxv_method0(obj, "disconnect");
    }
    u_set(obj, "domElement", u_at(args, 0));
  }
  return zxv_undefined();
}

static void apply_pose(zx_value space, zx_value pose, int joint) {
  u_set(space, "visible", zxv_boolean(u_is_object(pose)));
  if (!u_is_object(pose)) {
    return;
  }
  zx_value matrix = u_get(space, "matrix");
  zxv_method1(matrix, "fromArray", u_get(u_get(pose, "transform"), "matrix"));
  zxv_method3(matrix, "decompose", u_get(space, "position"), u_get(space, "quaternion"),
              u_get(space, "scale"));
  u_set(space, "matrixWorldNeedsUpdate", zxv_boolean(1));
  if (joint) {
    u_set(space, "jointRadius", u_get(pose, "radius"));
    return;
  }
  for (int i = 0; i < 2; i++) {
    const char *key = i ? "angularVelocity" : "linearVelocity";
    zx_value velocity = u_get(pose, key);
    u_set(space, i ? "hasAngularVelocity" : "hasLinearVelocity",
          zxv_boolean(zxv_truth(velocity)));
    if (zxv_truth(velocity)) {
      zxv_method1(u_get(space, key), "copy", velocity);
    }
  }
}

static void track_fingers(zx_value controller, zx_value hand, zx_value input,
                          zx_value frame, zx_value origin) {
  zx_value joints = u_get(hand, "joints"),
           values = zxv_method0(u_get(input, "hand"), "values");
  int iter = u_is_function(u_get(values, "next"));
  for (size_t i = 0; iter || i < u_length(values); i++) {
    zx_value entry = iter ? zxv_method0(values, "next") : u_at(values, i);
    if (iter && zxv_truth(u_get(entry, "done"))) {
      break;
    }
    zx_value space = iter ? u_get(entry, "value") : entry,
             key = u_get(space, "jointName"), joint = zxv_get(joints, key);
    if (!u_is_object(joint)) {
      joint = three_group();
      u_set(joint, "matrixAutoUpdate", zxv_boolean(0));
      zxv_set(joints, key, joint);
      zxv_method1(hand, "add", joint);
    }
    apply_pose(joint, zxv_method2(frame, "getJointPose", space, origin), 1);
  }
  zx_value finger = u_get(joints, "index-finger-tip"),
           thumb = u_get(joints, "thumb-tip");
  if (!u_is_object(finger) || !u_is_object(thumb)) {
    return;
  }
  double gap = zxv_as_number(
      zxv_method1(u_get(finger, "position"), "distanceTo", u_get(thumb, "position")));
  zx_value state = u_get(hand, "inputState");
  int active = zxv_truth(u_get(state, "pinching"));
  if (active ? gap > 0.025 : gap <= 0.015) {
    u_set(state, "pinching", zxv_boolean(!active));
    zxv_method1(controller, "dispatchEvent",
                zxv_record("type", zxv_string(active ? "pinchend" : "pinchstart"),
                           "handedness", u_get(input, "handedness"), "target",
                           controller));
  }
}

static zx_value xr_update(zx_value controller, zx_value args) {
  zx_value input = u_at(args, 0), frame = u_at(args, 1), origin = u_at(args, 2);
  zx_value hand = u_get(controller, "_hand"), grip = u_get(controller, "_grip"),
           ray = u_get(controller, "_targetRay");
  int tracking =
      zxv_truth(input) && !zxv_equal(u_get(u_get(frame, "session"), "visibilityState"),
                                     zxv_string("visible-blurred"));
  int fingers = tracking && u_is_object(hand) && zxv_truth(u_get(input, "hand"));
  if (u_is_object(hand)) {
    u_set(hand, "visible", zxv_boolean(fingers));
  }
  if (fingers) {
    track_fingers(controller, hand, input, frame, origin);
  }
  zx_value held = zxv_null();
  if (u_is_object(grip)) {
    if (tracking && !fingers && zxv_truth(u_get(input, "gripSpace"))) {
      held = zxv_method2(frame, "getPose", u_get(input, "gripSpace"), origin);
    }
    apply_pose(grip, held, 0);
  }
  if (u_is_object(ray)) {
    zx_value aim =
        tracking ? zxv_method2(frame, "getPose", u_get(input, "targetRaySpace"), origin)
                 : zxv_null();
    if (u_is_null(aim)) {
      aim = held;
    }
    apply_pose(ray, aim, 0);
    if (u_is_object(aim)) {
      zxv_method1(controller, "dispatchEvent", zxv_record("type", zxv_string("move")));
    }
  }
  return controller;
}

static zx_value xr_op(zx_value cap, zx_value args) {
  zx_value obj = u_at(cap, 0), event = u_at(args, 0);
  int op = u_int(cap, 1);
  const char *keys[] = {"_targetRay", "_grip", "_hand"};
  if (op < 3) {
    zx_value space = u_get(obj, keys[op]);
    if (!u_is_object(space)) {
      space = three_group();
      u_set(space, "visible", zxv_boolean(0));
      u_set(space, "matrixAutoUpdate", zxv_boolean(0));
      if (op == 2) {
        u_set(space, "joints", zxv_object());
        u_set(space, "inputState", zxv_record("pinching", zxv_boolean(0)));
      } else {
        u_set(space, "linearVelocity", vec3(0, 0, 0));
        u_set(space, "angularVelocity", vec3(0, 0, 0));
        u_set(space, "hasLinearVelocity", zxv_boolean(0));
        u_set(space, "hasAngularVelocity", zxv_boolean(0));
      }
      u_set(obj, keys[op], space);
    }
    return space;
  }
  if (op != 3) {
    event = zxv_record("type", zxv_string(op == 4 ? "connected" : "disconnected"),
                       "data", event);
  }
  for (int i = 0; i < 3; i++) {
    zx_value space = u_get(obj, keys[i]);
    if (u_is_object(space)) {
      zxv_call1(u_get(space, "dispatchEvent"), event);
    }
  }
  if (op == 5) {
    for (int i = 0; i < 3; i++) {
      zx_value space = u_get(obj, keys[i]);
      if (u_is_object(space)) {
        u_set(space, "visible", zxv_boolean(0));
      }
    }
  }
  return obj;
}

static zx_value lod_op(zx_value cap, zx_value args) {
  zx_value obj = u_at(cap, 0), levels = u_get(obj, "levels"), arg = u_at(args, 0);
  int op = u_int(cap, 1), count = (int)u_length(levels);
  if (op == 5) {
    copy_transform(obj, arg, zxv_boolean(0));
    zx_value src = u_get(arg, "levels");
    size_t n = u_length(src);
    for (size_t i = 0; i < n; i++) {
      zx_value entry = u_at(src, i);
      zxv_method3(obj, "addLevel", zxv_method0(u_get(entry, "object"), "clone"),
                  u_get(entry, "distance"), u_get(entry, "hysteresis"));
    }
    u_set(obj, "autoUpdate", u_get(arg, "autoUpdate"));
    return obj;
  }
  if (op == 6) {
    if (count) {
      zx_value center = zxv_method1(vec3(0, 0, 0), "setFromMatrixPosition",
                                    u_get(obj, "matrixWorld"));
      zx_value d =
          zxv_method1(u_get(u_get(arg, "ray"), "origin"), "distanceTo", center);
      zxv_method2(zxv_method1(obj, "getObjectForDistance", d), "raycast", arg,
                  u_at(args, 1));
    }
    return zxv_undefined();
  }
  if (op == 0) {
    double d = u_is_undefined(u_at(args, 1)) ? 0 : fabs(u_at_number(args, 1));
    int i = 0;
    while (i < count && u_num(u_at(levels, i), "distance") <= d) {
      i++;
    }
    zx_value level = zxv_record("object", arg, "distance", zxv_number(d), "hysteresis",
                                three_option(u_at(args, 2), 0));
    zxv_method3(levels, "splice", zxv_number(i), zxv_number(0), level);
    zxv_call1(u_get(obj, "add"), arg);
    return obj;
  }
  if (op == 1) {
    for (int i = 0; i < count; i++) {
      if (zxv_equal(u_get(u_at(levels, i), "distance"), arg)) {
        zx_value child = u_get(u_at(levels, i), "object");
        three_remove(levels, i);
        zxv_call1(u_get(obj, "remove"), child);
        return zxv_boolean(1);
      }
    }
    return zxv_boolean(0);
  }
  if (op == 3) {
    return u_get(obj, "_currentLevel");
  }
  if (op == 4 && count <= 1) {
    return zxv_undefined();
  }
  if (!count) {
    return zxv_null();
  }
  double distance;
  if (op == 4) {
    zx_value e = u_get(u_get(arg, "matrixWorld"), "elements");
    XYZ eye = xyz(u_at_number(e, 12), u_at_number(e, 13), u_at_number(e, 14));
    zx_value m = u_get(u_get(obj, "matrixWorld"), "elements");
    XYZ center = xyz(u_at_number(m, 12), u_at_number(m, 13), u_at_number(m, 14));
    distance = len3(minus3(eye, center)) / u_num(arg, "zoom");
  } else {
    distance = u_value_number(arg);
  }
  int i = 1;
  for (; i < count; i++) {
    zx_value l = u_at(levels, i);
    double d = u_num(l, "distance");
    if (zxv_truth(u_get(u_get(l, "object"), "visible"))) {
      d -= d * u_num(l, "hysteresis");
    }
    if (distance < d) {
      break;
    }
  }
  if (op == 4) {
    u_number(obj, "_currentLevel", i - 1);
    for (int j = 0; j < count; ++j) {
      u_set(u_get(u_at(levels, j), "object"), "visible", zxv_boolean(j == i - 1));
    }
    return zxv_undefined();
  }
  return u_get(u_at(levels, i - 1), "object");
}

static zx_value probe_read(zx_value self, zx_value args) {
  zx_value json = u_at(args, 0);
  u_set(self, "intensity", u_get(json, "intensity"));
  zxv_call1(u_get(u_get(self, "sh"), "fromArray"), u_get(json, "sh"));
  return self;
}

static zx_value clone_area(zx_value self, zx_value args) {
  (void)args;
  zx_value copy = make_view(zxv_list(zxv_number(AREA_LIGHT)),
                            zxv_list(u_get(self, "color"), u_get(self, "intensity"),
                                     u_get(self, "width"), u_get(self, "height")));
  const char *keys[] = {"position", "rotation", "scale"};
  for (int i = 0; i < 3; i++) {
    put3(u_get(copy, keys[i]), field3(self, keys[i]));
  }
  u_set(copy, "name", u_get(self, "name"));
  u_set(copy, "visible", u_get(self, "visible"));
  return copy;
}

static zx_value make_view(zx_value context, zx_value args) {
  int k = u_int(context, 0);
  zx_value arg = u_at(args, 0), obj = zxv_object();
  if (k <= CAM_ARRAY) {
    return camera(k, args);
  }
  if (k == CAM_STEREO) {
    u_number(obj, "aspect", 1);
    u_number(obj, "eyeSep", .064);
    u_set(obj, "type", zxv_string("StereoCamera"));
    for (int i = 0; i < 2; i++) {
      zx_value eye = camera(CAM_PERSP, zxv_array());
      zxv_call1(u_get(u_get(eye, "layers"), "enable"), zxv_number(i + 1));
      u_set(obj, i ? "cameraR" : "cameraL", eye);
    }
    u_set(obj, "update", zxv_bind(stereo_update, obj));
  }
  if (k == CAM_CUBE) {
    obj = object3d(zxv_string("group"), "CubeCamera");
    u_set(obj, "coordinateSystem", zxv_null());
    u_set(obj, "renderTarget", u_at(args, 2));
    u_number(obj, "activeMipmapLevel", 0);
    for (int i = 0; i < 6; i++) {
      zx_value face = camera(
          CAM_PERSP, zxv_list(zxv_number(-90), zxv_number(1), arg, u_at(args, 1)));
      u_set(face, "layers", u_get(obj, "layers"));
      zxv_call1(u_get(obj, "add"), face);
    }
    u_set(obj, "update", zxv_bind(cube_update, obj));
    u_set(obj, "updateCoordinateSystem", zxv_bind(orient_cube, obj));
  }
  if (k == CONTROL) {
    attach_events(obj);
    u_set(obj, "object", arg);
    u_set(obj, "enabled", zxv_boolean(1));
    u_number(obj, "state", -1);
    u_set(obj, "keys", zxv_object());
    u_set(obj, "mouseButtons",
          zxv_record("LEFT", zxv_null(), "MIDDLE", zxv_null(), "RIGHT", zxv_null()));
    u_set(obj, "touches", zxv_record("ONE", zxv_null(), "TWO", zxv_null()));
    u_set(obj, "domElement",
          u_is_undefined(u_at(args, 1)) ? zxv_null() : u_at(args, 1));
    u_set(obj, "connect", zxv_bind(control_connect, obj));
    u_set(obj, "disconnect", zxv_bind(empty_object_hook, obj));
    u_set(obj, "update", zxv_bind(empty_object_hook, obj));
    u_set(obj, "dispose", zxv_bind(empty_object_hook, obj));
  }
  if (k == XR_CONTROL) {
    u_set(obj, "update", zxv_bind(xr_update, obj));
    const char *names[] = {"getTargetRaySpace", "getGripSpace", "getHandSpace",
                           "dispatchEvent",     "connect",      "disconnect"};
    for (int i = 0; i < 6; i++) {
      u_set(obj, names[i], u_bind(xr_op, obj, i, 0));
    }
  }
  if (k == LOD_NODE) {
    obj = object3d(zxv_string("group"), "LOD");
    u_set(obj, "isLOD", zxv_boolean(1));
    u_number(obj, "_currentLevel", 0);
    u_set(obj, "levels", zxv_array());
    u_set(obj, "autoUpdate", zxv_boolean(1));
    const char *names[] = {"addLevel",        "removeLevel", "getObjectForDistance",
                           "getCurrentLevel", "update",      "copy",
                           "raycast"};
    for (int i = 0; i < 7; i++) {
      u_set(obj, names[i], u_bind(lod_op, obj, i, 0));
    }
  }
  if (k == AREA_LIGHT) {
    obj = light(zxv_string("group"), "RectAreaLight", arg, u_at(args, 1));
    u_set(obj, "width", three_option(u_at(args, 2), 10));
    u_set(obj, "height", three_option(u_at(args, 3), 10));
    u_set(obj, "isRectAreaLight", zxv_boolean(1));
    zx_value power =
        zxv_bind(light_power, zxv_list(obj, zxv_number(3.141592653589793)));
    zxv_define_property(obj, zxv_string("power"),
                        zxv_record("get", power, "set", power));
    u_set(obj, "clone", zxv_bind(clone_area, obj));
  }
  if (k == PROBE_LIGHT) {
    obj = light(zxv_string("group"), "Light", zxv_undefined(), u_at(args, 1));
    u_set(obj, "sh", u_is_undefined(arg) ? zxv_call0(u_at(context, 1)) : arg);
    u_set(obj, "isLightProbe", zxv_boolean(1));
    u_set(obj, "fromJSON", zxv_bind(probe_read, obj));
  }
  return obj;
}

zx_value three_views(zx_value sh, zx_value color, zx_value vector2) {
  zx_value api = zxv_record("Color", color, "Vector2", vector2);
  u_set(object_class(), "_views", api);
  for (int i = 0; i <= PROBE_LIGHT; i++) {
    u_set(api, view_name(i), zxv_bind(make_view, zxv_list(zxv_number(i), sh)));
  }
  return api;
}
#endif
