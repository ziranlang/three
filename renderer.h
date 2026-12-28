#ifndef ZIRAN_THREE_RENDERER_H
#define ZIRAN_THREE_RENDERER_H

/*
 * OpenGL ES 3.0 / WebGL2 renderer for Scene3d frames.
 *
 * The renderer follows three.js semantics: linear working colors, sRGB
 * output, ACES Filmic tone mapping unless the canvas is flat, and the same
 * opaque/transparent ordering, face culling and blending rules.
 */

#include "ui/scene3d.h"

/* Decodes an image to tightly packed, top-down, unpremultiplied RGBA bytes. */
typedef unsigned char *(*ThreeImageDecoder)(const AppImage *image, int *width,
                                            int *height);

typedef struct ThreeRenderer ThreeRenderer;

/* Pictures whose pixels are handed over by the decoder and that a texture holds, by the
 * image's bytes, until nobody else wants them or the texture goes. */
typedef struct {
  int (*wanted)(const void *picture);
  void (*gone)(const void *picture);
} ThreePictures;

/* Requires a current OpenGL ES 3.0 context. */
ThreeRenderer *three_renderer_create(ThreeImageDecoder decode);

/* Draws into the bound framebuffer; the caller sets the viewport. */
void three_renderer_draw(ThreeRenderer *, const Scene3d *);
/* When the caller just set the viewport, avoid querying the GPU for its size. */
void three_renderer_draw_viewport(ThreeRenderer *, const Scene3d *, int width,
                                  int height);

/* Whether every texture of the scene is complete. Those that lack parts get them from
 * three_renderer_step, or all at once when the scene is drawn. */
int three_renderer_ready(ThreeRenderer *, const Scene3d *);
/* Uploads a small part of one texture. Answers 0 once there was none left. */
int three_renderer_step(ThreeRenderer *);

/* A host can compile the missing built-in programs in a shared GLES context.
 * Only the mask crosses to the compiler. The render thread takes ownership of
 * the linked programs when the compiler has released its context. */
typedef struct ThreePrograms ThreePrograms;
ThreePrograms *three_programs_compile(unsigned mask);
unsigned three_renderer_missing_programs(const ThreeRenderer *, const Scene3d *);
void three_renderer_take_programs(ThreeRenderer *, ThreePrograms *);

void three_renderer_pictures(ThreeRenderer *, ThreePictures);

/* Nothing in 3D is shown now: frees the geometry and the textures nobody wants. */
void three_renderer_trim(ThreeRenderer *);

void three_renderer_destroy(ThreeRenderer *);

#endif
