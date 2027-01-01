# Changelog
## Unreleased
- 3D pages retain linked shaders for later visits. Canvas callbacks can specify when a stationary scene needs another frame.
- A canvas reads plain style, id and layout values once. Only functions and the camera are read on every frame.
- On Android a canvas in a carousel never shows another card's picture while its own loads.
- Cached assets load through callbacks and promises, including decoded texture formats and host audio. Loader abort signals renew after cancellation. ObjectLoader restores mesh resources, embedded pixels, shapes and skeletons and resolves light targets and skin bindings.
- Audio copies share decoded buffers while keeping independent playback state. Keyframes preserve typed buffer identity, float precision and stable sorting. Animation bindings select property access and update flags once at bind time. Clips support frame ranges, additive blending, morph sequences and skeletal hierarchy imports.
- Scene trees serialize transforms, cameras, lights and levels of detail. LOD copies its levels and routes raycasts by world distance. Lights expose live colors and copy independently. Shadow cameras and map settings are per light, and disposal releases attached shadow targets.
- Arrow helpers copy and update shaft and head transforms. Arrow, plane and hemisphere helpers release their own geometry and materials.
- Geometry JSON preserves shared interleaved buffers, morphs and instance counts. Shape and extrude geometries build multiple contours directly in shared mesh buffers and support JSON round trips. Ring, cylinder and cone geometries copy and restore their construction parameters.
- Scene objects synchronize Euler angles and quaternions, support local and world rotations, and expose render hooks. Raycasters traverse layers and controller poses. XR controllers track velocities, hand joints and pinch gestures. Cameras copy projection and view state. Cube cameras capture six faces and restore the previous render target. Timers respond to page visibility.
- WebGL2 canvases precompile unlit, raw and environment projection shaders, restore unlit drawing after context loss and render into external framebuffers and textures. Canvas animation loops support replacement and cancellation. Render queues honor custom opaque and transparent sorting. Renderer state tracks viewports, scissors and render targets. Offscreen targets draw depth-tested unlit triangles and capture scene lighting. Project RGBA panoramas onto cube faces, prefilter cube maps, initialize and copy RGBA textures, read back color attachments asynchronously and access indexed XR controller spaces. Texture JSON preserves sampler settings and shared image references. ImageUtils retains source URLs and materials derive shader keys from compile hooks.
- Box3 scans packed positions faster and matrix products reuse input coordinates. MathUtils adds seeded and random sampling, UUIDs and component conversions. Quaternions support random rotations and buffers support upload callbacks.
- Float32 position, normal and direction transforms run faster. Geometry can compute tangents, compute and normalize vertex normals, face a target and rotate by quaternion. Matrix transforms support composition, decomposition and rotation about an axis.
- Mesh accepts ShapeGeometry and ExtrudeGeometry in typed apps. Live texture callbacks supply the current image on each frame. Shape paths group holes by winding and containment. ShapeGeometry and ExtrudeGeometry use the ShapeUtils triangulator for concave caps with holes and preserve interior walls. Curve paths reuse segment lengths and sample faster. Picking respects draw ranges and transforms across lines, points, skinned meshes, instances and batches. Spatial queries now include triangle contacts with rays and boxes, nearest points on triangles and distances between segments or from rays to segments.
- Animated canvases reuse unchanged material settings, geometry bindings and shader bindings and avoid querying the GPU for each frame’s viewport. Web canvases can resolve all four samples during composition. Materials can limit shading to a rectangle without moving geometry. Canvas supports `gl={{ samples: 4 }}` for hardware multisampling with one shader run per pixel, and materials support `alphaToCoverage` for antialiased cutouts. Both are off by default.
- Android distinguishes canvases awaiting textures from intentionally empty scenes. Android reuses finished 3D frames when sliding between cards. Canvas supports `dpr` and `gl.antialias`. Single-sample scenes draw directly into the destination texture. Animated models use fewer joint texture reads.
- Shaders with multiple textures show the correct images on their first frame.
- Planes, boxes, spheres and circles expose indexed vertex buffers, support segment and arc settings, and preserve independent buffers on copy and JSON reconstruction. Shapes share path sampling, preserve holes in JSON and copy contours independently. Paths support arcs, ellipses and splines. Curves and parametric solids round-trip through JSON. Geometry supports indexed expansion, independent buffer copies, morph bounds and transforms that update normals, tangents and cached bounds. Attribute views track storage replacements and version changes.
- Loaders route URL handlers, wait for work added during progress callbacks, remove cache keys and restore animation and material references.
- Instanced meshes share editable matrix and color buffers with the renderer. Batches cull and sort for camera and shadow passes, copy independently, release geometry and resize without losing live instances or reserved ranges. Instanced and batched meshes compute transformed bounds. Skinned mesh copies share their skeleton and keep independent bind matrices and posed bounds. SkinnedModel supports VRM blinking and whole-model opacity. Skeletons restore the bind pose and update and release bone textures.
- Drawing buffer size and pixel ratio can change together without resizing the CSS box. Texture sizes follow the current source, clones share image updates, copied render targets own their attachments, and video disposal cancels the pending frame request.
- Material and shader JSON includes render settings and typed uniforms. All 18 shader programs expose their sources and editable uniform defaults. Colors support CSS notation, HSL adjustments and custom color spaces. Mesh materials update renderer colors and expose editable colors, maps and lighting settings. Copies preserve independent clipping planes and shader settings. Physical features update the program version when switched on or off.
- Camera and skeleton helpers refresh positions and colors in place. Light helpers track world matrices. Axes update colors in place and helpers release their own drawing resources. Cameras honor parent transforms and off-axis bounds. LOD switches with zoom and hysteresis, area light power follows size, and XR spaces hide after disconnect events.
- Scenes copy background and lighting settings, fog and material overrides independently. Scene objects support recursive copies, transforms and reparenting. Meshes, lines and points track named morph targets. Sprites share an indexed quad. Lights expose power. Keyframe tracks expose discrete, linear, quaternion and cubic samplers. Animation paths resolve dotted node names, indexed materials, bones and morph weights. Clips preserve tracks and metadata in JSON. Animation supports scheduled starts, crossfades, time warps, additive blending, cubic endpoints and cache removal.
- Box helpers follow nested transforms and support precise vertex bounds. Spatial queries include transformed segments, bounds, ray and plane intersections, triangle interpolation and per-camera visibility. Lighting coefficients support blending and independent copies. Euler angles convert to and from rotation matrices, accept quaternions and support reordering. MathUtils converts proper Euler angles to quaternions. Quaternions support overlapping array products, buffer reads, shortest-path interpolation and stepped rotation. Vectors support component edits, rotations, axis-angle conversion, projection and buffer reads. Matrices share camera projections and look-at axes, including reversed depth. Matrices support basis changes, normal and UV transforms, shear and axis scaling. Matrix3 inversion preserves r180 rounding and signed zeros.
- Open 3D scenes with AVIF textures on older Android devices and report unreadable textures without aborting.
- Use less graphics memory for 3D views by drawing into the compositor’s target and discarding spent depth data.
- Android prepares built-in shaders in the background and uploads textures in small steps so the page stays responsive while a 3D figure loads.
- A texture is held once, on the graphics side, and an app keeps little of a 3D page that was left.
- `modelReady` parses shared models in the background without copying the file. Android limits idle textures alongside page images on low-memory phones.
- A 3D scene that stands still is drawn once, so a page with figures scrolls smoother.
- Require `new` for the constructors in TypeScript, as three.js does.
- Decode large PNG textures on Android beside the program, so a page with a 3D scene opens at once and the scene follows. Decoded textures of scenes out of view go when memory is low.
- Show WebP, AVIF and JPEG textures in the browser, and keep the last frame until they are decoded.
- Pin `ui b7a9c34d`, `math 4039659b`.
- Cache embedded glTF image handles in a runtime-owned array indexed by validated resource IDs, without runtime Lua table helpers.
- Draw Android 3D views in the GPU presenter's GLES 3 context from shared, refcounted frame snapshots, with no offscreen context or pixel readback.
- Draw X11 3D views into the shared GPU renderer's framebuffer on its render
  thread, reusing recent frame snapshots, instead of reading pixels back into an XRender picture.
- Resolve a 3D frame straight into another framebuffer of the same GLES 3 or
  WebGL 2 context, sampled at twice its size, so GPU presenters composite it
  without reading pixels back.
- Prepare VRM bone and glTF node names once per animated model. Each frame still reads the live pose, including changes to individual quaternions.
- Reuse cached PNG textures when loading the same glTF resource again. Each model keeps its own pose and joint buffers.
- Reuse joint textures across animation passes and halve index storage for small meshes.
- Simplify shading for textured, unlit skinned meshes while preserving masks, blending and color conversion.
- Reduce first-use shader compilation for mixed Three scenes. Rigid Lambert
  and standard materials share lighting code, and only skinned meshes compile
  joint transforms. Solid lit meshes skip unused sampling and discard paths.
- Specialize the shared GLES and WebGL shaders for unlit, Lambert and standard
  materials. Apply ambient light outside the fragment light loop and skip
  unused joint lookups when skinning animated meshes.
- Upload camera, lighting and fog values once per shader program per frame. Preserve per-object transforms, material changes and custom uniform overrides.
- Read Android GLES frames directly into the presentation bitmap, preserving
  row stride and existing Canvas composition without an extra frame copy.
- Trace Android scene hashing, EGL setup, GLES submission and pixel readback
  separately for changed and retained Three frames.
- Reuse the neutral portable 3D value vectors in `ziran/math` for scene arithmetic.
