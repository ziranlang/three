# Three

3D scenes, written with the element vocabulary of
[react-three-fiber](https://r3f.docs.pmnd.rs/). Scenes are ordinary TSX, so
code written for `@react-three/fiber` needs only small changes: arrays instead
of `Vector3`/`Color` instances, imported images instead of loaded textures,
and signals with `onFrame` instead of `useFrame`.

Canvas element construction and reactive bindings compile from `canvas.c` into
portable ZX. Rendering and `SkinnedModel` still use the existing platform
provider.

```tsx
import { signal } from "ziran";
import { Canvas, DoubleSide } from "../../modules/three/fiber";
import paper from "./paper.webp";

const time = signal<number>(0);
const clicks = signal<number>(0);

export function Scene() {
  return (
    <Canvas
      style="height: 360px"
      camera={{ position: [0, 1.5, 6], fov: 50 }}
      onFrame={(now) => {
        time.value = now / 1000;
        return { scene: true };
      }}
    >
      <ambientLight intensity={0.4} />
      <directionalLight position={[3, 4, 5]} intensity={2.5} />
      <mesh
        rotation={[0, time.value, 0]}
        onClick={() => {
          clicks.value = clicks.value + 1;
        }}
      >
        <boxGeometry args={[1, 1, 1]} />
        <meshStandardMaterial color="orange" roughness={0.4} />
      </mesh>
      <mesh position={[2, 0, 0]}>
        <planeGeometry args={[1.4, 1.4]} />
        <meshBasicMaterial map={paper} side={DoubleSide} transparent={true} />
      </mesh>
    </Canvas>
  );
}
```

`examples/three/main.tsx` is a runnable scene with lights, picking and hover.

### Scene-only frames

Return `{ scene: true }` from a Canvas `onFrame` when the frame changes only
3D bindings. The native host reevaluates scene producers and updates retained
transforms, cameras, materials, lights, instance data and skin poses. It reuses
unchanged geometry and the existing canvas image, and refreshes picking from
the same scene used for drawing. The browser updates its C scene provider
without rebuilding the surrounding DOM.

Keep changing values in live bindings: for example, `camera={() => settings}`,
`style={() => css}`, or a model `pose={() => currentPose}`. A value computed
once in a component remains that component's snapshot. Scene child producers
run again on each scene-only frame, including `SkinnedModel` pose evaluation.

Return `true` or no value when ordinary UI also changed, and `false` for an
unchanged frame. Existing default Canvas callbacks keep their rebuild behavior.
The native scene path requests a normal rebuild if scene topology, handlers,
keys, visibility, CSS or accessibility inputs change. Text counters, progress
controls, surrounding layout and other UI still need the ordinary rebuild
contract; scene-only frames do not suppress those updates.

The SDK regressions `tests/ui/three_frame.py`,
`tests/ui/three_frame_browser.mjs` and `tests/scene3d_retained_test.c` cover
retained rendering, forced guest collection, geometry ownership, picking and
normal UI invalidation. See the SDK checkout for their managed test commands.

## Constructor API

Import `ziran/three/three` to build a scene with constructors. `objects.c` and
`shapes.c` compile to portable ZX. The resulting scene uses the same C renderer,
picking and camera as the declarative elements. No browser engine is involved
on Linux or Android.

```tsx
import * as THREE from "ziran/three/three";
import { Canvas } from "ziran/three/fiber";

const scene = new THREE.Scene();
const cube = new THREE.Mesh(
  new THREE.BoxGeometry(1, 1, 1),
  new THREE.MeshStandardMaterial({ color: "#8052e6" }),
);
scene.add(cube, new THREE.AmbientLight("#ffffff", 1.5));
export default <Canvas style="height: 320px" camera={{ position: [0, 0, 4] }}>
  {scene}
</Canvas>;
```

`Scene`, `Group`, `Mesh`, `Object3D` and `Bone` support mutable transforms,
parenting, removal, traversal, scene events and layer masks. The geometry and
material descriptors of a mesh are also present in its render children. Use
`traverse` to visit just the objects. `Clock` and `Timer` measure seconds, and
`Timer.update` accepts timestamps in milliseconds.

`Vector2`, `Vector3` and `Vector4` share mutable vector operations. Matrices
accept row-major arguments and store column-major elements. `Matrix3` and
`Matrix4` can build transforms, multiply, transpose and invert. Rotations can
be constructed from Euler angles or an axis and angle. `Spherical` and
`Cylindrical` convert Cartesian coordinates.

`Shape` accepts `Vector2` points and the drawing operations of `Path`.
`extractPoints()` samples the contour and its holes. Copies have independent
paths and JSON round trips preserve the shape UUID. `ShapeGeometry` and
`ExtrudeGeometry` triangulate one shape or an array of shapes. Each simple
outline can be concave and contain disjoint holes. Hole walls face into the
openings and follow the bevel of the extrusion. Extrusion along a path is
unsupported. Other constructors cover plane,
box, sphere, circle, ring,
cylinder and cone geometry, basic, Lambert and standard materials, and ambient,
directional, point, spot and hemisphere lights. See `three.ts` for the supported
arguments. These objects
are scene descriptors with a subset of the upstream API.

## Using the same compiled entry from different languages

The public `three` entry exposes the r180 scalar constants, mouse, touch and
sampling maps, and scene and geometry operations. Logic lives in portable C99.
TypeScript and JavaScript construct attributes with `new THREE.Float32BufferAttribute(values, 3)`.
From Lua call `local three = require("three.three")` in a source checkout and
pass `table.array(...)` to `three.Float32BufferAttribute`. Ziran C callers use
`zxv_import("ziran/three/three", "Float32BufferAttribute")` with `zxv_call2`.
The C, TSX and Lua scene examples in `examples/frameworks/` show the source
paths. A compiled `three.zx` can also be imported directly by all four frontends.

`BufferGeometry` accepts attributes, indices and points. It can translate and
scale position data, including strided views. Each renderer attribute reads the
current values, converting normalized integers, packed half floats and interleaved
storage into numeric arrays for the scene. `DataUtils` converts half floats in
both directions. Instanced data and external GL buffer descriptors expose storage
and metadata. Instanced draw submission and foreign GL handles are separate
renderer capabilities and are not implied by those constructors.

## Elements

The C core in `src/ui/scene3d*.c` reads these elements, builds world matrices
and answers picking. The renderer in this module draws exactly that frame.

| Kind | Elements |
| --- | --- |
| Objects | `group`, `mesh`, `instancedMesh`, `skinnedMesh`, `sprite`, `threeLine`, `lineSegments`, `lineLoop`, `points` |
| Cameras | `perspectiveCamera`, `orthographicCamera` (`makeDefault`) |
| Lights | `ambientLight`, `directionalLight`, `pointLight`, `spotLight`, `hemisphereLight` |
| Geometry | `planeGeometry`, `boxGeometry`, `sphereGeometry`, `circleGeometry`, `ringGeometry`, `cylinderGeometry`, `coneGeometry`, `bufferGeometry` with `bufferAttribute` |
| Materials | `meshBasicMaterial`, `meshLambertMaterial`, `meshStandardMaterial`, `shaderMaterial`, `rawShaderMaterial`, `lineBasicMaterial`, `lineDashedMaterial`, `pointsMaterial`, `spriteMaterial` |
| Scene | `<color attach="background" args={[color]} />`, `<fog attach="fog" args={[color, near, far]} />` |

Objects take `position`, `rotation` (XYZ Euler radians), `scale` (number or
three numbers), `visible`, `renderOrder` and the pierced forms `position-x`,
`rotation-y`, `scale-z`. `lookAt={[x, y, z]}` applies `Object3D.lookAt`.
Geometries take the three.js constructor arguments in `args` and generate the
same vertices, UVs and indices as three.js. A `bufferGeometry` takes
`bufferAttribute` children with `attach` set to `attributes-position`,
`attributes-normal`, `attributes-uv`, `attributes-color`, `attributes-lineDistance`,
`attributes-skinIndex`, `attributes-skinWeight` or `index`, and
`args={[numbers, itemSize]}` or `array`/`itemSize`.

Materials take `color`, `opacity`, `transparent`, `side`, `alphaTest`,
`depthTest`, `depthWrite`, `toneMapped`, `vertexColors`, `fog`, `blending` and
`map`; lit materials add `emissive` and `emissiveIntensity`, and the standard
material adds `roughness` and `metalness`. Colors are CSS strings (`"hotpink"`,
`"#ff8800"`, `rgb()`, `hsl()`) or linear `[r, g, b]` arrays. Import `FrontSide`,
`BackSide`, `DoubleSide`, `NoBlending`, `NormalBlending` and `AdditiveBlending`
from `fiber`.

`threeLine` connects its positions in order, `lineLoop` also closes the path
and `lineSegments` draws each pair. The element is named `threeLine` because
`line` is the SVG shape. `points` draws one square per position. Their
materials are unlit: `lineBasicMaterial` takes `linewidth` in pixels, limited
to the widths the graphics driver supports, and `pointsMaterial` takes `size`
and `sizeAttenuation`. An attenuated size shrinks with distance in a
perspective view. A `map` on `pointsMaterial` covers each point separately.
Point picking uses the whole square, including transparent texels.

`lineDashedMaterial` reads one `lineDistance` value per vertex and repeats
`dashSize` followed by `gapSize` along the path, multiplying distances by
`scale`. With constructors, call `line.computeLineDistances()` on non-indexed
geometry. For TSX, supply `attributes-lineDistance` with item size 1. Picking
uses the projected stroke width and skips gaps.

`instancedMesh` draws its geometry once per instance. `instanceMatrix` holds
16 column-major numbers per instance, placed below the element's own
transform. `instanceColor` holds three linear RGB numbers per instance and
multiplies the material color. `count` limits how many instances are drawn.
Each instance is submitted as its own draw.

`sprite` draws a quad that always faces the camera, sized by the element's
scale. Its `spriteMaterial` takes `color`, `map`, `opacity`, `rotation` around
the view axis and `sizeAttenuation`. Without attenuation a sprite keeps its
size on screen in a perspective view. `center={[x, y]}` chooses the point of
the quad that sits on the sprite's position. `[0.5, 0.5]` is the middle.

`shaderMaterial` receives the three.js ShaderMaterial prelude: `position`,
`normal`, `uv`, `modelMatrix`, `modelViewMatrix`, `projectionMatrix`,
`viewMatrix`, `normalMatrix`, `cameraPosition`, GLSL 1 names mapped to GLSL ES
3.00, and the `tonemapping_fragment` and `colorspace_fragment` includes.
`uniforms={{ uTime: { value: 0 } }}` accepts numbers, number arrays (vectors,
`mat3`, `mat4`), CSS colors and imported images. Other `#include` chunks fail
with the chunk name.

## Canvas

`Canvas` uses the shared `three.Canvas` C native. `fiber.tsx` supplies its
TypeScript types and constants; Lua calls the same constructor through
`require("three.fiber").Canvas`. Camera and style readers remain deferred
until a UI refresh, and event handlers retain their callback identity.

`Canvas` accepts `camera` (`position`, `rotation`, `lookAt`, `fov`, `near`,
`far`, `zoom` and three.js `view` offsets as set by `setViewOffset`),
`orthographic`, `flat`, `linear`, `style`, `className`, `id`, `onFrame` and
canvas pointer, click and wheel handlers. Ziran passes component props once, so
give `camera` and `style` as functions when they read signals:
`camera={() => ({ position: [eye.value, 1, 5] })}`. Like react-three-fiber, the default camera sits at `[0, 0, 5]`,
looks at the origin and uses a 75 degree field of view. Colors are managed in
linear sRGB, output is sRGB-encoded and ACES Filmic tone mapping is on unless
the canvas is `flat`; `linear` turns color management off. Image `map`
textures are sRGB; shader uniform textures are read as stored.

Event handlers (`onClick`, `onContextMenu`, `onPointerDown`,
`onPointerMove`, `onPointerUp`, `onPointerEnter`, `onPointerLeave`, `onWheel`)
apply to meshes, lines, and points with a handler on themselves or an ancestor.
The nearest hit wins and events bubble to ancestor groups and then to the page.
Picking honours each material's `side` and uses the rendered matrices.

## Differences from react-three-fiber

- Ziran has no hooks or refs. Components run once; read signals inside JSX
  props (`rotation={[0, time.value, 0]}`) so updates rebuild the scene.
  `onFrame` on `Canvas` replaces `useFrame`.
- Imported PNG/WebP resources replace `useTexture`/`TextureLoader`.
- `primitive`, shadows, environment maps,
  post-processing, instancing and drei helpers are not available yet.
  Unsupported elements and properties fail with their name.

## Skinned glTF and VRM models

Pass an embedded model resource, byte string, or byte array to `SkinnedModel`
inside `Canvas`. Import an embedded binary model as a `.bin` resource or open
the model by path with `ziran/assets`. A pose callback can read signals and
return XYZW quaternion deltas keyed by VRM humanoid roles or exact glTF node names.
A humanoid role takes precedence if both name the same node. Each delta
rotates the bone in its rest-local axes. An omitted bone stays in its rest
rotation. Use `position`, `rotation`, and `scale` to place the complete model.
Pass exact glTF mesh names in `hiddenMeshes` to omit them when building the
scene. Descendant meshes and joints retain their transforms.

Reading a large model takes a while. `modelReady(bytes)` starts it beside the
program and returns whether it is done, so a page can show a placeholder until
then. Models of the same resource share the file they were read from. In a
browser `modelReady` returns true and the model is read when it is shown.

```tsx
import { Canvas, SkinnedModel } from "ziran/three/fiber";
import model from "./figure.bin";

<Canvas style="height: 320px" camera={{ position: [0, 1, 4], lookAt: [0, 1, 0] }}>
  <ambientLight intensity={1} />
  <SkinnedModel bytes={model} pose={() => ({ head: [0, 0.259, 0, 0.966] })} />
</Canvas>;
```

The shared renderer updates a floating-point joint palette and applies the
four vertex influences to positions and normals in the vertex shader. It draws
the selected scene with base-color factors, embedded PNG or EXT_texture_webp base textures, and
opaque, masked, or blended materials. Set `blink={1}` to close the eyes or pass a
callback returning a weight from 0 to 1. The renderer combines the VRM blink
binds once and applies position and normal deltas on the GPU before skinning.
Models without a blink expression retain their authored appearance. `opacity`
defaults to 1. Lower values blend over the scene after a depth pass hides rear
surfaces of opaque and masked primitives. Authored blend layers remain translucent.

## Platforms

Linux and Android render with OpenGL ES 3.0; browsers use WebGL 2. All three
hosts use the same C scene parser, camera transforms, geometry, materials,
picking and GLES renderer. The TypeScript entry only constructs the C canvas.
The browser frontend supplies DOM events, image resources and presentation;
Android composites the C frame through its Canvas host. A missing GLES 3 or
WebGL 2 context fails explicitly.

The shared surface uses a fixed 2 by 2 sampling grid and resolves it to the
canvas size. Vertex output, including application vertex shaders, uses a
1/16 sample-pixel grid so a driver's additional subpixel precision does not
change edge coverage. This affects rasterization only; geometry and picking
retain their original precision. Fragment coordinates and derivatives use
the sampling surface's dimensions. The maximum canvas dimension is half
the driver's maximum renderbuffer dimension.

`<Canvas gl={{ samples: 4 }}>` replaces the grid with four hardware coverage
samples per pixel and runs each fragment shader once per pixel. Geometry edges
stay antialiased. Set `alphaToCoverage` on opaque materials whose shape comes
from `alphaTest` or from the alpha a shader returns. The default is unchanged.

Materials can specify `fragmentBounds={[left, bottom, right, top]}` when
only a rectangle of the canvas can contribute pixels. Coordinates run from
zero to one from the lower left, and are clipped to the viewport and rounded
outward to sample boundaries. This is a raster optimization. Keep the shader's
exact coverage test inside the rectangle. Geometry and picking are unchanged.

PNG textures use libpng's simplified RGBA decoder on every host, including
its treatment of 16-bit PNG color. Other image formats use the host's decoder.
Linux uses a surfaceless EGL context and composites the frame into the X11
window. Android uses an offscreen EGL context; browser canvases require
WebGL 2. Both native hosts read back premultiplied RGBA for composition.

## Paths and sampling

Build paths from lines, quadratic and cubic Bézier segments, circular arcs,
ellipses or splines. `getPoint(t)` uses the curve parameter. `getPointAt(u)`
uses a table of cumulative distances to sample at a fraction of the length.
Call `updateArcLengths()` after editing control points. `ShapePath` keeps a
separate path for each `moveTo`. `ShapeUtils.area` and `isClockWise` operate
on an array of `Vector2` points.

## Colors, uniforms and materials

`Color` accepts numeric RGB hex values, CSS color names, short or long hex
strings, linear RGB components and other colors. `ColorManagement` provides
linear sRGB and sRGB conversions. The shared uniform library currently exposes
`common` and `fog`. `UniformsUtils` merges and clones sets of uniforms.

`ShaderMaterial` and `RawShaderMaterial` use the native renderer through the
same element tags as TSX. The other additional material classes, including
Phong and physical materials, support parameter editing, copying, cloning and
disposal events. Line, sprite and points materials also draw natively.
The `Mesh` declaration accepts the material types that can be drawn. `Fog`
creates a render element, while `FogExp2` currently supports data operations.

## Texture data and render targets

Textures share a `Source` when cloned and keep independent UV transforms.
`TextureUtils` fits images and estimates storage for uncompressed and S3TC
formats. `ImageUtils.sRGBToLinear` operates on normalized numeric arrays.
`Source.toJSON().url` serializes numeric image data. Canvas, external and video
textures accept caller-supplied images, handles or frame data. Render targets
manage attachment dimensions, viewports, scissor rectangles and disposal events.
These operations do not allocate GPU textures, decode media or play video.

## Visibility and picking

`Raycaster.setFromCamera` projects normalized device coordinates into a ray
using the current camera matrices. Call `updateProjectionMatrix` after changing
the lens and `updateMatrixWorld` after moving the camera. Use `ray.intersectBox`,
`ray.intersectPlane` or `ray.intersectSphere` to find the point or detect a miss.
Camera world transforms currently use local position, scale, XYZ angles or a
look-at target. Parent transforms and mesh-level intersection are still pending.
`FrustumArray` checks visibility across multiple views. `WebXRController` provides
space objects and event delivery. It does not connect to a headset. Area lights
and light probes currently expose scene data only.

## Keyframes and playback

Create a `VectorKeyframeTrack` for `.position`, put it in an `AnimationClip`,
then call `mixer.clipAction(clip).play()` and `mixer.update(deltaSeconds)` on
each frame. `stop()` restores the pre-animation values when the last active
clip releases a property. Normal blending, discrete, linear, cubic and
quaternion interpolation, scalar properties such as `.position[x]`, and
named scene children are supported. Group membership is available separately.
Group playback, additive mixing and automatic crossfades are still pending.

## Asset loading

Frontends own I/O. Enable `Cache` and supply resolved keys with the `file:`,
`image:` or `image-bitmap:` prefix. The C loaders read cached values and invoke
callbacks synchronously. Cache misses call `onError` or throw. Supply decoded
images and audio buffers, parsed JSON, and a `parse` callback for a custom data
or compressed texture format. There is no network client or media decoder in
this module. JSON parsing supports keyframe clips, simple typed geometry,
material parameters and non-mesh scene hierarchies. The data, compressed and
audio loader comparisons measure URL and request settings only.

## Generated geometry

The polyhedron, capsule, lathe, torus, torus knot and tube constructors return
ordinary `BufferGeometry` with position, normal and UV attributes. Supply a
`Curve3` as the tube path. Pass a `BufferGeometry` to `EdgesGeometry` to keep
boundaries and creases or to `WireframeGeometry` to keep every distinct edge.
The resulting segments are position pairs.

## Scene data and helpers

`Line`, `LineLoop` and `LineSegments` compute cumulative line distances.
Instances store individual transforms and colors. Batches track geometry IDs,
visibility and capacity. Skeletons keep inverse bind matrices and recalculate
bone offsets. `SkinnedMesh.normalizeSkinWeights` normalizes four weights per
vertex. `Line`, `LineLoop`, `LineSegments` and `Points` draw through the native
renderer with `LineBasicMaterial`, `LineDashedMaterial` and `PointsMaterial`,
as do all thirteen helpers. Arrow heads and the plane helper's fill are unlit
meshes. Light
helpers are drawn at their light's world position and aim at its target, or
the origin without one. `PointLightHelper` and `HemisphereLightHelper` draw
the edges of an octahedron.
`InstancedMesh` draws every instance with its matrix and color when its
material is one the renderer draws. `Sprite` draws a camera-facing quad with
its `SpriteMaterial` color, map, rotation and center. `BatchedMesh` draws its
visible instances with their matrices and colors, grouped by geometry.

`SkinnedMesh` takes a `BufferGeometry` with four `skinIndex` and `skinWeight`
components per vertex. Add the root bone to the mesh, then call
`mesh.bind(new THREE.Skeleton(bones))` before posing the bones. The default
attached mode follows the mesh's current world transform. For a shared rig,
set `bindMode` to `DetachedBindMode` and supply a bind matrix to `bind`.
The `skinnedMesh` element takes `boneMatrices` as 16 column-major numbers per
joint, already transformed into mesh-local space. Scene construction applies
the weighted transforms to positions and normals on the CPU. Drawing and
picking use the same posed geometry. The glTF `SkinnedModel` path above is
separate.

`BoxHelper` currently uses the object's own position buffer, translation and
scale. Camera helper line data covers the frustum and rays to the near plane.

## Audio

The host owns audio. Give `AudioContext.setContext` an object with the Web
Audio node interface before creating an `AudioListener`: `createGain`,
`createBufferSource`, `createPanner`, `createAnalyser`, `destination`,
`listener` and `currentTime`. `Audio` and `PositionalAudio` connect sources,
filters, gain and panner nodes, start and stop buffer sources, and keep the
playback offset across `pause`. `updateMatrixWorld` on a listener or a playing
positional source sends its world position and orientation to the host,
including parent transforms. `AudioAnalyser` reads byte frequency data into a
numeric array. Decoding, mixing and output are the host's work, and
`getContext` reports an error until a context has been supplied.
