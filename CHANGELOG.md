# Changelog

## Unreleased

- Let GLES 3 and WebGL 2 discard temporary depth after drawing and sampled
  color after downsampling. Keep the resolved frame for display and readback.

- Read Android GLES frames directly into the presentation bitmap, preserving
  row stride and existing Canvas composition without an extra frame copy.

- Trace Android scene hashing, EGL setup, GLES submission and pixel readback
  separately for changed and retained Three frames.

- Reuse the neutral portable 3D value vectors in `ziran/math` for scene arithmetic.
