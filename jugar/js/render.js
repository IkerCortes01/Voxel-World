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
import { BLOQUES } from './bloques.js';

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
out vec3 vUV; out float vLuz; out float vDist; out float vPropia;
void main() {
  vec3 p = aPos / 16.0 + uOrigen;
  if (aBand > 0.5 && aBand < 1.5 && aUV.y < 0.5) {
    p.x += sin(uT * 1.9 + p.x * 0.8 + p.z * 0.6) * 0.06;
    p.z += cos(uT * 1.5 + p.x * 0.5 + p.z * 0.9) * 0.05;
  }
  if (aBand > 1.5 && aBand < 2.5 && fract(p.y) > 0.5) p.y += sin(uT * 1.3 + p.x * 0.9 + p.z * 0.7) * 0.025 - 0.025;
  vUV = vec3(aUV, aCapa);
  // ⭐ Movil 1.3: banda 3 = luz propia (lava, horno encendido): no se apaga de
  // noche y la textura corre despacio, como lava que fluye (ESTIMADO).
  vPropia = 0.0;
  if (aBand > 2.5 && aBand < 3.5) {
    vPropia = 1.0;
    vUV.xy += vec2(sin(uT * 0.5 + p.z * 0.7) * 0.04, uT * 0.03);
  }
  vLuz = aLuz;
  vDist = length(p - uCam);
  gl_Position = uVP * vec4(p, 1.0);
}`;
const FS_TERRENO = `#version 300 es
precision mediump float; precision mediump sampler2DArray;
uniform sampler2DArray uTex; uniform vec3 uNiebla; uniform vec2 uRangoNiebla; uniform float uSol; uniform float uAlfa; uniform vec3 uTinte;
in vec3 vUV; in float vLuz; in float vDist; in float vPropia; out vec4 o;
void main() {
  vec4 t = texture(uTex, vUV);
  if (uAlfa > 0.99 && t.a < 0.5) discard;
  vec3 c = vPropia > 0.5 ? t.rgb * max(vLuz, 0.85) : t.rgb * vLuz * mix(0.16, 1.0, uSol) * uTinte;
  float f = clamp((vDist - uRangoNiebla.x) / (uRangoNiebla.y - uRangoNiebla.x), 0.0, 1.0);
  o = vec4(mix(c, uNiebla, f * f), uAlfa < 0.99 ? uAlfa : 1.0);
}`;
const VS_CIELO = `#version 300 es
out vec2 vNdc;
void main() { vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2) * 2.0 - 1.0; vNdc = p; gl_Position = vec4(p, 0.9999, 1.0); }`;
const FS_CIELO = `#version 300 es
precision highp float;
uniform mat4 uInvVP; uniform vec3 uCam; uniform vec3 uSolDir; uniform vec3 uCenit; uniform vec3 uHorizonte; uniform float uNoche;
uniform vec4 uNubes;   // cobertura, oscuridad, octavas (0 = sin nubes), luz del sol
uniform vec3 uNubesMov; // desplazamiento por el viento (x, z) y tiempo
uniform float uLunaE;  // elongacion lunar: 0 nueva, PI llena (Atmosfera.h)
in vec2 vNdc; out vec4 o;
float h(vec3 p) { p = fract(p * 0.3183099 + 0.1); p *= 17.0; return fract(p.x * p.y * p.z * (p.x + p.y + p.z)); }
float h2(vec2 p) { vec3 q = fract(vec3(p.xyx) * 0.1031); q += dot(q, q.yzx + 33.33); return fract((q.x + q.y) * q.z); }
float ruido(vec2 p) {
  vec2 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f);
  return mix(mix(h2(i), h2(i + vec2(1, 0)), f.x), mix(h2(i + vec2(0, 1)), h2(i + vec2(1, 1)), f.x), f.y);
}
void main() {
  vec4 w = uInvVP * vec4(vNdc, 1.0, 1.0);
  vec3 d = normalize(w.xyz / w.w - uCam);
  float y = clamp(d.y, -1.0, 1.0);
  vec3 c = mix(uHorizonte, uCenit, pow(max(y, 0.0), 0.55));
  if (y < 0.0) c = mix(uHorizonte, uHorizonte * 0.55, min(-y * 3.0, 1.0));
  float s = dot(d, uSolDir);
  c += vec3(1.0, 0.85, 0.55) * pow(max(s, 0.0), 220.0) * 0.6;             // halo
  if (s > 0.9993) c = vec3(1.0, 0.97, 0.86);                               // disco solar
  // ⭐ Movil 1.3: la luna con su fase (Atmosfera.h: 29.53 noches). El disco es
  // una esfera iluminada desde el sol a uLunaE de ella: se dibuja la parte
  // que mira al sol; lo oscuro, apenas mas oscuro que el cielo (luz cenicienta).
  vec3 ld = -uSolDir;
  float l = dot(d, ld);
  if (l > 0.9995) {
    vec3 der = normalize(cross(ld, vec3(0.0, 1.0, 0.0))), arr = cross(der, ld);
    vec2 uv = vec2(dot(d, der), dot(d, arr)) / 0.0316;
    vec3 n = vec3(uv, sqrt(max(0.0, 1.0 - dot(uv, uv))));
    float lit = step(0.0, dot(n, vec3(sin(uLunaE), 0.0, -cos(uLunaE))));
    c = mix(c, vec3(0.88, 0.9, 0.95), mix(0.12, 0.95, lit));
  }
  float cubre = 0.0;
  // ⭐ NUBES: una capa procedural a 120 bloques sobre el ojo, proyectada desde la
  // direccion de la mirada, que viaja con el viento (Nubes.h: 1.1 y 0.4 b/s) y
  // se junta o se abre con la cobertura del clima. 2-3 octavas de ruido de valor
  // por pixel, solo en el triangulo del cielo (ESTIMADO-MOVIL: el PC dibuja
  // cumulos 3D de bolas, aqui seria demasiado).
  if (uNubes.z > 0.5 && y > 0.015) {
    vec2 p = (uCam.xz + d.xz / y * 120.0 + uNubesMov.xy) / 170.0;
    float n = ruido(p) * 0.55 + ruido(p * 2.03 + 7.1) * 0.28;
    if (uNubes.z > 2.5) n += ruido(p * 4.1 - 3.7 + uNubesMov.z * 0.002) * 0.17; else n += 0.085;
    float umbral = 1.0 - uNubes.x;
    float dens = smoothstep(umbral - 0.06, umbral + 0.22, n) * smoothstep(0.015, 0.14, y);
    float base = smoothstep(umbral, umbral + 0.45, n);                        // el centro de la nube, mas gris
    vec3 luz = mix(vec3(0.10, 0.11, 0.15), vec3(1.0, 0.98, 0.95), uNubes.w);
    vec3 nube = luz * mix(1.0, 0.55, base) * (1.0 - 0.6 * uNubes.y);
    nube = mix(nube, uHorizonte, 0.25 * (1.0 - y));                           // se funde con el horizonte
    nube += vec3(1.0, 0.85, 0.6) * pow(max(s, 0.0), 12.0) * 0.25 * uNubes.w;  // borde encendido hacia el sol
    c = mix(c, nube, dens * 0.95);
    cubre = dens;
  }
  if (uNoche > 0.0 && y > 0.0) {                                           // estrellas
    vec3 q = floor(d * 260.0);
    float e = step(0.9975, h(q));
    c += vec3(e) * uNoche * (0.6 + 0.4 * h(q + 3.0)) * (1.0 - cubre);
  }
  o = vec4(c, 1.0);
}`;
// ⭐ Movil 1.3: precipitacion (lluvia, granizo, nieve, polvo) en un solo draw.
const VS_GOTA = `#version 300 es
layout(location=0) in vec3 aPos; layout(location=1) in vec4 aCol;
uniform mat4 uVP; out vec4 vCol;
void main() { vCol = aCol; gl_Position = uVP * vec4(aPos, 1.0); }`;
const FS_GOTA = `#version 300 es
precision mediump float; in vec4 vCol; out vec4 o;
void main() { o = vCol; }`;
// ⭐ Movil 1.3: el objeto en la mano y el brazo, en espacio de la camara.
// aCol.a > 0.5: textura (capa aCapa) x color; si no, color liso (el brazo).
const VS_MANO = `#version 300 es
layout(location=0) in vec3 aPos; layout(location=1) in vec3 aUV; layout(location=2) in vec4 aCol;
uniform mat4 uP; out vec3 vUV; out vec4 vCol;
void main() { vUV = aUV; vCol = aCol; gl_Position = uP * vec4(aPos, 1.0); }`;
const FS_MANO = `#version 300 es
precision mediump float; precision mediump sampler2DArray;
uniform sampler2DArray uTex; uniform float uSol; uniform vec3 uTinte;
in vec3 vUV; in vec4 vCol; out vec4 o;
void main() {
  vec4 t = vCol.a > 0.5 ? texture(uTex, vUV) : vec4(1.0);
  if (t.a < 0.5) discard;
  o = vec4(t.rgb * vCol.rgb * mix(0.22, 1.0, min(uSol, 1.0)) * uTinte, 1.0);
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

    // ⭐ Movil 1.3: gotas (pos3 + rgba) y mano (pos3 + uv capa + rgba), buffers
    // reservados una vez; cada cuadro solo se reescriben (bufferSubData).
    this.gota = compilar(gl, VS_GOTA, FS_GOTA);
    this.vaoGota = gl.createVertexArray(); this.vboGota = gl.createBuffer(); this.capGota = 0;
    gl.bindVertexArray(this.vaoGota);
    gl.bindBuffer(gl.ARRAY_BUFFER, this.vboGota);
    gl.enableVertexAttribArray(0); gl.vertexAttribPointer(0, 3, gl.FLOAT, false, 28, 0);
    gl.enableVertexAttribArray(1); gl.vertexAttribPointer(1, 4, gl.FLOAT, false, 28, 12);
    gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, this.ibo);
    gl.bindVertexArray(null);
    this.mano = compilar(gl, VS_MANO, FS_MANO);
    this.datosMano = new Float32Array(24 * 4 * 10);            // hasta 24 quads
    this.vaoMano = gl.createVertexArray(); this.vboMano = gl.createBuffer();
    gl.bindVertexArray(this.vaoMano);
    gl.bindBuffer(gl.ARRAY_BUFFER, this.vboMano);
    gl.bufferData(gl.ARRAY_BUFFER, this.datosMano.byteLength, gl.DYNAMIC_DRAW);
    gl.enableVertexAttribArray(0); gl.vertexAttribPointer(0, 3, gl.FLOAT, false, 40, 0);
    gl.enableVertexAttribArray(1); gl.vertexAttribPointer(1, 3, gl.FLOAT, false, 40, 12);
    gl.enableVertexAttribArray(2); gl.vertexAttribPointer(2, 4, gl.FLOAT, false, 40, 24);
    gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, this.ibo);
    gl.bindVertexArray(null);
    this.calidadNubes = 3;                                     // octavas: 3 alta, 2 baja, 0 sin nubes

    this.escala = 1;
    this.vistaChunks = 0;
    this.trisDibujados = 0;
  }

  // ⭐ Movil 1.3: varias hojas (PNG con transparencia + JPG opaco, ver
  // js/capas.js) apiladas en la misma TEXTURE_2D_ARRAY, una detras de otra.
  async cargarAtlas(hojas, tile = 64, cols = 8) {
    const gl = this.gl;
    const imgs = await Promise.all(hojas.map(async h => { const img = new Image(); img.src = h.url; await img.decode(); return img; }));
    const total = hojas.reduce((s, h) => s + h.capas, 0);
    const tex = gl.createTexture();
    gl.bindTexture(gl.TEXTURE_2D_ARRAY, tex);
    gl.texStorage3D(gl.TEXTURE_2D_ARRAY, Math.log2(tile) + 1, gl.RGBA8, tile, tile, total);
    const capa = new Uint8Array(tile * tile * 4);
    let l = 0;
    for (let k = 0; k < hojas.length; k++) {
      const img = imgs[k];
      const cv = document.createElement('canvas');
      cv.width = img.width; cv.height = img.height;
      const cx = cv.getContext('2d', { willReadFrequently: true });
      cx.drawImage(img, 0, 0);
      const todo = cx.getImageData(0, 0, img.width, img.height).data;
      for (let i = 0; i < hojas[k].capas; i++, l++) {
        const ox = (i % cols) * tile, oy = Math.floor(i / cols) * tile;
        for (let y = 0; y < tile; y++) {
          const src = ((oy + y) * img.width + ox) * 4;
          capa.set(todo.subarray(src, src + tile * 4), y * tile * 4);
        }
        gl.texSubImage3D(gl.TEXTURE_2D_ARRAY, 0, 0, 0, l, tile, tile, 1, gl.RGBA, gl.UNSIGNED_BYTE, capa);
      }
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
    const N = A.nubes;
    gl.uniform4f(this.cielo.u.uNubes, N ? N.cob : 0, N ? N.osc : 0, N ? this.calidadNubes : 0, Math.min(1, A.sol));
    gl.uniform3f(this.cielo.u.uNubesMov, N ? (N.t * N.vx) % 100000 : 0, N ? (N.t * N.vz) % 100000 : 0, N ? N.t % 10000 : 0);
    gl.uniform1f(this.cielo.u.uLunaE, A.lunaE ?? Math.PI);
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
    // ⭐ Movil 1.3: la niebla del clima (neblina, aguacero, ventisca) acerca la
    // de distancia; con nieblaK = 0 queda la de siempre.
    const nk = A.nieblaK || 0;
    const nIni = (A.nieblaIni ?? lejos * 0.55) * (1 - 0.92 * nk), nFin = Math.max(nIni + 6, (A.nieblaFin ?? lejos - 4) * (1 - 0.8 * nk));
    this.rangoNiebla = [nIni, nFin];
    gl.uniform2f(T.u.uRangoNiebla, nIni, nFin);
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
    // ⭐ Movil 1.3: lo que cae del cielo, un draw call (clima.js Precipitacion)
    if (e.gotas && e.gotas.n > 0) {
      const G = this.gota, n = e.gotas.n, bytes = n * 4 * 28;
      gl.useProgram(G.p);
      gl.uniformMatrix4fv(G.u.uVP, false, VP);
      gl.bindVertexArray(this.vaoGota);
      gl.bindBuffer(gl.ARRAY_BUFFER, this.vboGota);
      if (this.capGota < e.gotas.datos.byteLength) { gl.bufferData(gl.ARRAY_BUFFER, e.gotas.datos.byteLength, gl.DYNAMIC_DRAW); this.capGota = e.gotas.datos.byteLength; }
      gl.bufferSubData(gl.ARRAY_BUFFER, 0, e.gotas.datos, 0, bytes / 4);
      gl.drawElements(gl.TRIANGLES, n * 6, gl.UNSIGNED_INT, 0);
      tris += n * 2;
    }
    gl.depthMask(true); gl.disable(gl.BLEND);
    if (e.mano) tris += this.dibujarMano(e.mano, asp, A);
    gl.bindVertexArray(null);
    this.trisDibujados = tris;
    this.VP = VP;
  }

  // ===========================================================================
  // ⭐ Movil 1.3 — EL OBJETO EN LA MANO (primera persona)
  // ===========================================================================
  // PEDIDO: "añade los modelos 3D ... items/herramientas en la mano". Un cubo
  // con las texturas del bloque (arriba, abajo, lados) o, para plantas, objetos
  // y herramientas, una tarjeta con su dibujo (recorte por alfa), mas el brazo:
  // una caja de manga y mano. Todo en espacio de camara con su propia
  // proyeccion y la profundidad borrada antes: nunca atraviesa una pared.
  // Coste: <= 9 quads (18 triangulos), un draw call. ESTIMADO-MOVIL: medidas.
  dibujarMano(m, asp, A) {
    const gl = this.gl, M = this.mano, d = this.datosMano;
    let n = 0;
    const fase = (m.balanceo || 0) * Math.PI * 2, golpe = m.golpe || 0;
    // Pose: balanceo al andar y golpe hacia delante y abajo.
    const bx = Math.cos(fase) * 0.012, by = -Math.abs(Math.sin(fase)) * 0.018;
    const g = Math.sin(Math.min(1, golpe) * Math.PI);
    const rotX = -g * 0.9, rotY = 0.62 + g * 0.25;
    const ox = 0.42 + bx - g * 0.08, oy = -0.31 + by - g * 0.06, oz = -0.82 - g * 0.12;
    const cX = Math.cos(rotX), sX = Math.sin(rotX), cY = Math.cos(rotY), sY = Math.sin(rotY);
    const tr = ([x, y, z]) => {           // giro Y, luego X, luego al sitio de la mano
      const x1 = x * cY + z * sY, z1 = -x * sY + z * cY;
      const y2 = y * cX - z1 * sX, z2 = y * sX + z1 * cX;
      return [x1 + ox, y2 + oy, z2 + oz];
    };
    const v = (p, u, w, capa, r, gg, b, tex) => { let o = n * 10; d[o++] = p[0]; d[o++] = p[1]; d[o++] = p[2]; d[o++] = u; d[o++] = w; d[o++] = capa; d[o++] = r; d[o++] = gg; d[o++] = b; d[o++] = tex; n++; };
    // Caja: 6 caras con sombreado por cara (como el mallado).
    const CARAS = [
      [[1, 0, 0], [0, 1, 0], [0, 0, 1], 0.80, 2], [[-1, 0, 0], [0, 0, 1], [0, 1, 0], 0.80, 2],
      [[0, 1, 0], [0, 0, 1], [1, 0, 0], 1.00, 0], [[0, -1, 0], [1, 0, 0], [0, 0, 1], 0.50, 1],
      [[0, 0, 1], [1, 0, 0], [0, 1, 0], 0.66, 2], [[0, 0, -1], [0, 1, 0], [1, 0, 0], 0.66, 2],
    ];
    const caja = (cx, cy, cz, hx, hy, hz, col, tex, giro) => {
      for (const [nn, e1, e2, luz, k] of CARAS) {
        const esq = [[0, 0], [1, 0], [1, 1], [0, 1]];
        for (const [a, b] of esq) {
          let px = (nn[0] > 0 ? 1 : nn[0] < 0 ? -1 : 0), py = (nn[1] > 0 ? 1 : nn[1] < 0 ? -1 : 0), pz = (nn[2] > 0 ? 1 : nn[2] < 0 ? -1 : 0);
          // origen de la cara en -1..1 y los dos ejes
          const s1 = a * 2 - 1, s2 = b * 2 - 1;
          if (nn[0] === 0) px = e1[0] * s1 + e2[0] * s2; else px = nn[0];
          if (nn[1] === 0) py = e1[1] * s1 + e2[1] * s2; else py = nn[1];
          if (nn[2] === 0) pz = e1[2] * s1 + e2[2] * s2; else pz = nn[2];
          const p = giro([cx + px * hx, cy + py * hy, cz + pz * hz]);
          const u = nn[1] !== 0 ? (px + 1) / 2 : (nn[0] !== 0 ? (pz + 1) / 2 : (px + 1) / 2);
          const w = nn[1] !== 0 ? (pz + 1) / 2 : 1 - (py + 1) / 2;
          v(p, u, w, tex ? tex[k] : 0, col[0] * luz, col[1] * luz, col[2] * luz, tex ? 1 : 0);
        }
      }
    };
    // El brazo: manga y mano, del borde de la pantalla hacia el objeto.
    const brazo = p => { // giro del brazo: sigue el golpe pero menos
      const x1 = p[0], y1 = p[1] * Math.cos(rotX * 0.7) - p[2] * Math.sin(rotX * 0.7), z1 = p[1] * Math.sin(rotX * 0.7) + p[2] * Math.cos(rotX * 0.7);
      return [x1 + 0.53 + bx - g * 0.05, y1 - 0.50 + by - g * 0.05, z1 - 0.66 - g * 0.10];
    };
    caja(0, -0.02, 0.14, 0.075, 0.075, 0.2, [0.30, 0.42, 0.60], null, brazo);          // manga (ESTIMADO)
    caja(-0.02, 0.05, -0.11, 0.062, 0.062, 0.065, [0.80, 0.60, 0.46], null, brazo);       // mano
    const id = m.id | 0, D = id ? BLOQUES[id] : null;
    if (D && D.forma !== 'nada') {
      const plano = D.forma !== 'cubo' && D.forma !== 'nopal' && D.forma !== 'caja' && D.forma !== 'agua' && D.forma !== 'lava' && D.forma !== 'capa';
      if (!plano) caja(0, 0, 0, 0.09, 0.09, 0.09, [1, 1, 1], D.tex, tr);
      else {
        // Tarjeta de cara a la camara, inclinada como se lleva una herramienta.
        const capa = D.tex[0], s = 0.15;
        const q = (x, y) => tr([x * s, y * s + 0.05, 0]);
        v(q(-1, -1), 0, 1, capa, 1, 1, 1, 1); v(q(1, -1), 1, 1, capa, 1, 1, 1, 1); v(q(1, 1), 1, 0, capa, 1, 1, 1, 1); v(q(-1, 1), 0, 0, capa, 1, 1, 1, 1);
        v(q(1, -1), 1, 1, capa, 0.8, 0.8, 0.8, 1); v(q(-1, -1), 0, 1, capa, 0.8, 0.8, 0.8, 1); v(q(-1, 1), 0, 0, capa, 0.8, 0.8, 0.8, 1); v(q(1, 1), 1, 0, capa, 0.8, 0.8, 0.8, 1);
      }
    }
    const P = M4.perspectiva(70 * Math.PI / 180, asp, 0.02, 4);
    gl.clear(gl.DEPTH_BUFFER_BIT);
    gl.enable(gl.DEPTH_TEST); gl.disable(gl.CULL_FACE); gl.disable(gl.BLEND);
    gl.useProgram(M.p);
    gl.uniformMatrix4fv(M.u.uP, false, P);
    gl.uniform1f(M.u.uSol, A.sol);
    gl.uniform3fv(M.u.uTinte, A.tinte);
    gl.activeTexture(gl.TEXTURE0); gl.bindTexture(gl.TEXTURE_2D_ARRAY, this.tex);
    gl.uniform1i(M.u.uTex, 0);
    gl.bindVertexArray(this.vaoMano);
    gl.bindBuffer(gl.ARRAY_BUFFER, this.vboMano);
    gl.bufferSubData(gl.ARRAY_BUFFER, 0, d, 0, n * 10);
    gl.drawElements(gl.TRIANGLES, (n >> 2) * 6, gl.UNSIGNED_INT, 0);
    return (n >> 2) * 2;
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
