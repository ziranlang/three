#ifndef ZIRAN_THREE_RENDERER_H
#define ZIRAN_THREE_RENDERER_H

/*
 * OpenGL ES 3.0 / WebGL2 renderer for Scene3d frames.
 *
 * The renderer follows three.js semantics: linear working colors, sRGB
 * output, ACES Filmic tone mapping unless the canvas is flat, and the same
 * opaque/transparent ordering, face culling and blending rules.
 */

#include "../../src/ui/scene3d.h"

/* Decodes an image to tightly packed, top-down, unpremultiplied RGBA bytes. */
typedef unsigned char *(*ThreeImageDecoder)(const AppImage *image, int *width,
                                            int *height);

typedef struct ThreeRenderer ThreeRenderer;

/* Requires a current OpenGL ES 3.0 context. */
ThreeRenderer *three_renderer_create(ThreeImageDecoder decode);

/* Draws into the bound framebuffer; the caller sets the viewport. */
void three_renderer_draw(ThreeRenderer *, const Scene3d *);

void three_renderer_destroy(ThreeRenderer *);

#endif
