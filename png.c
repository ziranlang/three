/* Match the Linux host's libpng simplified API, including 16-bit gamma. */
#include "png.h"
#include <png.h>
#include <stdlib.h>

unsigned char *three_png_pixels(const AppImage *image, int *width, int *height) {
  png_image png = {.version = PNG_IMAGE_VERSION};
  if (!png_image_begin_read_from_memory(&png, image->bytes, image->length)) {
    return NULL;
  }
  png.format = PNG_FORMAT_RGBA;
  int bounded = png.width && png.height && png.width <= 16384 && png.height <= 16384 &&
                (uint64_t)png.width * png.height <= 16777216;
  unsigned char *rgba = bounded ? malloc(PNG_IMAGE_SIZE(png)) : NULL;
  if (rgba && !png_image_finish_read(&png, NULL, rgba, 0, NULL)) {
    free(rgba);
    rgba = NULL;
  }
  *width = (int)png.width;
  *height = (int)png.height;
  png_image_free(&png);
  return rgba;
}
