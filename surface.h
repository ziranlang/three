#ifndef ZIRAN_THREE_SURFACE_H
#define ZIRAN_THREE_SURFACE_H
#include "renderer.h"
#include <stdint.h>

typedef struct ThreeSurface ThreeSurface;
/* A current GLES 3/WebGL 2 context is required for every call. */
ThreeSurface *three_surface_create(ThreeImageDecoder decode);
void three_surface_destroy(ThreeSurface *surface);
unsigned three_surface_missing_programs(const ThreeSurface *, const Scene3d *);
void three_surface_take_programs(ThreeSurface *, ThreePrograms *);

void three_surface_pictures(ThreeSurface *surface, ThreePictures pictures);
/* Nothing in 3D is shown now: keeps only the programs and the pictures still wanted. */
void three_surface_trim(ThreeSurface *surface);
void three_surface_draw(ThreeSurface *surface, const Scene3d *scene);
/* Draw one fragment per grid point. The destination supplies depth/stencil
 * storage and owns the resolve when this is a supersampled grid. */
void three_surface_draw_grid(ThreeSurface *, const Scene3d *, unsigned framebuffer,
                             int width, int height);
/* For single-sample scenes the destination supplies depth/stencil storage. */
void three_surface_draw_into(ThreeSurface *surface, const Scene3d *scene,
                             unsigned framebuffer, int width, int height);
/* The same for a frame with a SERIAL that no other scene ever has. A frame that is
 * drawn again, such as a still figure on a page that scrolls, comes from its last
 * picture. */
void three_surface_draw_frame(ThreeSurface *surface, const Scene3d *scene,
                              uint64_t serial, unsigned framebuffer, int width,
                              int height);
/* A frame that isn't ready would upload its textures at once: step until it is. */
int three_surface_ready(ThreeSurface *surface, const Scene3d *scene);
int three_surface_step(ThreeSurface *surface);
/* For a frame whose textures aren't there. */
void three_surface_empty(unsigned framebuffer);
/* Premultiplied RGBA, bottom row first; valid until the next read or destroy.
 */
const unsigned char *three_surface_pixels(ThreeSurface *surface);
/* Read the same RGBA frame into caller-owned rows; stride is in bytes. */
void three_surface_read_pixels(ThreeSurface *surface, unsigned char *pixels, int width,
                               int height, size_t stride);
/* Composite the resolved frame into this context's default framebuffer. */
void three_surface_present(ThreeSurface *surface);
#endif
