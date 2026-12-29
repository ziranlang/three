#ifndef THREE_STORAGE_FORMAT_H
#define THREE_STORAGE_FORMAT_H

enum Format { RAW, I8, U8, CLAMPED, I16, U16, I32, U32, F16, F32 };

static inline double modulus(int format) {
  if (format == I8 || format == U8 || format == CLAMPED) {
    return 256;
  }
  if (format == I16 || format == U16 || format == F16) {
    return 65536;
  }
  return 4294967296.0;
}

static inline int is_signed(int format) {
  return format == I8 || format == I16 || format == I32;
}

static inline int storage_format(zx_value array) {
  zx_value value = u_get(array, "_threeStorage");
  return zxv_is_number(value) ? (int)zxv_as_number(value) : RAW;
}

#endif
