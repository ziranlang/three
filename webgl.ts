// WebGL2 objects are owned by the embedding canvas. Keep them in this host
// adapter. The shared C renderer selects the camera, draw order and materials.
export function attachWebGL(renderer: any, gl: any) {
  const canvas = gl.canvas;
  if (!canvas || typeof gl.createVertexArray !== "function") {
    throw new Error("A WebGL2 context is required");
  }
  let extension = gl.getExtension("WEBGL_lose_context");
  let lost = gl.isContextLost();
  let programs: any[] = [];
  let targets: any[] = [];
  function releaseTarget(entry: any) {
    entry.target.removeEventListener("dispose", entry.dispose);
    if (entry.owned) {
      gl.deleteFramebuffer(entry.framebuffer);
    }
    if (entry.depth) {
      gl.deleteRenderbuffer(entry.depth);
    }
    targets.splice(targets.indexOf(entry), 1);
  }
  function register(target: any, framebuffer: any, owned: boolean) {
    for (const current of targets) {
      if (current.target === target) {
        releaseTarget(current);
        break;
      }
    }
    const entry: any = { target, framebuffer, owned };
    entry.dispose = () => releaseTarget(entry);
    target.addEventListener("dispose", entry.dispose);
    targets.push(entry);
    return entry;
  }
  renderer.setRenderTargetFramebuffer = (target: any, framebuffer: any) => {
    register(target, framebuffer ?? null, false);
  };
  renderer.setRenderTargetTextures = (target: any, color: any, depth: any) => {
    const entry = register(target, gl.createFramebuffer(), true);
    const draw = gl.getParameter(gl.DRAW_FRAMEBUFFER_BINDING);
    gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER, entry.framebuffer);
    gl.framebufferTexture2D(
      gl.DRAW_FRAMEBUFFER,
      gl.COLOR_ATTACHMENT0,
      gl.TEXTURE_2D,
      color,
      0
    );
    if (target.depthBuffer) {
      const point = target.stencilBuffer
        ? gl.DEPTH_STENCIL_ATTACHMENT
        : gl.DEPTH_ATTACHMENT;
      if (depth && target.resolveDepthBuffer !== false) {
        gl.framebufferTexture2D(gl.DRAW_FRAMEBUFFER, point, gl.TEXTURE_2D, depth, 0);
      } else {
        const prior = gl.getParameter(gl.RENDERBUFFER_BINDING);
        entry.depth = gl.createRenderbuffer();
        gl.bindRenderbuffer(gl.RENDERBUFFER, entry.depth);
        gl.renderbufferStorage(
          gl.RENDERBUFFER,
          target.stencilBuffer ? gl.DEPTH24_STENCIL8 : gl.DEPTH_COMPONENT24,
          target.width,
          target.height
        );
        gl.framebufferRenderbuffer(
          gl.DRAW_FRAMEBUFFER,
          point,
          gl.RENDERBUFFER,
          entry.depth
        );
        gl.bindRenderbuffer(gl.RENDERBUFFER, prior);
      }
    }
    gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER, draw);
  };
  function rectangles() {
    const v = renderer._currentViewport,
      s = renderer._currentScissor;
    gl.viewport(v.x, v.y, v.z, v.w);
    if (renderer._activeTest) {
      gl.enable(gl.SCISSOR_TEST);
      gl.scissor(s.x, s.y, s.z, s.w);
    } else {
      gl.disable(gl.SCISSOR_TEST);
    }
  }
  const onLoss = (event: any) => {
    event.preventDefault();
    lost = true;
    while (targets.length) {
      releaseTarget(targets[0]);
    }
    // All GL names from this generation are invalid, even after restoration.
    discardPrograms();
  };
  const onRestore = () => {
    lost = gl.isContextLost();
    extension = gl.getExtension("WEBGL_lose_context");
    renderer.resetState();
  };
  canvas.addEventListener("webglcontextlost", onLoss);
  canvas.addEventListener("webglcontextrestored", onRestore);
  renderer.forceContextLoss = () => {
    if (extension) {
      extension.loseContext();
    }
  };
  renderer.forceContextRestore = () => {
    if (extension) {
      extension.restoreContext();
    }
  };
  function shader(kind: number, source: string) {
    const handle = gl.createShader(kind);
    gl.shaderSource(handle, source);
    gl.compileShader(handle);
    return handle;
  }
  function releaseProgram(entry: any) {
    if (entry.material.removeEventListener) {
      entry.material.removeEventListener("dispose", entry.dispose);
    }
    gl.deleteProgram(entry.program);
    programs.splice(programs.indexOf(entry), 1);
  }
  function ready(entry: any) {
    if (!entry.ready) {
      if (!gl.getProgramParameter(entry.program, gl.LINK_STATUS)) {
        const log = gl.getProgramInfoLog(entry.program);
        releaseProgram(entry);
        throw new Error(log || "WebGL program failed to link");
      }
      entry.ready = true;
    }
    return entry.program;
  }
  function programFor(material: any) {
    if (lost || gl.isContextLost()) {
      throw new Error("WebGL context lost");
    }
    for (const entry of programs) {
      if (entry.material === material) {
        if (entry.version === material.version) {
          return entry;
        }
        releaseProgram(entry);
        break;
      }
    }
    if (!material.isMeshBasicMaterial && !material.isRawShaderMaterial) {
      throw new Error("Expected an unlit mesh material");
    }
    const sources = {
      vertexShader: `#version 300 es
in vec3 position;
uniform mat4 projectionMatrix, viewMatrix, modelMatrix;
void main(){gl_Position=projectionMatrix*viewMatrix*modelMatrix*vec4(position,1.0);}`,
      fragmentShader: `#version 300 es
precision highp float;
uniform vec4 diffuse;
out vec4 pixel;
void main(){pixel=diffuse;}`,
      uniforms: {}
    };
    if (material.isRawShaderMaterial) {
      const prefix = material.glslVersion
        ? "#version " + material.glslVersion + "\n"
        : "";
      sources.vertexShader = prefix + material.vertexShader;
      sources.fragmentShader = prefix + material.fragmentShader;
      sources.uniforms = material.uniforms;
    }
    if (material.onBeforeCompile) {
      material.onBeforeCompile(sources, renderer);
    }
    const program = gl.createProgram();
    try {
      for (const kind of [gl.VERTEX_SHADER, gl.FRAGMENT_SHADER]) {
        const stage = shader(
          kind,
          kind === gl.VERTEX_SHADER ? sources.vertexShader : sources.fragmentShader
        );
        gl.attachShader(program, stage);
        gl.deleteShader(stage);
      }
      gl.linkProgram(program);
    } catch (error) {
      gl.deleteProgram(program);
      throw error;
    }
    const entry: any = { material, version: material.version, program };
    entry.dispose = () => releaseProgram(entry);
    if (material.addEventListener) {
      material.addEventListener("dispose", entry.dispose);
    }
    programs.push(entry);
    return entry;
  }
  function prepare(scene: any, pending: any[]) {
    const materials = new Set<any>();
    scene.traverse((node: any) => {
      if (
        !node.material ||
        !(node.isMesh || node.isSprite || node.isPoints || node.isLine)
      ) {
        return;
      }
      for (const material of Array.isArray(node.material)
        ? node.material
        : [node.material]) {
        if (!materials.has(material)) {
          materials.add(material);
          pending.push(programFor(material));
        }
      }
    });
    return materials;
  }
  renderer.compile = (scene: any) => {
    const pending: any[] = [];
    const materials = prepare(scene, pending);
    for (const entry of pending) {
      ready(entry);
    }
    return materials;
  };
  renderer.compileAsync = (scene: any) =>
    new Promise((resolve, reject) => {
      const pending: any[] = [];
      const parallel = gl.getExtension("KHR_parallel_shader_compile");
      prepare(scene, pending);
      const poll = () => {
        try {
          for (const entry of pending) {
            if (programs.indexOf(entry) < 0) {
              throw new Error("WebGL program discarded");
            }
            if (
              parallel &&
              !gl.getProgramParameter(entry.program, parallel.COMPLETION_STATUS_KHR)
            ) {
              canvas.ownerDocument.defaultView.setTimeout(poll, 5);
              return;
            }
            ready(entry);
          }
          resolve(scene);
        } catch (error) {
          reject(error);
        }
      };
      poll();
    });
  function discardPrograms() {
    while (programs.length) {
      releaseProgram(programs[0]);
    }
  }
  renderer._context = gl;
  renderer.domElement = canvas;
  renderer.getContextAttributes = () => gl.getContextAttributes();
  renderer._gpuTarget = true;
  renderer._graphics = {
    attachGenerator: (generator: any) => {
      const cube = projectionMaterial(true),
        panorama = projectionMaterial(false);
      generator.compileCubemapShader = () => {
        ready(programFor(cube));
      };
      generator.compileEquirectangularShader = () => {
        ready(programFor(panorama));
      };
      generator._project = (data: any, w: number, h: number, size: number) =>
        project(gl, ready(programFor(h ? panorama : cube)), data, w, h, size);
      generator._release = () => {
        for (let i = programs.length - 1; i >= 0; i--) {
          const entry = programs[i];
          if (entry.material === cube || entry.material === panorama) {
            releaseProgram(entry);
          }
        }
      };
    },
    select: (target: any) => {
      for (const entry of targets) {
        if (entry.target === target) {
          gl.bindFramebuffer(gl.FRAMEBUFFER, entry.framebuffer);
          return true;
        }
      }
      gl.bindFramebuffer(gl.FRAMEBUFFER, null);
      return !target;
    },
    clear: (color: boolean, depth: boolean, stencil: boolean) => {
      rectangles();
      const c = renderer._clearColor,
        a = renderer._clearAlpha;
      const scale = gl.getContextAttributes().premultipliedAlpha ? a : 1;
      gl.clearColor(c.r * scale, c.g * scale, c.b * scale, a);
      if (depth) {
        gl.depthMask(true);
      }
      gl.clear(
        (color ? gl.COLOR_BUFFER_BIT : 0) |
          (depth ? gl.DEPTH_BUFFER_BIT : 0) |
          (stencil ? gl.STENCIL_BUFFER_BIT : 0)
      );
    },
    begin: (scene: any) => {
      if (lost || gl.isContextLost()) {
        return false;
      }
      const background = scene.background;
      const solid = background && background.isColor;
      const color = solid ? background : renderer._clearColor;
      rectangles();
      if (solid || renderer.autoClear) {
        gl.clearColor(color.r, color.g, color.b, solid ? 1 : renderer._clearAlpha);
        gl.depthMask(true);
        gl.clear(
          (renderer.autoClearColor ? gl.COLOR_BUFFER_BIT : 0) |
            (renderer.autoClearDepth ? gl.DEPTH_BUFFER_BIT : 0) |
            (renderer.autoClearStencil ? gl.STENCIL_BUFFER_BIT : 0)
        );
      }
      return true;
    },
    draw: (camera: any, geometry: any, material: any, object: any, group: any) => {
      if (lost || gl.isContextLost()) {
        return;
      }
      const position = geometry.attributes.position;
      const index = geometry.index;
      if (!position) {
        return;
      }
      const first = Math.max(geometry.drawRange.start, group ? group.start : 0);
      const end = Math.min(
        index ? index.count : position.count,
        geometry.drawRange.start + geometry.drawRange.count,
        group ? group.start + group.count : Infinity
      );
      if (end <= first) {
        return;
      }
      const program = ready(programFor(material));
      const vertices = new Float32Array((end - first) * 3);
      for (let i = first; i < end; i++) {
        const k = index ? index.getX(i) : i;
        vertices[(i - first) * 3] = position.getX(k);
        vertices[(i - first) * 3 + 1] = position.getY(k);
        vertices[(i - first) * 3 + 2] = position.getZ(k);
      }
      const vao = gl.createVertexArray(),
        buffer = gl.createBuffer();
      gl.bindVertexArray(vao);
      gl.bindBuffer(gl.ARRAY_BUFFER, buffer);
      gl.bufferData(gl.ARRAY_BUFFER, vertices, gl.STREAM_DRAW);
      gl.useProgram(program);
      const attr = gl.getAttribLocation(program, "position");
      gl.enableVertexAttribArray(attr);
      gl.vertexAttribPointer(attr, 3, gl.FLOAT, false, 0, 0);
      gl.uniformMatrix4fv(
        gl.getUniformLocation(program, "projectionMatrix"),
        false,
        camera.projectionMatrix.elements
      );
      gl.uniformMatrix4fv(
        gl.getUniformLocation(program, "viewMatrix"),
        false,
        camera.matrixWorldInverse.elements
      );
      gl.uniformMatrix4fv(
        gl.getUniformLocation(program, "modelMatrix"),
        false,
        object.matrixWorld.elements
      );
      if (material.isMeshBasicMaterial) {
        const c = material.color;
        gl.uniform4f(
          gl.getUniformLocation(program, "diffuse"),
          c.r,
          c.g,
          c.b,
          material.opacity
        );
      }
      if (material.depthTest) {
        gl.enable(gl.DEPTH_TEST);
      } else {
        gl.disable(gl.DEPTH_TEST);
      }
      gl.depthFunc(gl.LEQUAL);
      gl.depthMask(material.depthWrite);
      gl.drawArrays(gl.TRIANGLES, 0, end - first);
      gl.bindVertexArray(null);
      gl.deleteBuffer(buffer);
      gl.deleteVertexArray(vao);
    },
    dispose: () => {
      while (targets.length) {
        releaseTarget(targets[0]);
      }
      canvas.removeEventListener("webglcontextlost", onLoss);
      canvas.removeEventListener("webglcontextrestored", onRestore);
      discardPrograms();
    }
  };
}

// Draw one oversized triangle per face. Expand the projection by a one-texel
// gutter on each edge, matching the shared cube UV layout in environment.h.
function projectionMaterial(cube: boolean) {
  return {
    isRawShaderMaterial: true,
    glslVersion: "300 es",
    vertexShader: `out vec2 coord;
uniform float span;
void main(){
  vec2 corner=vec2(gl_VertexID==1?3.0:-1.0,gl_VertexID==2?3.0:-1.0);
  coord=corner*span;
  gl_Position=vec4(corner,0.,1.);
}`,
    fragmentShader: `precision highp float;
in vec2 coord;
uniform int face;
out vec4 pixel;
${cube ? "uniform samplerCube envMap; uniform float flipEnvMap;" : "uniform sampler2D envMap;"}
void main(){
  float u=coord.x,v=coord.y;
  vec3 dirs[6]=vec3[6](vec3(1,v,u),vec3(-u,1,-v),vec3(-u,v,1),vec3(-1,v,-u),vec3(-u,-1,v),vec3(u,v,-1));
  vec3 n=normalize(dirs[face]);
  ${cube ? "pixel=texture(envMap,vec3(flipEnvMap*n.x,n.yz));" : "vec2 uv=vec2(atan(n.z,n.x)*0.15915494309,asin(n.y)*0.31830988618)+0.5; pixel=vec4(texture(envMap,uv).rgb,1.0);"}
}`
  };
}

// Project RGBA8 inputs into the sharp atlas level. Only this level requires
// readback. The shared spherical quadrature handles the roughness levels.
function project(gl: any, program: any, data: any, w: number, h: number, size: number) {
  const width = Math.abs(w),
    target = h ? gl.TEXTURE_2D : gl.TEXTURE_CUBE_MAP;
  const previous = gl.getParameter(gl.CURRENT_PROGRAM),
    viewport = gl.getParameter(gl.VIEWPORT);
  const read = gl.getParameter(gl.READ_FRAMEBUFFER_BINDING),
    draw = gl.getParameter(gl.DRAW_FRAMEBUFFER_BINDING);
  const unit = gl.getParameter(gl.ACTIVE_TEXTURE);
  gl.activeTexture(gl.TEXTURE0);
  const tex = gl.getParameter(gl.TEXTURE_BINDING_2D),
    cube = gl.getParameter(gl.TEXTURE_BINDING_CUBE_MAP);
  const src = gl.createTexture(),
    dest = gl.createTexture(),
    fb = gl.createFramebuffer();
  const states = [gl.SCISSOR_TEST, gl.DEPTH_TEST, gl.BLEND, gl.CULL_FACE];
  const enabled = states.filter((cap) => gl.isEnabled(cap));
  const pixels = new Uint8Array(24 * size * size);
  try {
    for (const cap of states) {
      gl.disable(cap);
    }
    gl.bindTexture(gl.TEXTURE_2D, dest);
    gl.texStorage2D(gl.TEXTURE_2D, 1, gl.RGBA8, 3 * size, 2 * size);
    gl.bindFramebuffer(gl.FRAMEBUFFER, fb);
    gl.framebufferTexture2D(
      gl.FRAMEBUFFER,
      gl.COLOR_ATTACHMENT0,
      gl.TEXTURE_2D,
      dest,
      0
    );
    if (gl.checkFramebufferStatus(gl.FRAMEBUFFER) !== gl.FRAMEBUFFER_COMPLETE) {
      throw new Error("Incomplete cube UV framebuffer");
    }
    gl.bindTexture(target, src);
    for (let i = 0; i < (h ? 1 : 6); i++) {
      gl.texImage2D(
        h ? target : gl.TEXTURE_CUBE_MAP_POSITIVE_X + i,
        0,
        gl.RGBA8,
        width,
        h || width,
        0,
        gl.RGBA,
        gl.UNSIGNED_BYTE,
        new Uint8Array(h ? data : data[i])
      );
    }
    gl.texParameteri(target, gl.TEXTURE_MIN_FILTER, gl.NEAREST);
    gl.texParameteri(target, gl.TEXTURE_MAG_FILTER, gl.NEAREST);
    gl.texParameteri(target, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
    gl.texParameteri(target, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
    gl.useProgram(program);
    gl.uniform1i(gl.getUniformLocation(program, "envMap"), 0);
    gl.uniform1f(gl.getUniformLocation(program, "span"), size / (size - 2));
    if (!h) {
      gl.uniform1f(gl.getUniformLocation(program, "flipEnvMap"), w < 0 ? -1 : 1);
    }
    const face = gl.getUniformLocation(program, "face");
    for (let i = 0; i < 6; i++) {
      gl.viewport((i % 3) * size, i < 3 ? 0 : size, size, size);
      gl.uniform1i(face, i);
      gl.drawArrays(gl.TRIANGLES, 0, 3);
    }
    gl.readPixels(0, 0, 3 * size, 2 * size, gl.RGBA, gl.UNSIGNED_BYTE, pixels);
    return pixels;
  } finally {
    gl.useProgram(previous);
    gl.viewport(viewport[0], viewport[1], viewport[2], viewport[3]);
    for (const cap of enabled) {
      gl.enable(cap);
    }
    gl.bindFramebuffer(gl.READ_FRAMEBUFFER, read);
    gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER, draw);
    gl.bindTexture(gl.TEXTURE_2D, tex);
    gl.bindTexture(gl.TEXTURE_CUBE_MAP, cube);
    gl.activeTexture(unit);
    gl.deleteFramebuffer(fb);
    gl.deleteTexture(dest);
    gl.deleteTexture(src);
  }
}
