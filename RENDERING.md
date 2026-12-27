# Rendering from a constructor-based scene

`WebGLRenderer` submits a scene and camera to the same native `threeCanvas`
element used by `Canvas`. Mount `renderer.domElement` in a Ziran window. Its
name follows the Three API. On Linux the window draws with EGL and OpenGL ES.
The module does not load a browser or execute the upstream JavaScript package.

```tsx
import * as THREE from "ziran/three/three";

const renderer = new THREE.WebGLRenderer();
renderer.setSize(320, 320);
const scene = new THREE.Scene();
const camera = new THREE.PerspectiveCamera(50, 1, 0.1, 100);
camera.position.set(0, 0, 3);
scene.add(new THREE.Mesh(
  new THREE.TorusGeometry(0.7, 0.2, 12, 32),
  new THREE.MeshBasicMaterial({ color: "#2563eb" })
));
renderer.render(scene, camera);
export default <window w={320} h={320}>{renderer.domElement}</window>;
```

`render` updates the element. The host paints it on the next frame. Size and
pixel ratio describe the requested canvas and drawing buffer.
`setDrawingBufferSize(width, height, pixelRatio)` changes all three together
and leaves explicit CSS dimensions intact. `getDrawingBufferSize` returns
logical dimensions times the ratio, rounded down, even if the canvas was
resized directly. The host controls
physical framebuffer allocation. `info.render` counts submitted visible meshes
and their triangles before platform culling. `getContext` exposes format tokens
for `WebGLUtils.convert`. The actual graphics context belongs to the host.

`ShaderChunk` provides the r180 GLSL sources. `ShaderLib` pairs vertex and
fragment sources with independent uniforms for the 18 built-in programs.
`UniformsLib` exposes the 16 shared sets of defaults. The native renderer
uses its own programs. Loading shader text does not expand `#include`
directives or enable unsupported materials.

`PMREMGenerator.fromEquirectangular` accepts a linear RGBA `DataTexture` at
least 64 pixels wide with byte, half-float or float samples. It generates a
half-float cube UV atlas on the CPU, including six extra roughness levels.
The spherical Gaussian filter approximates the upstream GPU blur. Read the
atlas using `readRenderTargetPixels` with a numeric buffer. This operation
requires a target with CPU pixel storage.

The [coverage page](https://ziran-lang.org/coverage/three) counts named
exports, including constants. Each passing result covers the observation
shown for that export. It does not certify every method, add-on or rendered
pixel. The reference tests use the locked npm package in Node and offline
Chromium. Run them from the Ziran root with `npm run coverage:three` and
`chromium` on `PATH` or `CHROMIUM` set to the executable.
