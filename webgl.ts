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
  const onLoss = (event: any) => {
    event.preventDefault();
    lost = true;
    // All GL names from this generation are invalid, even after restoration.
    programs = [];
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
    if (!gl.getShaderParameter(handle, gl.COMPILE_STATUS)) {
      const log = gl.getShaderInfoLog(handle);
      gl.deleteShader(handle);
      throw new Error(log);
    }
    return handle;
  }
  function programFor(material: any) {
    for (const entry of programs) {
      if (entry.material === material && entry.version === material.version) {
        return entry.program;
      }
    }
    if (!material.isMeshBasicMaterial) {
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
    material.onBeforeCompile(sources, renderer);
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
      if (!gl.getProgramParameter(program, gl.LINK_STATUS)) {
        throw new Error(gl.getProgramInfoLog(program));
      }
    } catch (error) {
      gl.deleteProgram(program);
      throw error;
    }
    programs.push({ material, version: material.version, program });
    return program;
  }
  renderer._context = gl;
  renderer.domElement = canvas;
  renderer.getContextAttributes = () => gl.getContextAttributes();
  renderer._graphics = {
    begin: (scene: any) => {
      if (lost || gl.isContextLost()) {
        return false;
      }
      const background = scene.background;
      const solid = background && background.isColor;
      const color = solid ? background : renderer._clearColor;
      gl.viewport(0, 0, gl.drawingBufferWidth, gl.drawingBufferHeight);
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
      const program = programFor(material);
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
      const c = material.color;
      gl.uniform4f(
        gl.getUniformLocation(program, "diffuse"),
        c.r,
        c.g,
        c.b,
        material.opacity
      );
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
      canvas.removeEventListener("webglcontextlost", onLoss);
      canvas.removeEventListener("webglcontextrestored", onRestore);
      for (const entry of programs) {
        gl.deleteProgram(entry.program);
      }
      programs = [];
    }
  };
}
