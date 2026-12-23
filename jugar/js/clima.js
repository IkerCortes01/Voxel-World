// =============================================================================
// ⭐ Movil 1.3 — EL CLIMA Y LA ATMOSFERA (traduccion de src/Clima.h y
// src/render/Precipitacion.h del juego de PC)
// =============================================================================
// PEDIDO: "añade todos los sistemas originales de la version de Computadora,
// adaptarlas para que funcionan igual pero en telefono ... y atmosfera etc".
//
// EL TIEMPO (Clima.h, mismas tablas y reglas):
//   13 tipos, de DESPEJADO a TOLVANERA, cada uno con su perfil (cobertura,
//   oscuridad, agua, granizo, nieve, polvo, viento, rayos/min, niebla).
//   SIN ESTADO: el tiempo es una funcion del reloj del mundo y del sitio. El
//   mundo esta partido en regiones de 640 bloques; cada region parte el
//   tiempo en tramos de 6-12 min de mundo y sortea cada tramo con pesos que
//   dependen del clima de SU centro (temperatura y humedad, mundo.clima) y de
//   la hora (tormentas electricas de tarde, neblina de manana, nieve donde
//   hiela). Entre tramo y tramo cambia en 4 min; lo que se ve lo sigue con
//   inercia (~25 s). Igual que el PC: 1 dia = 1440 s de mundo.
//   ADAPTADO (DERIVADO): el clima del lugar sale de mundo.clima (fbm -1..1)
//   pasado a 0..1, y la temperatura baja con la altura como mundo.temperatura
//   (0.32 °C por bloque sobre el mar): en lo alto de la montana nieva.
//
// LO QUE CAE (Precipitacion.h): un juego FIJO de gotas en una caja de 32 x 32
// bloques anclada a la rejilla del mundo (al andar se pasa entre ellas); su
// altura es el reloj. Bajo techo no cae (cache de la columna mas alta, 64
// columnas por cuadro). Lluvia 16 b/s en rayas de 0.9, granizo 22 b/s,
// nieve 1.6 b/s que se mece, polvo casi horizontal (MEDIDO en el PC: son sus
// constantes). Tope de gotas: 600 en tactil, 1200 en PC (ESTIMADO-MOVIL; el
// PC llega a 3200). Todo en UN draw call, en un buffer que no se reasigna.
// =============================================================================

import { NIVEL_MAR } from './mundo.js';

// ------------------------------------------------------------ Clima.h
export const TIPOS = ['DESPEJADO', 'NUBLADO', 'NEBLINA', 'LLOVIZNA', 'LLUVIA', 'AGUACERO', 'TORMENTA',
  'TORMENTA_ELECTRICA', 'GRANIZADA', 'TORMENTA_TROPICAL', 'NEVADA', 'VENTISCA', 'TOLVANERA'];
export const NOMBRE_TIEMPO = ['Despejado', 'Nublado', 'Neblina', 'Llovizna', 'Lluvia', 'Aguacero', 'Tormenta',
  'Tormenta eléctrica', 'Granizada', 'Tormenta tropical', 'Nevada', 'Ventisca', 'Tolvanera'];
const T = Object.fromEntries(TIPOS.map((n, i) => [n, i]));
//                 cob   osc   agua granizo nieve polvo viento rayos niebla   (MEDIDO: tabla de Clima.h)
const PERFIL = [
  [0.22, 0.00, 0.00, 0.00, 0.00, 0.00, 0.15, 0.0, 0.00],
  [0.80, 0.30, 0.00, 0.00, 0.00, 0.00, 0.25, 0.0, 0.12],
  [0.60, 0.22, 0.00, 0.00, 0.00, 0.00, 0.05, 0.0, 0.80],
  [0.88, 0.40, 0.22, 0.00, 0.00, 0.00, 0.20, 0.0, 0.30],
  [0.95, 0.55, 0.50, 0.00, 0.00, 0.00, 0.35, 0.0, 0.40],
  [1.00, 0.70, 0.85, 0.00, 0.00, 0.00, 0.50, 0.0, 0.55],
  [1.00, 0.80, 0.90, 0.00, 0.00, 0.00, 0.85, 0.5, 0.55],
  [1.00, 0.85, 0.80, 0.00, 0.00, 0.00, 0.60, 8.0, 0.50],
  [1.00, 0.80, 0.35, 0.80, 0.00, 0.00, 0.50, 3.0, 0.40],
  [1.00, 0.88, 1.00, 0.00, 0.00, 0.00, 1.00, 4.0, 0.65],
  [0.95, 0.40, 0.00, 0.00, 0.55, 0.00, 0.20, 0.0, 0.45],
  [1.00, 0.60, 0.00, 0.00, 1.00, 0.00, 1.00, 0.0, 0.85],
  [0.30, 0.15, 0.00, 0.00, 0.00, 1.00, 0.95, 0.0, 0.80],
];
const NP = 9;
const sat = x => x < 0 ? 0 : x > 1 ? 1 : x;
const suave = (a, b, x) => { const t = sat((x - a) / (b - a)); return t * t * (3 - 2 * t); };
const mezclarP = (a, b, t, o = new Float64Array(NP)) => { for (let i = 0; i < NP; i++) o[i] = a[i] + (b[i] - a[i]) * t; return o; };

function pesos(temp, hum, hora, w) {
  const calor = sat(temp), frio = 1 - calor, humedo = sat(hum), seco = 1 - humedo;
  const hiela = suave(0.55, 0.80, frio), liquido = 1 - hiela;
  const tarde = suave(12, 14.5, hora) * (1 - suave(19, 21.5, hora));
  const manana = suave(4.5, 6, hora) * (1 - suave(8.5, 10, hora));
  const templado = sat(1 - Math.abs(calor - 0.45) * 2.5);
  w[0] = 1 + 3 * seco;
  w[1] = 1.1;
  w[2] = 0.6 * humedo * (1 - 0.5 * calor) * (0.3 + 2.5 * manana);
  w[3] = 1.1 * humedo * liquido;
  w[4] = 1.2 * humedo * liquido;
  w[5] = 0.8 * humedo * (0.4 + calor) * liquido;
  w[6] = 0.45 * humedo * liquido;
  w[7] = (0.25 + 0.9 * calor) * (0.25 + humedo) * (0.35 + 2 * tarde) * liquido;
  w[8] = 0.30 * (0.4 + humedo) * templado * (0.5 + tarde) * liquido;
  w[9] = 0.9 * calor * calor * humedo * humedo * liquido;
  w[10] = 2.2 * hiela * (0.3 + humedo);
  w[11] = 0.6 * hiela * hiela;
  w[12] = 1.4 * seco * seco * calor * (1 - hiela);
}

const hash = h => { h >>>= 0; h ^= h >>> 16; h = Math.imul(h, 0x7feb352d) >>> 0; h ^= h >>> 15; h = Math.imul(h, 0x846ca68b) >>> 0; h ^= h >>> 16; return h >>> 0; };
const azar = h => (hash(h) >>> 8) / 16777216;
const TRAMO = 540, CAMBIO = 240, REGION = 640, SEG_DIA = 1440;   // MEDIDO: constantes de Clima.h

function inicioTramo(k, region) {
  const desfase = azar(region ^ 0x9e3779b9) * TRAMO;
  const jitter = (azar((Math.imul(k, 0x85ebca6b) ^ region) >>> 0) - 0.5) * TRAMO * 0.6;
  return k * TRAMO + jitter + desfase;
}
const wTmp = new Float64Array(13);
function tipoDeTramo(k, region, lugar) {
  const t0 = inicioTramo(k, region);
  let dia = (t0 + TRAMO * 0.5) % SEG_DIA; if (dia < 0) dia += SEG_DIA;
  pesos(lugar.temp, lugar.hum, dia / SEG_DIA * 24, wTmp);
  let total = 0; for (let i = 0; i < 13; i++) total += wTmp[i];
  let r = azar((Math.imul(k, 0xc2b2ae35) ^ hash(region + 0x27d4eb2f)) >>> 0) * total;
  for (let i = 0; i < 13; i++) { if (r < wTmp[i]) return i; r -= wTmp[i]; }
  return 0;
}
function perfilRegion(t, region, lugar, out) {
  let k = Math.floor(t / TRAMO);
  for (let i = 0; i < 3 && inicioTramo(k + 1, region) <= t; i++) k++;
  for (let i = 0; i < 3 && inicioTramo(k, region) > t; i++) k--;
  const p = out; p.set(PERFIL[tipoDeTramo(k - 4, region, lugar)]);
  for (let j = k - 3; j <= k; j++) {
    const fin = j < k ? inicioTramo(j + 1, region) : t;
    const f = suave(0, CAMBIO, fin - inicioTramo(j, region));
    mezclarP(p, PERFIL[tipoDeTramo(j, region, lugar)], f, p);
  }
  const f = suave(0, CAMBIO, t - inicioTramo(k, region));
  return f >= 0.5 ? tipoDeTramo(k, region, lugar) : tipoDeTramo(k - 1, region, lugar);
}
const regionHash = (i, j, sal) => hash((Math.imul(i, 0x9E3779B1) ^ hash((Math.imul(j, 0x85EBCA77) + 0x165667B1) >>> 0) ^ sal) >>> 0);

// ------------------------------------------------------------ el estado
export class Clima {
  constructor(semilla) {
    this.sal = hash((semilla >>> 0) ^ 0x51ED270B);   // cada semilla, su historia del tiempo
    this.lugares = new Map();                         // region -> {temp, hum} (cache)
    this.meta = new Float64Array(NP);
    this.p = null;                                    // perfil que se ve (con inercia)
    this.tipo = 0;
    this.forzado = null;                              // ?clima=... (prueba) o null
    this.relampago = 0; this.rayoT = -1; this.rayoSem = 0; this.rayoDist = 1;
    this.tPrev = null; this.tMeta = 0;
    this.vientoX = 1.1; this.vientoZ = 0.4;           // MEDIDO: VIENTO_X/Z de Nubes.h (b/s de mundo)
    this._r = [new Float64Array(NP), new Float64Array(NP), new Float64Array(NP), new Float64Array(NP)];
  }
  forzar(nombre) {
    const k = { despejado: 0, nublado: 1, neblina: 2, llovizna: 3, lluvia: 4, aguacero: 5, tormenta: 7, electrica: 7, granizo: 8, granizada: 8, tropical: 9, nieve: 10, nevada: 10, ventisca: 11, tolvanera: 12 }[String(nombre).toLowerCase()];
    this.forzado = k == null ? null : k; this.p = null;
  }
  // El clima de la region (i, j), medido en su centro (Clima.h: no en la columna del jugador).
  lugar(mundo, i, j) {
    const key = i + ',' + j;
    let l = this.lugares.get(key);
    if (l) return l;
    const x = (i + 1) * REGION, z = (j + 1) * REGION;
    const c = mundo.clima(x, z);
    const h = mundo.alturaTerreno(Math.floor(x), Math.floor(z));
    const celsius = 20 + c.temp * 16 - Math.max(0, h - NIVEL_MAR) * 0.32;   // como mundo.temperatura, sin la hora
    l = { temp: sat((celsius + 2) / 38), hum: sat(0.5 + c.hum * 0.9) };      // DERIVADO
    if (this.lugares.size > 64) this.lugares.clear();
    this.lugares.set(key, l);
    return l;
  }
  perfilEn(mundo, t, x, z, out) {
    const fx = x / REGION - 0.5, fz = z / REGION - 0.5;
    const i = Math.floor(fx), j = Math.floor(fz);
    const ux = suave(0.3, 0.7, fx - i), uz = suave(0.3, 0.7, fz - j);
    const r = this._r, ts = [];
    ts.push(perfilRegion(t, regionHash(i, j, this.sal), this.lugar(mundo, i, j), r[0]));
    ts.push(perfilRegion(t, regionHash(i + 1, j, this.sal), this.lugar(mundo, i + 1, j), r[1]));
    ts.push(perfilRegion(t, regionHash(i, j + 1, this.sal), this.lugar(mundo, i, j + 1), r[2]));
    ts.push(perfilRegion(t, regionHash(i + 1, j + 1, this.sal), this.lugar(mundo, i + 1, j + 1), r[3]));
    const w = [(1 - ux) * (1 - uz), ux * (1 - uz), (1 - ux) * uz, ux * uz];
    let m = 0; for (let k = 1; k < 4; k++) if (w[k] > w[m]) m = k;
    mezclarP(r[0], r[1], ux, r[0]); mezclarP(r[2], r[3], ux, r[2]); mezclarP(r[0], r[2], uz, out);
    return ts[m];
  }

  // dt en segundos reales; horaAbs en horas de juego (1 h = 60 s de mundo).
  actualizar(dt, mundo, pos, horaAbs) {
    const t = horaAbs * 60;
    this.tMeta -= dt;
    if (this.forzado != null) { this.meta.set(PERFIL[this.forzado]); this.tipo = this.forzado; }
    else if (this.tMeta <= 0 || !this.p) { this.tMeta = 0.5; this.tipo = this.perfilEn(mundo, t, pos[0], pos[2], this.meta); }
    if (!this.p) this.p = Float64Array.from(this.meta);
    else mezclarP(this.p, this.meta, 1 - Math.exp(-dt / 25), this.p);   // ~25 s de inercia (Clima.h: seguir)
    const p = this.p;
    // Viento: el de las nubes del PC, mas fuerte con el tiempo (rafagas).
    const v = 1 + p[6] * 6;
    this.vientoX = 1.1 * v; this.vientoZ = 0.4 * v;
    // RAYOS (Clima.h rayosEntre/destello): cada segundo de mundo, su rayo o no.
    const t0 = this.tPrev ?? t; this.tPrev = t;
    if (t > t0 && t - t0 < 5) {
      for (let s = Math.floor(t0); s <= Math.floor(t); s++) {
        const h = hash((Math.imul(s, 0x2545F491) + 0x68E31DA4) >>> 0);
        const prob = p[7] / 60;
        if (prob <= 0 || azar(h) >= prob) continue;
        const rt = s + azar(h ^ 1);
        if (rt <= t0 || rt > t) continue;
        const u = azar(h ^ 2);
        this.rayoT = rt; this.rayoSem = hash(h ^ 4); this.rayoDist = 250 + 6750 * u * u;
      }
    }
    const x = t - this.rayoT;
    let f = 0;
    if (this.rayoT >= 0 && x >= 0 && x <= 0.6) {
      f = Math.exp(-x * 9);
      if (this.rayoSem & 1) f = Math.max(f, 0.8 * Math.exp(-Math.abs(x - 0.12) * 40));
      if (this.rayoSem & 2) f = Math.max(f, 0.6 * Math.exp(-Math.abs(x - 0.24) * 40));
      f *= 0.35 + 0.65 / (1 + this.rayoDist / 1500);
    }
    this.relampago = f;
  }
  get estado() {
    const p = this.p || PERFIL[0];
    return { tipo: TIPOS[this.tipo], nombre: NOMBRE_TIEMPO[this.tipo], cobertura: p[0], oscuridad: p[1], agua: p[2], granizo: p[3], nieve: p[4], polvo: p[5], viento: p[6], rayos: p[7], niebla: p[8], relampago: this.relampago, vientoX: this.vientoX, vientoZ: this.vientoZ };
  }
}

// =============================================================================
// ⭐ AMBIENTE: colores del cielo, luz y niebla (antes en main.js)
// =============================================================================
// Sin clima (o despejado) da EXACTAMENTE lo de Movil 1.2: los efectos del
// tiempo se miden desde la cobertura del despejado (0.22).
// La luna (Atmosfera.h): ciclo de 29.53 noches, el mundo empieza con 10 dias
// de luna (gibosa creciente); `lunaE` = elongacion (0 nueva, PI llena). MEDIDO.
const mezcla = (a, b, t) => [a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t];
const suaveA = (a, b, x) => { const t = Math.min(1, Math.max(0, (x - a) / (b - a))); return t * t * (3 - 2 * t); };
export function ambiente(hora, bajoAgua, clima = null, dias = 0, tMundo = 0) {
  const ang = (hora - 6) / 24 * Math.PI * 2;
  const elev = Math.sin(ang);
  let sd = [Math.cos(ang), elev, 0.28]; const l = Math.hypot(...sd); sd = sd.map(v => v / l);
  const sol = suaveA(-0.12, 0.3, elev);
  const noche = 1 - suaveA(-0.3, 0.02, elev);
  const ocaso = Math.max(0, 1 - Math.abs(elev) / 0.28) * (1 - noche * 0.6);
  let cenit = mezcla([0.012, 0.016, 0.045], [0.30, 0.52, 0.90], sol);
  let horiz = mezcla([0.035, 0.045, 0.09], [0.70, 0.82, 0.95], sol);
  horiz = mezcla(horiz, [0.98, 0.56, 0.30], ocaso * 0.75);
  cenit = mezcla(cenit, [0.35, 0.35, 0.62], ocaso * 0.3);
  let tinte = mezcla([1, 1, 1], [1.05, 0.84, 0.68], ocaso * 0.8);
  let solLuz = Math.max(sol, 0.08);
  const e = clima ? clima.estado : null;
  const lunaE = (((dias + 10) % 29.530588) / 29.530588) * Math.PI * 2;
  const A = { solDir: sd, sol: solLuz, noche, cenit, horizonte: horiz, niebla: horiz, tinte, lunaE, nieblaK: 0, nubes: null, precip: null, relampago: 0, tiempo: e ? e.nombre : '' };
  if (e) {
    // Lo que el tiempo anade sobre el despejado (0 en despejado).
    const cub = Math.max(0, (e.cobertura - 0.22) / 0.78);
    const osc = e.oscuridad;
    const gris = c => { const y = (c[0] * 0.3 + c[1] * 0.55 + c[2] * 0.15); return [y, y, y * 1.04]; };
    A.cenit = mezcla(A.cenit, gris(A.cenit).map(v => v * (1 - 0.55 * osc)), cub * 0.85);
    A.horizonte = mezcla(A.horizonte, gris(A.horizonte).map(v => v * (1 - 0.45 * osc)), cub * 0.8);
    if (e.polvo > 0) A.horizonte = mezcla(A.horizonte, [0.62, 0.50, 0.34].map(v => v * (0.2 + 0.8 * sol)), e.polvo * 0.7);
    A.sol = solLuz * (1 - 0.55 * osc);                       // ESTIMADO: la luz bajo un aguacero, ~45 %
    A.tinte = mezcla(tinte, [0.92, 0.95, 1.0], cub * 0.6);
    A.niebla = A.horizonte;
    A.nieblaK = Math.min(0.85, e.niebla);                    // cuanto se acerca la niebla de distancia
    A.nubes = { cob: e.cobertura, osc, t: tMundo, vx: e.vientoX, vz: e.vientoZ };
    A.precip = { agua: e.agua, granizo: e.granizo, nieve: e.nieve, polvo: e.polvo, vx: e.vientoX, vz: e.vientoZ };
    // Relampago: el cielo y el terreno se encienden un instante.
    const r = e.relampago;
    if (r > 0) {
      A.relampago = r;
      A.cenit = mezcla(A.cenit, [0.85, 0.88, 1.0], r * 0.7);
      A.horizonte = mezcla(A.horizonte, [0.9, 0.92, 1.0], r * 0.6);
      A.niebla = A.horizonte;
      A.sol = Math.min(1.2, A.sol + r * 0.9);
    }
  }
  if (bajoAgua) Object.assign(A, { niebla: [0.04, 0.18, 0.32].map(v => v * (0.3 + 0.7 * sol)), nieblaIni: 1, nieblaFin: 18, nieblaK: 0, tinte: [0.65, 0.85, 1.0], precip: null });
  return A;
}

// =============================================================================
// ⭐ LO QUE CAE DEL CIELO (Precipitacion.h)
// =============================================================================
const LADO = 32, ALTO = 26, DEBAJO = 9;   // MEDIDO: caja, columna y lo que baja bajo el ojo (PC)
const modulo = (a, m) => { const r = a % m; return r < 0 ? r + m : r; };
// clase: [velocidad b/s, largo, ancho, r, g, b, a, sal, maximo relativo]
const CLASES = [
  [16, 0.9, 0.022, 0.70, 0.76, 0.86, 0.55, 0x1234567, 1.0],     // lluvia
  [22, 0.0, 0.07, 0.92, 0.95, 1.00, 0.90, 0x2468ace, 0.5],      // granizo
  [1.6, 0.0, 0.06, 0.97, 0.98, 1.00, 0.85, 0x369cf03, 1.0],     // nieve
  [9, 0.5, 0.03, 0.72, 0.60, 0.42, 0.45, 0x48c159d, 0.6],       // polvo
];
export class Precipitacion {
  constructor(tope) {
    this.tope = tope;
    this.datos = new Float32Array(tope * 4 * 7);   // 4 vertices x (pos3 + rgba)
    this.techos = new Int16Array(LADO * LADO).fill(-1000);
    this.lista = false; this.cursor = 0; this.n = 0;
  }
  renovar(mundo, ox, oz, columnas) {
    if (!this.lista) { columnas = LADO * LADO; this.lista = true; }
    for (let k = 0; k < columnas; k++) {
      const idx = this.cursor; this.cursor = (this.cursor + 1) % (LADO * LADO);
      const ci = (idx / LADO) | 0, cj = idx % LADO;
      const wx = ox - LADO / 2 + modulo(ci - (ox - LADO / 2), LADO);
      const wz = oz - LADO / 2 + modulo(cj - (oz - LADO / 2), LADO);
      this.techos[idx] = mundo.cargado(wx, wz) ? mundo.alturaSuperficie(wx, wz) : -1000;
    }
  }
  // Escribe los quads (en coordenadas de mundo) y devuelve cuantos.
  generar(P, ojo, yaw, pitch, t, luz, mundo) {
    this.n = 0;
    if (!P) return 0;
    const ox = Math.floor(ojo[0]), oz = Math.floor(ojo[2]);
    this.renovar(mundo, ox, oz, 64);
    const cr = Math.cos(yaw), sr = -Math.sin(yaw);                 // derecha de la camara (render.js M4.vista)
    const cp = Math.cos(pitch);
    const fx = -Math.sin(yaw) * cp, fy = Math.sin(pitch), fz = -Math.cos(yaw) * cp;
    const ux = -sr * fy, uy = sr * fx - cr * fz, uz = cr * fy;      // arriba = derecha x frente
    const brillo = 0.25 + 0.75 * luz;
    const cuanto = [P.agua, P.granizo, P.nieve, P.polvo];
    const tf = t % 10000;
    const d = this.datos;
    let n = 0;
    const quad = (ax, ay, az, bx, by, bz, wx, wy, wz, r, g, b, a) => {
      let o = n * 28;
      d[o++] = ax - wx; d[o++] = ay - wy; d[o++] = az - wz; d[o++] = r; d[o++] = g; d[o++] = b; d[o++] = a;
      d[o++] = ax + wx; d[o++] = ay + wy; d[o++] = az + wz; d[o++] = r; d[o++] = g; d[o++] = b; d[o++] = a;
      d[o++] = bx + wx; d[o++] = by + wy; d[o++] = bz + wz; d[o++] = r; d[o++] = g; d[o++] = b; d[o++] = a;
      d[o++] = bx - wx; d[o++] = by - wy; d[o++] = bz - wz; d[o++] = r; d[o++] = g; d[o++] = b; d[o++] = a;
      n++;
    };
    const totalPedido = cuanto.reduce((s, c, i) => s + c * CLASES[i][8], 0);
    const escala = totalPedido > 0 ? Math.min(1, 1 / totalPedido) : 1;
    for (let c = 0; c < 4; c++) {
      if (cuanto[c] <= 0.01) continue;
      const [vel, largo, ancho, r, g, b, alfa, sal, rel] = CLASES[c];
      const cuantas = Math.min(this.tope - n, Math.floor(this.tope * cuanto[c] * rel * escala));
      const vx = P.vx * (c === 3 ? 2.2 : c === 2 ? 0.5 : 0.25), vz = P.vz * (c === 3 ? 2.2 : c === 2 ? 0.5 : 0.25);
      for (let k = 0; k < cuantas; k++) {
        const h = hash((Math.imul(k, 0x9E3779B1) ^ sal) >>> 0);
        const ci = h % LADO, cj = (h >>> 8) % LADO;
        // La casilla del mundo que toca en la caja (anclada a la rejilla)
        const wx = ox - LADO / 2 + modulo(ci - (ox - LADO / 2), LADO);
        const wz = oz - LADO / 2 + modulo(cj - (oz - LADO / 2), LADO);
        const fase = azar(h ^ 0x55);
        let y = ojo[1] - DEBAJO + ALTO - ((tf * vel * (0.85 + 0.3 * fase) + fase * ALTO) % ALTO);
        const techo = this.techos[ci * LADO + cj];
        if (y < techo) continue;                                   // bajo techo no cae
        let x = wx + azar(h ^ 0x11), z = wz + azar(h ^ 0x22);
        const caida = (ALTO - (y - (ojo[1] - DEBAJO))) / vel;      // lo que lleva cayendo
        x += vx * caida * 0.3; z += vz * caida * 0.3;
        if (c === 2) { x += Math.sin(tf * 1.3 + fase * 40) * 0.35; z += Math.cos(tf * 1.1 + fase * 30) * 0.35; }
        const A2 = alfa * brillo;
        if (largo > 0) {
          // Raya: del punto hacia atras en la direccion de caida, ancho de cara a la camara
          let dx = vx / vel, dy = -1, dz = vz / vel; if (c === 3) dy = -0.25;
          const dl = Math.hypot(dx, dy, dz); dx /= dl; dy /= dl; dz /= dl;
          const tx = x - ojo[0], ty = y - ojo[1], tz = z - ojo[2];
          let px = dy * tz - dz * ty, py = dz * tx - dx * tz, pz = dx * ty - dy * tx;
          const pl = Math.hypot(px, py, pz) || 1; px *= ancho / pl; py *= ancho / pl; pz *= ancho / pl;
          quad(x, y, z, x - dx * largo, y - dy * largo, z - dz * largo, px, py, pz, r * brillo, g * brillo, b * brillo, A2);
        } else {
          // Copo o bolita: cuadro que mira a la camara
          const s = ancho;
          quad(x - ux * s, y - uy * s, z - uz * s, x + ux * s, y + uy * s, z + uz * s, cr * s, 0, sr * s, r * brillo, g * brillo, b * brillo, A2);
        }
        if (n >= this.tope) break;
      }
    }
    this.n = n;
    return n;
  }
}
