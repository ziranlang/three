#ifndef ZIRAN_THREE_MODEL_H
#define ZIRAN_THREE_MODEL_H

#include <stdint.h>

/* A model material uses the existing Scene3d shader-uniform transport to
 * carry typed buffers and a pose revision to the shared renderer. */
#define THREE_MODEL_MATERIAL "ziran.three.gltf"
#define THREE_MODEL_VERTICES "application/x-ziran-skin-vertices"
#define THREE_MODEL_BLINK "application/x-ziran-skin-blink"
#define THREE_MODEL_PALETTE "application/x-ziran-skin-palette"
#define THREE_MODEL_MIME_PREFIX "application/x-ziran-skin-"

typedef struct {
  float position[3], normal[3];
} ThreeBlinkVertex;

typedef struct {
  uint16_t joints[4];
  float weights[4];
} ThreeSkinVertex;

#endif
