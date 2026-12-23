// =============================================================================
// MALLADO DE CHUNKS
// =============================================================================
// Vertice de 12 bytes (en un telefono la memoria de video manda):
//   int16 x,y,z  (posicion local * 16: precision de 1/16 de bloque)
//   uint8 u,v    (normalizados 0-1)
//   uint8 capa   (capa de la TEXTURE_2D_ARRAY)
//   uint8 luz    (cara * oclusion ambiental * cielo, 0-255)
//   uint8 banderas (1 = se mece con el viento, 2 = agua)
//   uint8 relleno
// Los quads usan un indice compartido (0,1,2, 0,2,3), asi que solo se suben
// vertices.
// =============================================================================

import { B, OPACO, FORMA, BLOQUES, AGUA, NIVEL, HOJA, SOLIDO, MINERALES } from './bloques.js';
import { CX, CZ, H } from './mundo.js';
import { hash3 } from './ruido.js';

const PX = CX + 2, PZ = CZ + 2, PA = PX * PZ;
const pad = new Uint8Array(PA * H);
const altPad = new Uint8Array(PA);

class Constructor {
  constructor(cap = 8192) { this.reservar(cap); this.n = 0; }
  reservar(cap) {
    const viejo = this.u8;
    this.buf = new ArrayBuffer(cap * 12);
    this.i16 = new Int16Array(this.buf);
    this.u8 = new Uint8Array(this.buf);
    if (viejo) this.u8.set(viejo.subarray(0, this.n * 12));
    this.cap = cap;
  }
  v(x, y, z, u, w, capa, luz, band) {
    if (this.n >= this.cap) this.reservar(this.cap * 2);
    const o = this.n * 6, b = this.n * 12;
    this.i16[o] = Math.round(x * 16); this.i16[o + 1] = Math.round(y * 16); this.i16[o + 2] = Math.round(z * 16);
    this.u8[b + 6] = Math.round(u * 255); this.u8[b + 7] = Math.round(w * 255);
    this.u8[b + 8] = capa; this.u8[b + 9] = luz < 0 ? 0 : luz > 255 ? 255 : luz;
    this.u8[b + 10] = band;
    this.n++;
  }
  resultado() { return { datos: this.u8.slice(0, this.n * 12), quads: this.n >> 2 }; }
}
const opacos = new Constructor(32768);
const aguas = new Constructor(4096);

// Las seis caras: normal, origen, e1, e2 con cross(e1, e2) = normal
// (CCW visto desde fuera), sombreado direccional.
const CARAS = [
  { n: [1, 0, 0],  o: [1, 0, 0], e1: [0, 1, 0], e2: [0, 0, 1], luz: 0.80, tex: 2 },
  { n: [-1, 0, 0], o: [0, 0, 0], e1: [0, 0, 1], e2: [0, 1, 0], luz: 0.80, tex: 2 },
  { n: [0, 1, 0],  o: [0, 1, 0], e1: [0, 0, 1], e2: [1, 0, 0], luz: 1.00, tex: 0 },
  { n: [0, -1, 0], o: [0, 0, 0], e1: [1, 0, 0], e2: [0, 0, 1], luz: 0.50, tex: 1 },
  { n: [0, 0, 1],  o: [0, 0, 1], e1: [1, 0, 0], e2: [0, 1, 0], luz: 0.66, tex: 2 },
  { n: [0, 0, -1], o: [0, 0, 0], e1: [0, 1, 0], e2: [1, 0, 0], luz: 0.66, tex: 2 },
];
const AO = [0.42, 0.62, 0.80, 1.0];
const CUEVA = 0.5;   // cara a la que no llega el cielo

function llenarPadding(mundo, c) {
  const cx = c.cx, cz = c.cz;
  const vec = [];
  for (let dz = -1; dz <= 1; dz++) for (let dx = -1; dx <= 1; dx++) vec.push(mundo.chunk(cx + dx, cz + dz));
  for (let pz = 0; pz < PZ; pz++) {
    const lz = pz - 1, sz = lz < 0 ? 0 : lz >= CZ ? 2 : 1, wz = (lz + CZ) % CZ;
    for (let px = 0; px < PX; px++) {
      const lx = px - 1, sx = lx < 0 ? 0 : lx >= CX ? 2 : 1, wx = (lx + CX) % CX;
      const v = vec[sz * 3 + sx];
      const col = px + pz * PX;
      if (!v) {
        // Vecino sin generar: cuenta como roca para no dibujar caras que
        // quedaran tapadas; se remalla cuando el vecino llegue.
        for (let y = 0; y < H; y++) pad[col + y * PA] = B.PIEDRA;
        altPad[col] = H;
        continue;
      }
      const base = wx + (wz << 4);
      for (let y = 0; y < H; y++) pad[col + y * PA] = v.datos[base + (y << 8)];
      altPad[col] = v.alturas[base];
    }
  }
}

const P = (x, y, z) => (x + 1) + (z + 1) * PX + y * PA;
const opacoEn = (x, y, z) => (y < 0 ? 1 : y >= H ? 0 : OPACO[pad[P(x, y, z)]]);
const cieloEn = (x, y, z) => (y >= altPad[(x + 1) + (z + 1) * PX] ? 1 : CUEVA);

// =============================================================================
// ⭐ FOLLAJE QUE NO SE VE COMO CUBOS (Movil 1.2)
// =============================================================================
// PEDIDO: llevar al telefono lo nuevo del PC ("las hojas ya no son cubos",
// src/FollajeArbol.h) "solo si queda barato en FPS".
// En PC el follaje es geometria nueva (ramas y tarjetas). En el telefono eso
// multiplica los triangulos de cada copa, asi que aqui se hace lo barato:
// MISMO numero de vertices y triangulos, pero cada esquina expuesta de una
// copa se desplaza un poco (ruido determinista por la posicion en el MUNDO).
// Como dos caras vecinas comparten la esquina en el mundo, el desplazamiento
// es el mismo para las dos: la copa queda cerrada (sin rendijas) pero su
// silueta es irregular, como un macizo de hojas y no un cubo.
// Solo se mueve una esquina cuyos 8 bloques alrededor son hojas o aire: donde
// toca un tronco, el suelo u otro bloque, queda en su sitio (sin huecos).
// Coste: solo al mallar un chunk (8 lecturas del padding por vertice de
// hoja); cero en el dibujo por cuadro. ESTIMADO-MOVIL (amplitud 0.2 bloque).
const AMPLITUD_HOJA = 0.4;          // desplazamiento total por eje (±0.2 bloque)
const HOJA_O_AIRE = new Uint8Array(256);
HOJA_O_AIRE[B.AIRE] = 1;
for (let id = 0; id < 256; id++) if (HOJA[id]) HOJA_O_AIRE[id] = 1;   // 1.3: todas las especies del PC
let OX = 0, OZ = 0;                 // origen del chunk en el mundo (ruido continuo entre chunks)
function esquinaLibre(x, y, z) {
  if (y < 1 || y >= H) return false;
  for (let dy = -1; dy <= 0; dy++) for (let dz = -1; dz <= 0; dz++) for (let dx = -1; dx <= 0; dx++)
    if (!HOJA_O_AIRE[pad[P(x + dx, y + dy, z + dz)]]) return false;
  return true;
}

export function mallar(mundo, c) {
  llenarPadding(mundo, c);
  OX = c.cx * CX; OZ = c.cz * CZ;
  opacos.n = 0; aguas.n = 0;
  for (let y = 0; y < H; y++) {
    for (let z = 0; z < CZ; z++) {
      for (let x = 0; x < CX; x++) {
        const id = pad[P(x, y, z)];
        if (id === B.AIRE) continue;
        const forma = FORMA[id];
        if (forma === 'cubo') cubo(id, x, y, z);
        else if (forma === 'agua') agua(id, x, y, z);
        else if (forma === 'cruz') cruz(id, x, y, z);
        else if (forma === 'nopal') nopal(x, y, z);
        else if (forma === 'caja') caja(x + 0.18, y, z + 0.18, x + 0.82, y + 0.72, z + 0.82, BLOQUES[id].tex[2], cieloEn(x, y + 1, z), 0);
        else if (forma === 'maguey') maguey(id, x, y, z);
        // ⭐ Movil 1.3
        else if (forma === 'cristal') cristal(id, x, y, z);
        else if (forma === 'tuna') cruz(id, x, y, z, 0.55, 0.26);
        else if (forma === 'alga') { agua(B.AGUA, x, y, z); cruz(id, x, y, z, 0.95, 0.42, 0); }
        else if (forma === 'lava') lava(id, x, y, z);
        else if (forma === 'capa') capa(id, x, y, z);
      }
    }
  }
  return { opaco: opacos.resultado(), agua: aguas.resultado() };
}

function cubo(id, x, y, z) {
  const d = BLOQUES[id], tex = d.tex;
  // ⭐ 1.3: un bloque con luz propia (horno encendido) va en la banda 3: el
  // shader no lo oscurece de noche.
  const band = d.luz ? 3 : 0;   // las hojas en cubo no se mecen: abririan rendijas entre bloques
  const follaje = HOJA_O_AIRE[id] === 1;   // hojas de arbol (no el techo de hojas, que es construccion)
  const transparente = !OPACO[id];          // vidrio: entre dos iguales no hay cara
  for (let f = 0; f < 6; f++) {
    const C = CARAS[f], n = C.n;
    const nx = x + n[0], ny = y + n[1], nz = z + n[2];
    if (ny >= 0 && ny < H) {
      const vec = pad[P(nx, ny, nz)];
      if (OPACO[vec] || (transparente && vec === id)) continue;
    } else if (ny < 0) continue;
    const cielo = d.luz ? 1 : ny >= H ? 1 : cieloEn(nx, ny, nz);
    const capa = tex[C.tex];
    const e1 = C.e1, e2 = C.e2;
    const ao = [0, 0, 0, 0];
    const esq = [[0, 0], [1, 0], [1, 1], [0, 1]];
    for (let k = 0; k < 4; k++) {
      const a = esq[k][0] ? 1 : -1, b = esq[k][1] ? 1 : -1;
      const s1 = opacoEn(nx + e1[0] * a, ny + e1[1] * a, nz + e1[2] * a);
      const s2 = opacoEn(nx + e2[0] * b, ny + e2[1] * b, nz + e2[2] * b);
      const co = opacoEn(nx + e1[0] * a + e2[0] * b, ny + e1[1] * a + e2[1] * b, nz + e1[2] * a + e2[2] * b);
      ao[k] = (s1 && s2) ? 0 : 3 - (s1 + s2 + co);
    }
    // Girar la diagonal del quad cuando la oclusion es anisotropa (evita
    // el "pliegue" oscuro tipico).
    const giro = (ao[0] + ao[2] < ao[1] + ao[3]) ? 1 : 0;
    for (let q = 0; q < 4; q++) {
      const k = (q + giro) & 3;
      const a = esq[k][0], b = esq[k][1];
      let px = x + C.o[0] + e1[0] * a + e2[0] * b;
      let py = y + C.o[1] + e1[1] * a + e2[1] * b;
      let pz = z + C.o[2] + e1[2] * a + e2[2] * b;
      let u, w;
      if (n[1] !== 0) { u = px - x; w = pz - z; }
      else { u = n[0] !== 0 ? (pz - z) : (px - x); w = 1 - (py - y); }
      if (follaje && esquinaLibre(px, py, pz)) {
        const wx = px + OX, wy = py, wz = pz + OZ;   // esquina en el mundo: la misma para las caras vecinas
        px += (hash3(wx, wy, wz, 21) - 0.5) * AMPLITUD_HOJA;
        py += (hash3(wx, wy, wz, 22) - 0.5) * AMPLITUD_HOJA;
        pz += (hash3(wx, wy, wz, 23) - 0.5) * AMPLITUD_HOJA;
      }
      opacos.v(px, py, pz, u, w, capa, 255 * C.luz * AO[ao[k]] * cielo, band);
    }
  }
}

// ⭐ 1.3: el agua que corre tiene nivel (NIVEL 1-7; la fuente, 8): su
// superficie baja a nivel/8 y entre dos aguas no hay cara, salvo la lateral
// hacia un agua MAS BAJA (se ve el escalon).
function agua(id, x, y, z) {
  const arriba = y + 1 < H ? pad[P(x, y + 1, z)] : B.AIRE;
  const nivel = NIVEL[id] || 8;
  const alto = AGUA[arriba] ? 1 : (nivel >= 8 ? 0.875 : Math.max(0.12, nivel / 8 * 0.875));
  for (let f = 0; f < 6; f++) {
    const C = CARAS[f], n = C.n;
    const nx = x + n[0], ny = y + n[1], nz = z + n[2];
    if (ny < 0) continue;
    const vec = ny < H ? pad[P(nx, ny, nz)] : B.AIRE;
    if (OPACO[vec]) continue;
    if (AGUA[vec] && (n[1] !== 0 || NIVEL[vec] >= nivel || AGUA[arriba])) continue;
    const cielo = ny >= H ? 1 : cieloEn(nx, ny, nz);
    const e1 = C.e1, e2 = C.e2;
    const esq = [[0, 0], [1, 0], [1, 1], [0, 1]];
    for (let k = 0; k < 4; k++) {
      const a = esq[k][0], b = esq[k][1];
      const px = x + C.o[0] + e1[0] * a + e2[0] * b;
      let py = y + C.o[1] + e1[1] * a + e2[1] * b;
      const pz = z + C.o[2] + e1[2] * a + e2[2] * b;
      if (py > y + 0.5) py = y + alto;
      const u = n[1] !== 0 ? px - x : (n[0] !== 0 ? pz - z : px - x);
      const w = n[1] !== 0 ? pz - z : 1 - (py - y);
      aguas.v(px, py, pz, u, w, 5, 255 * Math.max(C.luz, 0.75) * cielo, 2);
    }
  }
}

// Dos planos en X, por las dos caras.
// 1.3: alto, radio y banda opcionales (tuna, pedazo de obsidiana, alga).
function cruz(id, x, y, z, altoQ, rQ, bandQ) {
  const d = BLOQUES[id], capa = d.tex[0];
  const jx = (hash3(x, y, z, 5) - 0.5) * 0.3, jz = (hash3(x, y, z, 6) - 0.5) * 0.3;
  const luz = 255 * 0.92 * cieloEn(x, y, z);
  const alto = altoQ ?? d.alto ?? (id === B.PASTO_CORTO ? 0.85 : 1.0);
  const r = rQ ?? (d.alto ? d.alto * 0.7 : 0.45);
  const band = bandQ ?? 1;
  const cx = x + 0.5 + jx, cz = z + 0.5 + jz;
  const planos = [[-r, -r, r, r], [-r, r, r, -r]];
  for (const [ax, az, bx, bz] of planos) {
    for (const lado of [0, 1]) {
      const p = lado ? [[bx, bz], [ax, az]] : [[ax, az], [bx, bz]];
      opacos.v(cx + p[0][0], y, cz + p[0][1], lado, 1, capa, luz * 0.8, band);
      opacos.v(cx + p[1][0], y, cz + p[1][1], 1 - lado, 1, capa, luz * 0.8, band);
      opacos.v(cx + p[1][0], y + alto, cz + p[1][1], 1 - lado, 0, capa, luz, band);
      opacos.v(cx + p[0][0], y + alto, cz + p[0][1], lado, 0, capa, luz, band);
    }
  }
}

// =============================================================================
// ⭐ Movil 1.3 — LAVA, CAPAS Y CRISTALES
// =============================================================================
// Lava: como el agua (superficie a 7/8 si no hay mas lava encima) pero opaca,
// en la pasada de terreno, con luz propia (banda 3) y sin oclusion.
function lava(id, x, y, z) {
  const capaT = BLOQUES[id].tex[0];
  const arriba = y + 1 < H ? pad[P(x, y + 1, z)] : B.AIRE;
  const alto = arriba === id ? 1 : 0.875;
  for (let f = 0; f < 6; f++) {
    const C = CARAS[f], n = C.n;
    const nx = x + n[0], ny = y + n[1], nz = z + n[2];
    if (ny < 0) continue;
    const vec = ny < H ? pad[P(nx, ny, nz)] : B.AIRE;
    if (vec === id || OPACO[vec]) continue;
    const e1 = C.e1, e2 = C.e2;
    for (let k = 0; k < 4; k++) {
      const a = ESQ[k][0], b = ESQ[k][1];
      const px = x + C.o[0] + e1[0] * a + e2[0] * b;
      let py = y + C.o[1] + e1[1] * a + e2[1] * b;
      const pz = z + C.o[2] + e1[2] * a + e2[2] * b;
      if (py > y + 0.5) py = y + alto;
      const u = n[1] !== 0 ? px - x : (n[0] !== 0 ? pz - z : px - x);
      const w = n[1] !== 0 ? pz - z : 1 - (py - y);
      opacos.v(px, py, pz, u, w, capaT, 255 * Math.max(C.luz, 0.85), 3);
    }
  }
}
const ESQ = [[0, 0], [1, 0], [1, 1], [0, 1]];

// Capa fina sobre el suelo (granizo): una caja de alto `alto`.
function capa(id, x, y, z) {
  const d = BLOQUES[id];
  caja(x, y, z, x + 1, y + (d.alto || 0.19), z + 1, d.tex[0], cieloEn(x, y + 1, z), 0);
}

// Caja con sus ocho esquinas ya puestas (la del cristal va girada y pegada a
// su roca): q[i] = [x, y, z] con el orden de bits i = bx + 2*by + 4*bz.
// Las caras en el mismo orden y sentido que CARAS (+x, -x, +y, -y, +z, -z).
const CARAS_Q = [[1, 3, 7, 5], [0, 4, 6, 2], [2, 6, 7, 3], [0, 1, 5, 4], [4, 5, 7, 6], [0, 2, 3, 1]];
function cajaQ(q, capaT, luz, band, flip) {
  for (let f = 0; f < 6; f++) {
    const c = CARAS_Q[f], L = 255 * CARAS[f].luz * luz;
    const uv = [[0, 1], [1, 1], [1, 0], [0, 0]];
    for (let k = 0; k < 4; k++) {
      const kk = flip ? 3 - k : k;
      const p = q[c[kk]];
      opacos.v(p[0], p[1], p[2], uv[kk][0], uv[kk][1], capaT, L, band);
    }
  }
}

// ⭐ CRISTALES (Minerales.h): agarrados a la roca vecina (suelo, techo o pared,
// por ese orden de preferencia), del tamano que dicta lo que dan (1-10, con el
// reparto del PC) y con la forma de su especie: 0 terrones, 1 laminas,
// 2 octaedros, 3 agujas, 4 bolas, 5 cubos (CristalesModelos.h). Cada pieza es
// una caja de 12 triangulos; un cristal son 2-4 piezas: ~40 triangulos, y en
// un chunk hay unos veinte.
const HASTA = [18, 35, 50, 62, 72, 80, 87, 93, 97, 100];
export function cantidadCristal(wx, wy, wz) {
  const dd = Math.floor(hash3(wx, wy, wz, 41) * 100);
  for (let q = 0; q < 10; q++) if (dd < HASTA[q]) return q + 1;
  return 10;
}
// Que vecino lo sostiene: [dx, dy, dz] hacia la roca.
const AGARRES = [[0, -1, 0], [0, 1, 0], [-1, 0, 0], [1, 0, 0], [0, 0, -1], [0, 0, 1]];
function agarreDe(x, y, z) {
  for (let i = 0; i < 6; i++) { const a = AGARRES[i]; const yy = y + a[1]; if (yy >= 0 && yy < H && SOLIDO[pad[P(x + a[0], yy, z + a[2])]] && OPACO[pad[P(x + a[0], yy, z + a[2])]]) return i; }
  return 0;
}
// Piezas de cada modelo en el espacio del cristal: [cx, cz, ancho, alto, giro, inclinacion]
// (x y z en -0.5..0.5 de ancho, y 0..1 de alto, ver Mineral::aLaCasilla).
const PIEZAS = [
  [[-0.12, 0.05, 0.62, 0.55, 0.3, 0.15], [0.18, -0.12, 0.45, 0.42, 1.1, -0.2], [0.02, 0.2, 0.35, 0.3, 2.0, 0.1]],   // terrones
  [[0, 0, 0.9, 0.18, 0.0, 0.05], [0.05, 0.05, 0.7, 0.16, 0.8, 0.0], [-0.05, 0, 0.5, 0.14, 1.6, 0.0]],                 // laminas (rosetas)
  [[0, 0, 0.62, 1.0, 0.785, 0.0], [0.22, 0.18, 0.32, 0.5, 0.2, 0.25]],                                                 // octaedros
  [[0, 0, 0.16, 1.0, 0.2, 0.0], [0.18, 0.08, 0.14, 0.78, 0.9, 0.22], [-0.16, 0.1, 0.13, 0.7, 1.7, -0.25], [0.04, -0.2, 0.12, 0.62, 2.4, 0.3]], // agujas
  [[-0.15, -0.1, 0.42, 0.42, 0.0, 0.0], [0.18, 0.06, 0.36, 0.36, 0.5, 0.0], [-0.02, 0.22, 0.3, 0.3, 1.0, 0.0]],       // bolas
  [[-0.1, -0.08, 0.5, 0.5, 0.2, 0.0], [0.22, 0.15, 0.34, 0.34, 0.9, 0.0], [-0.18, 0.24, 0.26, 0.26, 0.5, 0.0]],       // cubos
];
function cristal(id, x, y, z) {
  const d = BLOQUES[id];
  const wx = x + OX, wz = z + OZ;
  const q = cantidadCristal(wx, y, wz);
  const L = 0.50 + 0.055 * (q - 1), W = 2 * (0.27 + 0.025 * (q - 1));
  const ag = agarreDe(x, y, z), giro = Math.floor(hash3(wx, y, wz, 42) * 4) * Math.PI / 2;
  const cielo = cieloEn(x, y, z);
  const luz = Math.max(0.55, cielo) * 1.05;       // brillan un poco: se ven en la cueva
  // Del espacio del modelo a la casilla, segun el agarre (Mineral::aLaCasilla)
  const aCasilla = (mx, my, mz) => {
    const cg = Math.cos(giro), sg = Math.sin(giro);
    const ax = mx * cg - mz * sg, az = mx * sg + mz * cg;
    const a = ax * W, b = az * W, h = my * L;
    switch (ag) {
      case 0: return [x + 0.5 + a, y + h, z + 0.5 + b];
      case 1: return [x + 0.5 + a, y + 1 - h, z + 0.5 - b];
      case 2: return [x + h, y + 0.5 + a, z + 0.5 + b];
      case 3: return [x + 1 - h, y + 0.5 + a, z + 0.5 - b];
      case 4: return [x + 0.5 + b, y + 0.5 + a, z + h];
      default: return [x + 0.5 - b, y + 0.5 + a, z + 1 - h];
    }
  };
  // Las dos paredes en X cambian la mano del sistema (determinante -1): se
  // invierte el orden para que el triangulo siga mirando hacia fuera.
  const flip = ag === 2 || ag === 3;
  const piezas = PIEZAS[d.modelo || 0];
  for (const [pcx, pcz, an, al, gp, inc] of piezas) {
    const hw = an / 2, cp = Math.cos(gp), sp = Math.sin(gp);
    const qq = [];
    for (let i = 0; i < 8; i++) {
      const bx = i & 1, by = (i >> 1) & 1, bz = (i >> 2) & 1;
      // octaedro: la punta y la base se afinan (caja con la tapa encogida)
      const punta = d.modelo === 2 ? (by ? 0.25 : 0.7) : d.modelo === 3 ? (by ? 0.4 : 1) : 1;
      let lx = (bx ? hw : -hw) * punta, lz = (bz ? hw : -hw) * punta;
      const ly = by ? al : 0;
      lx += inc * ly;
      const rx = lx * cp - lz * sp, rz = lx * sp + lz * cp;
      qq.push(aCasilla(pcx + rx, ly, pcz + rz));
    }
    cajaQ(qq, d.tex[0], luz, 0, flip);
  }
}

// Caja con las seis caras (biznaga, penca de nopal).
function caja(x0, y0, z0, x1, y1, z1, capa, cielo, band) {
  const d = [x1 - x0, y1 - y0, z1 - z0];
  for (let f = 0; f < 6; f++) {
    const C = CARAS[f];
    const esq = [[0, 0], [1, 0], [1, 1], [0, 1]];
    for (let k = 0; k < 4; k++) {
      const a = esq[k][0], b = esq[k][1];
      const px = x0 + (C.o[0] + C.e1[0] * a + C.e2[0] * b) * d[0];
      const py = y0 + (C.o[1] + C.e1[1] * a + C.e2[1] * b) * d[1];
      const pz = z0 + (C.o[2] + C.e1[2] * a + C.e2[2] * b) * d[2];
      const fx = (px - x0) / d[0], fy = (py - y0) / d[1], fz = (pz - z0) / d[2];
      let u, w;
      if (C.n[1] !== 0) { u = fx; w = fz; } else { u = C.n[0] !== 0 ? fz : fx; w = 1 - fy; }
      opacos.v(px, py, pz, u, w, capa, 255 * C.luz * cielo, band);
    }
  }
}

// Penca de nopal: una lamina carnosa (no un cubo), orientada al azar en X o
// en Z para que las pencas apiladas se crucen como en la planta real.
function nopal(x, y, z) {
  const enX = hash3(x, y, z, 9) < 0.5;
  const dx = (hash3(x, y, z, 10) - 0.5) * 0.2;
  const cielo = cieloEn(x, y + 1, z);
  const ancho = 0.4, grosor = 0.08;
  if (enX) caja(x + 0.5 - ancho + dx, y, z + 0.5 - grosor, x + 0.5 + ancho + dx, y + 0.96, z + 0.5 + grosor, 26, cielo, 0);
  else caja(x + 0.5 - grosor, y, z + 0.5 - ancho + dx, x + 0.5 + grosor, y + 0.96, z + 0.5 + ancho + dx, 26, cielo, 0);
}

// Roseta de agave: hojas en dos tramos (ancha en la base, se afila a la punta).
// El pulquero arquea las puntas hacia fuera; el tequilana es mas rigido y erecto.
function maguey(id, x, y, z) {
  const d = BLOQUES[id], capa = d.tex[0];
  const azul = id === B.AGAVE_AZUL;
  // ⭐ 1.3: las especies del PC traen su roseta [hojas, largo, elev. exterior,
  // elev. interior, ancho, curva de la punta]; el pulquero y el azul, la de siempre.
  const R = d.roseta;
  const N = R ? R[0] : azul ? 16 : 12;
  const L = R ? R[1] : azul ? 1.05 : 1.35;
  const cx = x + 0.5, cz = z + 0.5;
  const luzBase = 255 * cieloEn(x, y, z);
  const giro0 = hash3(x, y, z, 12) * Math.PI * 2;
  // El karwinskii y el madrecuixe levantan la roseta sobre un tallo.
  const yb = y + (d.tallo || 0);
  if (d.tallo) caja(x + 0.4, y, z + 0.4, x + 0.6, yb + 0.05, z + 0.6, capa, cieloEn(x, y, z), 0);
  for (let k = 0; k < N; k++) {
    const interior = k % 2 === 1;
    const az = giro0 + (k / N) * Math.PI * 2;
    const elev = (R ? (interior ? R[3] : R[2]) : (interior ? (azul ? 72 : 66) : (azul ? 48 : 34))) * Math.PI / 180;
    const largo = L * (interior ? 0.85 : 1);
    const ca = Math.cos(az), sa = Math.sin(az);
    const px = -sa, pz = ca;                         // perpendicular en el suelo
    const w0 = R ? R[4] : azul ? 0.10 : 0.15, w1 = R ? R[4] * 0.92 : azul ? 0.09 : 0.14;
    const m = largo * 0.5, ce = Math.cos(elev), se = Math.sin(elev);
    const y = yb;   // (la base de la roseta)
    const mx = cx + ca * ce * m, my = y + 0.05 + se * m, mz = cz + sa * ce * m;
    // El pulquero dobla la punta: el segundo tramo baja su elevacion.
    const elev2 = R ? elev - R[5] : azul ? elev : elev - 0.35;
    const tx = mx + ca * Math.cos(elev2) * m, ty = my + Math.sin(elev2) * m, tz = mz + sa * Math.cos(elev2) * m;
    const tramos = [
      [[cx + px * w0, y + 0.05, cz + pz * w0], [cx - px * w0, y + 0.05, cz - pz * w0], [mx - px * w1, my, mz - pz * w1], [mx + px * w1, my, mz + pz * w1], 1, 0.5],
      [[mx + px * w1, my, mz + pz * w1], [mx - px * w1, my, mz - pz * w1], [tx, ty, tz], [tx, ty, tz], 0.5, 0],
    ];
    const luz = luzBase * (0.72 + 0.28 * Math.sin(elev));
    for (const [a, b, c2, d, v0, v1] of tramos) {
      opacos.v(a[0], a[1], a[2], 0, v0, capa, luz * 0.85, 0);
      opacos.v(b[0], b[1], b[2], 1, v0, capa, luz * 0.85, 0);
      opacos.v(c2[0], c2[1], c2[2], 1, v1, capa, luz, 0);
      opacos.v(d[0], d[1], d[2], 0, v1, capa, luz, 0);
      // reverso
      opacos.v(b[0], b[1], b[2], 1, v0, capa, luz * 0.7, 0);
      opacos.v(a[0], a[1], a[2], 0, v0, capa, luz * 0.7, 0);
      opacos.v(d[0], d[1], d[2], 0, v1, capa, luz * 0.8, 0);
      opacos.v(c2[0], c2[1], c2[2], 1, v1, capa, luz * 0.8, 0);
    }
  }
}
