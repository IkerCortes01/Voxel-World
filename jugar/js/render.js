// =============================================================================
// RENDER — WebGL2 pensado para GPUs de telefono
// =============================================================================
// * Texturas en una TEXTURE_2D_ARRAY: mipmaps sin sangrado entre celdas.
// * Un indice de quads compartido por todos los chunks.
// * Recorte por frustum de cada chunk y orden de cerca a lejos (early-z).
// * Agua en una pasada aparte, translucida, de lejos a cerca.
// * Fauna: todas las cajas de todos los animales en UN draw call por frame.
// =============================================================================

import { CX, CZ, H } from './mundo.js';

// ------------------------------------------------------------------ mat4
export const M4 = {
  perspectiva(fovY, asp, n, f) {
    const t = 1 / Math.tan(fovY / 2), nf = 1 / (n - f);
    return new Float32Array([t / asp, 0, 0, 0, 0, t, 0, 0, 0, 0, (f + n) * nf, -1, 0, 0, 2 * f * n * nf, 0]);
  },
  vista(ojo, yaw, pitch) {
    const cp = Math.cos(pitch);
    const f = [-Math.sin(yaw) * cp, Math.sin(pitch), -Math.cos(yaw) * cp];
    let r = [-f[2], 0, f[0]]; const rl = Math.hypot(r[0], r[2]) || 1; r = [r[0] / rl, 0, r[2] / rl];
    const u = [r[1] * f[2] - r[2] * f[1], r[2] * f[0] - r[0] * f[2], r[0] * f[1] - r[1] * f[0]];
    return new Float32Array([
      r[0], u[0], -f[0], 0, r[1], u[1], -f[1], 0, r[2], u[2], -f[2], 0,
      -(r[0] * ojo[0] + r[1] * ojo[1] + r[2] * ojo[2]),
      -(u[0] * ojo[0] + u[1] * ojo[1] + u[2] * ojo[2]),
      (f[0] * ojo[0] + f[1] * ojo[1] + f[2] * ojo[2]), 1]);
  },
  mul(a, b) {
    const o = new Float32Array(16);
    for (let c = 0; c < 4; c++) for (let r = 0; r < 4; r++) {
      o[c * 4 + r] = a[r] * b[c * 4] + a[4 + r] * b[c * 4 + 1] + a[8 + r] * b[c * 4 + 2] + a[12 + r] * b[c * 4 + 3];
    }
    return o;
  },
  invertir(m) {
    const inv = new Float32Array(16);
    inv[0] = m[5] * m[10] * m[15] - m[5] * m[11] * m[14] - m[9] * m[6] * m[15] + m[9] * m[7] * m[14] + m[13] * m[6] * m[11] - m[13] * m[7] * m[10];
    inv[4] = -m[4] * m[10] * m[15] + m[4] * m[11] * m[14] + m[8] * m[6] * m[15] - m[8] * m[7] * m[14] - m[12] * m[6] * m[11] + m[12] * m[7] * m[10];
    inv[8] = m[4] * m[9] * m[15] - m[4] * m[11] * m[13] - m[8] * m[5] * m[15] + m[8] * m[7] * m[13] + m[12] * m[5] * m[11] - m[12] * m[7] * m[9];
    inv[12] = -m[4] * m[9] * m[14] + m[4] * m[10] * m[13] + m[8] * m[5] * m[14] - m[8] * m[6] * m[13] - m[12] * m[5] * m[10] + m[12] * m[6] * m[9];
    inv[1] = -m[1] * m[10] * m[15] + m[1] * m[11] * m[14] + m[9] * m[2] * m[15] - m[9] * m[3] * m[14] - m[13] * m[2] * m[11] + m[13] * m[3] * m[10];
    inv[5] = m[0] * m[10] * m[15] - m[0] * m[11] * m[14] - m[8] * m[2] * m[15] + m[8] * m[3] * m[14] + m[12] * m[2] * m[11] - m[12] * m[3] * m[10];
    inv[9] = -m[0] * m[9] * m[15] + m[0] * m[11] * m[13] + m[8] * m[1] * m[15] - m[8] * m[3] * m[13] - m[12] * m[1] * m[11] + m[12] * m[3] * m[9];
    inv[13] = m[0] * m[9] * m[14] - m[0] * m[10] * m[13] - m[8] * m[1] * m[14] + m[8] * m[2] * m[13] + m[12] * m[1] * m[10] - m[12] * m[2] * m[9];
    inv[2] = m[1] * m[6] * m[15] - m[1] * m[7] * m[14] - m[5] * m[2] * m[15] + m[5] * m[3] * m[14] + m[13] * m[2] * m[7] - m[13] * m[3] * m[6];
    inv[6] = -m[0] * m[6] * m[15] + m[0] * m[7] * m[14] + m[4] * m[2] * m[15] - m[4] * m[3] * m[14] - m[12] * m[2] * m[7] + m[12] * m[3] * m[6];
    inv[10] = m[0] * m[5] * m[15] - m[0] * m[7] * m[13] - m[4] * m[1] * m[15] + m[4] * m[3] * m[13] + m[12] * m[1] * m[7] - m[12] * m[3] * m[5];
    inv[14] = -m[0] * m[5] * m[14] + m[0] * m[6] * m[13] + m[4] * m[1] * m[14] - m[4] * m[2] * m[13] - m[12] * m[1] * m[6] + m[12] * m[2] * m[5];
    inv[3] = -m[1] * m[6] * m[11] + m[1] * m[7] * m[10] + m[5] * m[2] * m[11] - m[5] * m[3] * m[10] - m[9] * m[2] * m[7] + m[9] * m[3] * m[6];
    inv[7] = m[0] * m[6] * m[11] - m[0] * m[7] * m[10] - m[4] * m[2] * m[11] + m[4] * m[3] * m[10] + m[8] * m[2] * m[7] - m[8] * m[3] * m[6];
    inv[11] = -m[0] * m[5] * m[11] + m[0] * m[7] * m[9] + m[4] * m[1] * m[11] - m[4] * m[3] * m[9] - m[8] * m[1] * m[7] + m[8] * m[3] * m[5];
    inv[15] = m[0] * m[5] * m[10] - m[0] * m[6] * m[9] - m[4] * m[1] * m[10] + m[4] * m[2] * m[9] + m[8] * m[1] * m[6] - m[8] * m[2] * m[5];
    let det = m[0] * inv[0] + m[1] * inv[4] + m[2] * inv[8] + m[3] * inv[12];
    det = det ? 1 / det : 0;
    for (let i = 0; i < 16; i++) inv[i] *= det;
    return inv;
  },
};

// ---------------------------------------------------------------- shaders
const VS_TERRENO = `#version 300 es
layout(location=0) in vec3 aPos;
layout(location=1) in vec2 aUV;
layout(location=2) in float aCapa;
layout(location=3) in float aLuz;
layout(location=4) in float aBand;
uniform mat4 uVP; uniform vec3 uOrigen; uniform vec3 uCam; uniform float uT;
out vec3 vUV; out float vLuz; out float vDist;
void main() {
  vec3 p = aPos / 16.0 + uOrigen;
  if (aBand > 0.5 && aBand < 1.5 && aUV.y < 0.5) {
    p.x += sin(uT * 1.9 + p.x * 0.8 + p.z * 0.6) * 0.06;
    p.z += cos(uT * 1.5 + p.x * 0.5 + p.z * 0.9) * 0.05;
  }
  if (aBand > 1.5 && fract(p.y) > 0.5) p.y += sin(uT * 1.3 + p.x * 0.9 + p.z * 0.7) * 0.025 - 0.025;
  vUV = vec3(aUV, aCapa);
  vLuz = aLuz;
  vDist = length(p - uCam);
  gl_Position = uVP * vec4(p, 1.0);
}`;
const FS_TERRENO = `#version 300 es
precision mediump float; precision mediump sampler2DArray;
uniform sampler2DArray uTex; uniform vec3 uNiebla; uniform vec2 uRangoNiebla; uniform float uSol; uniform float uAlfa; uniform vec3 uTinte;
in vec3 vUV; in float vLuz; in float vDist; out vec4 o;
void main() {
  vec4 t = texture(uTex, vUV);
  if (uAlfa > 0.99 && t.a < 0.5) discard;
  vec3 c = t.rgb * vLuz * mix(0.16, 1.0, uSol) * uTinte;
  float f = clamp((vDist - uRangoNiebla.x) / (uRangoNiebla.y - uRangoNiebla.x), 0.0, 1.0);
  o = vec4(mix(c, uNiebla, f * f), uAlfa < 0.99 ? uAlfa : 1.0);
}`;
const VS_CIELO = `#version 300 es
out vec2 vNdc;
void main() { vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2) * 2.0 - 1.0; vNdc = p; gl_Position = vec4(p, 0.9999, 1.0); }`;
const FS_CIELO = `#version 300 es
precision highp float;
uniform mat4 uInvVP; uniform vec3 uCam; uniform vec3 uSolDir; uniform vec3 uCenit; uniform vec3 uHorizonte; uniform float uNoche;
in vec2 vNdc; out vec4 o;
float h(vec3 p) { p = fract(p * 0.3183099 + 0.1); p *= 17.0; return fract(p.x * p.y * p.z * (p.x + p.y + p.z)); }
void main() {
  vec4 w = uInvVP * vec4(vNdc, 1.0, 1.0);
  vec3 d = normalize(w.xyz / w.w - uCam);
  float y = clamp(d.y, -1.0, 1.0);
  vec3 c = mix(uHorizonte, uCenit, pow(max(y, 0.0), 0.55));
  if (y < 0.0) c = mix(uHorizonte, uHorizonte * 0.55, min(-y * 3.0, 1.0));
  float s = dot(d, uSolDir);
  c += vec3(1.0, 0.85, 0.55) * pow(max(s, 0.0), 220.0) * 0.6;             // halo
  if (s > 0.9993) c = vec3(1.0, 0.97, 0.86);                               // disco solar
  float l = dot(d, -uSolDir);
  if (l > 0.9995) c = mix(c, vec3(0.88, 0.9, 0.95), 0.95);                  // luna
  if (uNoche > 0.0 && y > 0.0) {                                           // estrellas
    vec3 q = floor(d * 260.0);
    float e = step(0.9975, h(q));
    c += vec3(e) * uNoche * (0.6 + 0.4 * h(q + 3.0));
  }
  o = vec4(c, 1.0);
}`;
const VS_COLOR = `#version 300 es
layout(location=0) in vec3 aPos; layout(location=1) in vec3 aCol;
uniform mat4 uVP; uniform vec3 uCam; out vec3 vCol; out float vDist;
void main() { vCol = aCol; vDist = length(aPos - uCam); gl_Position = uVP * vec4(aPos, 1.0); }`;
const FS_COLOR = `#version 300 es
precision mediump float;
uniform vec3 uNiebla; uniform vec2 uRangoNiebla; uniform float uSol; uniform float uLuzPropia;
in vec3 vCol; in float vDist; out vec4 o;
void main() {
  vec3 c = vCol * mix(mix(0.18, 1.0, uSol), 1.0, uLuzPropia);
  float f = clamp((vDist - uRangoNiebla.x) / (uRangoNiebla.y - uRangoNiebla.x), 0.0, 1.0);
  o = vec4(mix(c, uNiebla, f * f), 1.0);
}`;

function compilar(gl, vs, fs) {
  const p = gl.createProgram();
  for (const [tipo, src] of [[gl.VERTEX_SHADER, vs], [gl.FRAGMENT_SHADER, fs]]) {
    const s = gl.createShader(tipo);
    gl.shaderSource(s, src); gl.compileShader(s);
    if (!gl.getShaderParameter(s, gl.COMPILE_STATUS)) throw new Error('Shader: ' + gl.getShaderInfoLog(s));
    gl.attachShader(p, s);
  }
  gl.linkProgram(p);
  if (!gl.getProgramParameter(p, gl.LINK_STATUS)) throw new Error('Programa: ' + gl.getProgramInfoLog(p));
  const u = {};
  const n = gl.getProgramParameter(p, gl.ACTIVE_UNIFORMS);
  for (let i = 0; i < n; i++) { const info = gl.getActiveUniform(p, i); u[info.name] = gl.getUniformLocation(p, info.name); }
  return { p, u };
}

const MAX_QUADS = 98304;

export class Render {
  constructor(canvas) {
    const gl = canvas.getContext('webgl2', { antialias: false, alpha: false, powerPreference: 'high-performance', preserveDrawingBuffer: false });
    if (!gl) throw new Error('Este navegador no tiene WebGL2. Prueba con Chrome actualizado.');
    this.gl = gl; this.canvas = canvas;
    this.terreno = compilar(gl, VS_TERRENO, FS_TERRENO);
    this.cielo = compilar(gl, VS_CIELO, FS_CIELO);
    this.color = compilar(gl, VS_COLOR, FS_COLOR);
    this.vaoVacio = gl.createVertexArray();

    // Indice compartido de quads
    const ind = new Uint32Array(MAX_QUADS * 6);
    for (let q = 0, v = 0, i = 0; q < MAX_QUADS; q++, v += 4) { ind[i++] = v; ind[i++] = v + 1; ind[i++] = v + 2; ind[i++] = v; ind[i++] = v + 2; ind[i++] = v + 3; }
    this.ibo = gl.createBuffer();
    gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, this.ibo);
    gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, ind, gl.STATIC_DRAW);

    // Fauna y contorno: buffers dinamicos
    this.vaoColor = gl.createVertexArray(); this.vboColor = gl.createBuffer();
    gl.bindVertexArray(this.vaoColor);
    gl.bindBuffer(gl.ARRAY_BUFFER, this.vboColor);
    gl.enableVertexAttribArray(0); gl.vertexAttribPointer(0, 3, gl.FLOAT, false, 24, 0);
    gl.enableVertexAttribArray(1); gl.vertexAttribPointer(1, 3, gl.FLOAT, false, 24, 12);
    gl.bindVertexArray(null);

    this.escala = 1;
    this.vistaChunks = 0;
    this.trisDibujados = 0;
  }

  async cargarAtlas(url, tile = 64, cols = 8, capas = 39) {
    const gl = this.gl;
    const img = new Image();
    img.src = url;
    await img.decode();
    const cv = document.createElement('canvas');
    cv.width = img.width; cv.height = img.height;
    const cx = cv.getContext('2d', { willReadFrequently: true });
    cx.drawImage(img, 0, 0);
    const todo = cx.getImageData(0, 0, img.width, img.height).data;
    const tex = gl.createTexture();
    gl.bindTexture(gl.TEXTURE_2D_ARRAY, tex);
    gl.texStorage3D(gl.TEXTURE_2D_ARRAY, Math.log2(tile) + 1, gl.RGBA8, tile, tile, capas);
    const capa = new Uint8Array(tile * tile * 4);
    for (let l = 0; l < capas; l++) {
      const ox = (l % cols) * tile, oy = Math.floor(l / cols) * tile;
      for (let y = 0; y < tile; y++) {
        const src = ((oy + y) * img.width + ox) * 4;
        capa.set(todo.subarray(src, src + tile * 4), y * tile * 4);
      }
      gl.texSubImage3D(gl.TEXTURE_2D_ARRAY, 0, 0, 0, l, tile, tile, 1, gl.RGBA, gl.UNSIGNED_BYTE, capa);
    }
    gl.generateMipmap(gl.TEXTURE_2D_ARRAY);
    gl.texParameteri(gl.TEXTURE_2D_ARRAY, gl.TEXTURE_MIN_FILTER, gl.LINEAR_MIPMAP_LINEAR);
    gl.texParameteri(gl.TEXTURE_2D_ARRAY, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
    gl.texParameteri(gl.TEXTURE_2D_ARRAY, gl.TEXTURE_WRAP_S, gl.REPEAT);
    gl.texParameteri(gl.TEXTURE_2D_ARRAY, gl.TEXTURE_WRAP_T, gl.REPEAT);
    const aniso = gl.getExtension('EXT_texture_filter_anisotropic');
    if (aniso) gl.texParameterf(gl.TEXTURE_2D_ARRAY, aniso.TEXTURE_MAX_ANISOTROPY_EXT, Math.min(4, gl.getParameter(aniso.MAX_TEXTURE_MAX_ANISOTROPY_EXT)));
    this.tex = tex;
  }

  ajustarTamano() {
    const dpr = Math.min(window.devicePixelRatio || 1, 2) * this.escala;
    const w = Math.max(1, Math.round(this.canvas.clientWidth * dpr));
    const h = Math.max(1, Math.round(this.canvas.clientHeight * dpr));
    if (this.canvas.width !== w || this.canvas.height !== h) { this.canvas.width = w; this.canvas.height = h; }
  }

  // Sube (o borra) la malla de un chunk.
  subir(c, m) {
    const gl = this.gl;
    this.liberar(c);
    const g = {};
    for (const k of ['opaco', 'agua']) {
      const part = m[k];
      if (!part.quads) continue;
      const vao = gl.createVertexArray(), vbo = gl.createBuffer();
      gl.bindVertexArray(vao);
      gl.bindBuffer(gl.ARRAY_BUFFER, vbo);
      gl.bufferData(gl.ARRAY_BUFFER, part.datos, gl.STATIC_DRAW);
      gl.enableVertexAttribArray(0); gl.vertexAttribPointer(0, 3, gl.SHORT, false, 12, 0);
      gl.enableVertexAttribArray(1); gl.vertexAttribPointer(1, 2, gl.UNSIGNED_BYTE, true, 12, 6);
      gl.enableVertexAttribArray(2); gl.vertexAttribPointer(2, 1, gl.UNSIGNED_BYTE, false, 12, 8);
      gl.enableVertexAttribArray(3); gl.vertexAttribPointer(3, 1, gl.UNSIGNED_BYTE, true, 12, 9);
      gl.enableVertexAttribArray(4); gl.vertexAttribPointer(4, 1, gl.UNSIGNED_BYTE, false, 12, 10);
      gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, this.ibo);
      gl.bindVertexArray(null);
      g[k] = { vao, vbo, n: Math.min(part.quads, MAX_QUADS) * 6 };
    }
    c.malla = g;
  }
  liberar(c) {
    if (!c.malla) return;
    const gl = this.gl;
    for (const k in c.malla) { gl.deleteVertexArray(c.malla[k].vao); gl.deleteBuffer(c.malla[k].vbo); }
    c.malla = null;
  }

  // escena: { ojo, yaw, pitch, fov, chunks, ambiente, fauna(Float32Array), seleccion }
  dibujar(e) {
    const gl = this.gl;
    this.ajustarTamano();
    gl.viewport(0, 0, this.canvas.width, this.canvas.height);
    const asp = this.canvas.width / this.canvas.height;
    const lejos = e.distancia * 16 + 24;
    const P = M4.perspectiva(e.fov, asp, 0.08, lejos);
    const V = M4.vista(e.ojo, e.yaw, e.pitch);
    const VP = M4.mul(P, V);
    const A = e.ambiente;
    const planos = planosFrustum(VP);

    gl.disable(gl.BLEND); gl.enable(gl.DEPTH_TEST); gl.depthMask(true);
    gl.clearColor(A.niebla[0], A.niebla[1], A.niebla[2], 1);
    gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);

    // Cielo
    gl.depthMask(false); gl.disable(gl.CULL_FACE);
    gl.useProgram(this.cielo.p);
    gl.uniformMatrix4fv(this.cielo.u.uInvVP, false, M4.invertir(VP));
    gl.uniform3fv(this.cielo.u.uCam, e.ojo);
    gl.uniform3fv(this.cielo.u.uSolDir, A.solDir);
    gl.uniform3fv(this.cielo.u.uCenit, A.cenit);
    gl.uniform3fv(this.cielo.u.uHorizonte, A.horizonte);
    gl.uniform1f(this.cielo.u.uNoche, A.noche);
    gl.bindVertexArray(this.vaoVacio);
    gl.drawArrays(gl.TRIANGLES, 0, 3);
    gl.depthMask(true);

    // Chunks visibles, de cerca a lejos
    const vis = [];
    const ojo = e.ojo;
    for (const c of e.chunks) {
      if (!c.malla) continue;
      const x0 = c.cx * CX, z0 = c.cz * CZ;
      if (!cajaVisible(planos, x0 - 1.5, 0, z0 - 1.5, x0 + CX + 1.5, H, z0 + CZ + 1.5)) continue;
      const dx = x0 + 8 - ojo[0], dz = z0 + 8 - ojo[2];
      c._d = dx * dx + dz * dz;
      vis.push(c);
    }
    vis.sort((a, b) => a._d - b._d);
    this.vistaChunks = vis.length;

    const T = this.terreno;
    gl.useProgram(T.p);
    gl.activeTexture(gl.TEXTURE0); gl.bindTexture(gl.TEXTURE_2D_ARRAY, this.tex);
    gl.uniform1i(T.u.uTex, 0);
    gl.uniformMatrix4fv(T.u.uVP, false, VP);
    gl.uniform3fv(T.u.uCam, ojo);
    gl.uniform1f(T.u.uT, e.t);
    gl.uniform3fv(T.u.uNiebla, A.niebla);
    gl.uniform2f(T.u.uRangoNiebla, A.nieblaIni ?? lejos * 0.55, A.nieblaFin ?? lejos - 4);
    gl.uniform1f(T.u.uSol, A.sol);
    gl.uniform3fv(T.u.uTinte, A.tinte);
    gl.uniform1f(T.u.uAlfa, 1);
    gl.enable(gl.CULL_FACE); gl.cullFace(gl.BACK);
    let tris = 0;
    for (const c of vis) {
      const m = c.malla.opaco; if (!m) continue;
      gl.uniform3f(T.u.uOrigen, c.cx * CX, 0, c.cz * CZ);
      gl.bindVertexArray(m.vao);
      gl.drawElements(gl.TRIANGLES, m.n, gl.UNSIGNED_INT, 0);
      tris += m.n / 3;
    }

    // Fauna + contorno del bloque apuntado
    if (e.fauna && e.fauna.length) {
      gl.disable(gl.CULL_FACE);
      this.dibujarColor(VP, e.ojo, A, e.fauna, gl.TRIANGLES, 0);
    }
    if (e.seleccion) {
      gl.enable(gl.POLYGON_OFFSET_FILL);
      this.dibujarColor(VP, e.ojo, A, e.seleccion, gl.LINES, 1);
      gl.disable(gl.POLYGON_OFFSET_FILL);
    }

    // Agua translucida, de lejos a cerca
    gl.useProgram(T.p);
    gl.enable(gl.BLEND); gl.blendFunc(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA);
    gl.depthMask(false); gl.disable(gl.CULL_FACE);
    gl.uniform1f(T.u.uAlfa, 0.72);
    for (let i = vis.length - 1; i >= 0; i--) {
      const c = vis[i], m = c.malla.agua; if (!m) continue;
      gl.uniform3f(T.u.uOrigen, c.cx * CX, 0, c.cz * CZ);
      gl.bindVertexArray(m.vao);
      gl.drawElements(gl.TRIANGLES, m.n, gl.UNSIGNED_INT, 0);
      tris += m.n / 3;
    }
    gl.depthMask(true); gl.disable(gl.BLEND);
    gl.bindVertexArray(null);
    this.trisDibujados = tris;
    this.VP = VP;
  }

  dibujarColor(VP, ojo, A, datos, modo, luzPropia) {
    const gl = this.gl, C = this.color;
    gl.useProgram(C.p);
    gl.uniformMatrix4fv(C.u.uVP, false, VP);
    gl.uniform3fv(C.u.uCam, ojo);
    gl.uniform3fv(C.u.uNiebla, A.niebla);
    gl.uniform2f(C.u.uRangoNiebla, A.nieblaIni ?? 40, A.nieblaFin ?? 80);
    gl.uniform1f(C.u.uSol, A.sol);
    gl.uniform1f(C.u.uLuzPropia, luzPropia);
    gl.bindVertexArray(this.vaoColor);
    gl.bindBuffer(gl.ARRAY_BUFFER, this.vboColor);
    gl.bufferData(gl.ARRAY_BUFFER, datos, gl.STREAM_DRAW);
    gl.drawArrays(modo, 0, datos.length / 6);
  }
}

function planosFrustum(m) {
  const p = [];
  const fila = r => [m[r], m[4 + r], m[8 + r], m[12 + r]];
  const r0 = fila(0), r1 = fila(1), r2 = fila(2), r3 = fila(3);
  for (const [a, s] of [[r0, 1], [r0, -1], [r1, 1], [r1, -1], [r2, 1], [r2, -1]]) {
    p.push([r3[0] + s * a[0], r3[1] + s * a[1], r3[2] + s * a[2], r3[3] + s * a[3]]);
  }
  return p;
}
function cajaVisible(pl, x0, y0, z0, x1, y1, z1) {
  for (const p of pl) {
    const x = p[0] > 0 ? x1 : x0, y = p[1] > 0 ? y1 : y0, z = p[2] > 0 ? z1 : z0;
    if (p[0] * x + p[1] * y + p[2] * z + p[3] < 0) return false;
  }
  return true;
}
