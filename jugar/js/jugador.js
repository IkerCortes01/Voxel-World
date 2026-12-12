// =============================================================================
// JUGADOR — fisica con paso fijo y raycast
// =============================================================================
// Las constantes son las de src/player/PlayerTypes.h del juego de PC, para que
// se sienta igual: caja de 0.6 x 1.8, ojo a 1.62, caminar 4.317 b/s, correr
// 5.612, gravedad 28 con 1.28 extra al caer, salto de 1.252 bloques.
// Paso fijo de 120 Hz como el nativo: mismo movimiento a cualquier framerate.
// =============================================================================

import { B, SOLIDO, APUNTABLE, BLOQUES } from './bloques.js';
import { H } from './mundo.js';

export const FISICA = {
  ancho: 0.6, alto: 1.8, altoAgachado: 1.5, ojo: 1.62, ojoAgachado: 1.27,
  caminar: 4.317, correr: 5.612, agachado: 1.31, nadar: 2.2, volar: 10, volarRapido: 21,
  gravedad: 28, extraCaida: 1.28, velMaxCaida: 78.4, gravedadAgua: 4.5,
  alturaSalto: 1.252, nadoArriba: 3.2, aceleracion: 40, friccionAire: 0.25,
  alcance: 5.0,
};
const PASO = 1 / 120;

export class Jugador {
  constructor(x, y, z) {
    this.pos = [x, y, z]; this.vel = [0, 0, 0];
    this.yaw = 0; this.pitch = 0;
    this.enSuelo = false; this.enAgua = false; this.ojoEnAgua = false;
    this.volando = false; this.agachado = false; this.corriendo = false;
    this.acum = 0; this.ojoSuave = FISICA.ojo;
    this.distCaida = 0; this.pasoFase = 0;
    this.saltos = 0; this.aterrizajes = [];   // los lee y vacia main.js (barras)
  }

  get ojo() { return [this.pos[0], this.pos[1] + this.ojoSuave, this.pos[2]]; }
  get altoActual() { return this.agachado && !this.volando ? FISICA.altoAgachado : FISICA.alto; }

  // ent: { mx, mz (-1..1, relativo a la mirada), salto, bajar, correr }
  actualizar(dt, mundo, ent, creativo) {
    this.acum = Math.min(this.acum + dt, 0.25);
    while (this.acum >= PASO) { this.paso(PASO, mundo, ent, creativo); this.acum -= PASO; }
    const objetivo = this.agachado && !this.volando ? FISICA.ojoAgachado : FISICA.ojo;
    this.ojoSuave += (objetivo - this.ojoSuave) * Math.min(1, dt * 12);
  }

  paso(dt, mundo, ent, creativo) {
    const p = this.pos, v = this.vel;
    const pies = mundo.get(Math.floor(p[0]), Math.floor(p[1] + 0.1), Math.floor(p[2]));
    const pecho = mundo.get(Math.floor(p[0]), Math.floor(p[1] + 1.0), Math.floor(p[2]));
    this.enAgua = pies === B.AGUA || pecho === B.AGUA;
    this.ojoEnAgua = mundo.get(Math.floor(p[0]), Math.floor(p[1] + this.ojoSuave), Math.floor(p[2])) === B.AGUA;
    if (!creativo) this.volando = false;
    this.agachado = !!ent.bajar && !this.volando;

    // Direccion deseada en el plano, relativa a la mirada
    const s = Math.sin(this.yaw), c = Math.cos(this.yaw);
    let dx = ent.mx * c - ent.mz * s;   // mz positivo = adelante
    let dz = -ent.mx * s - ent.mz * c;
    const mag = Math.hypot(dx, dz);
    if (mag > 1) { dx /= mag; dz /= mag; }
    this.corriendo = !!ent.correr && ent.mz > 0.3 && !this.agachado && !ent.agotado;
    let vmax = this.volando ? (this.corriendo ? FISICA.volarRapido : FISICA.volar)
      : this.enAgua ? FISICA.nadar
      : this.agachado ? FISICA.agachado
      : this.corriendo ? FISICA.correr : FISICA.caminar;
    const objX = dx * vmax, objZ = dz * vmax;
    const acel = (this.enSuelo || this.volando || this.enAgua) ? FISICA.aceleracion : FISICA.aceleracion * FISICA.friccionAire;
    v[0] += clamp(objX - v[0], -acel * dt, acel * dt);
    v[2] += clamp(objZ - v[2], -acel * dt, acel * dt);

    if (this.volando) {
      const vy = (ent.salto ? 1 : 0) - (ent.bajarVuelo ? 1 : 0);
      v[1] += clamp(vy * vmax * 0.8 - v[1], -acel * dt, acel * dt);
    } else if (this.enAgua) {
      v[1] -= FISICA.gravedadAgua * dt;
      if (ent.salto) v[1] = Math.min(v[1] + 18 * dt, FISICA.nadoArriba);
      v[1] = Math.max(v[1], -3);
    } else {
      const g = FISICA.gravedad * (v[1] < 0 ? FISICA.extraCaida : 1);
      v[1] = Math.max(v[1] - g * dt, -FISICA.velMaxCaida);
      if (ent.salto && this.enSuelo) {
        v[1] = Math.sqrt(2 * FISICA.gravedad * FISICA.alturaSalto);
        this.saltos++;
        if (this.corriendo) { v[0] += dx * 0.6; v[2] += dz * 0.6; }
        this.enSuelo = false;
      }
    }

    // Movimiento eje por eje con colision contra la rejilla
    // Agachado no se cae por los bordes (como el juego de PC): si el paso
    // horizontal deja la caja sin suelo debajo, ese eje no se mueve.
    const borde = this.agachado && this.enSuelo;
    const chocoX = this.moverConBorde(mundo, 0, v[0] * dt, borde);
    const chocoZ = this.moverConBorde(mundo, 2, v[2] * dt, borde);
    // Salto automatico (pensado para la pantalla tactil): si choca andando
    // contra un escalon de un bloque con hueco encima, sube solo.
    if ((chocoX || chocoZ) && this.enSuelo && ent.autoSalto && mag > 0.2 && !this.volando && !this.enAgua) {
      const fx = Math.floor(p[0] + Math.sign(dx) * 0.5), fz = Math.floor(p[2] + Math.sign(dz) * 0.5), fy = Math.floor(p[1]);
      if (mundo.solido(fx, fy, fz) && !mundo.solido(fx, fy + 1, fz) && !mundo.solido(fx, fy + 2, fz))
        v[1] = Math.sqrt(2 * FISICA.gravedad * FISICA.alturaSalto);
    }
    if (chocoX) v[0] = 0;
    if (chocoZ) v[2] = 0;
    const chocoY = this.mover(mundo, 1, v[1] * dt);
    if (chocoY) {
      if (v[1] < 0) this.enSuelo = true;
      v[1] = 0;
    } else this.enSuelo = false;

    if (!this.enSuelo && v[1] < 0 && !this.enAgua && !this.volando) this.distCaida += -v[1] * dt;
    else if (this.enSuelo || this.enAgua || this.volando) {
      // al tocar suelo se anota la caida (el agua y el vuelo la amortiguan)
      if (this.enSuelo && !this.volando && this.distCaida > 0.05) this.aterrizajes.push(this.distCaida);
      this.distCaida = 0;
    }

    const hv = Math.hypot(v[0], v[2]);
    if (this.enSuelo && hv > 0.5) this.pasoFase += hv * dt;
    if (p[1] < -20) { p[1] = H + 5; v[1] = 0; }
  }

  moverConBorde(mundo, eje, d, borde) {
    if (!borde || d === 0) return this.mover(mundo, eje, d);
    const antes = this.pos[eje];
    const choco = this.mover(mundo, eje, d);
    if (!this.haySuelo(mundo)) { this.pos[eje] = antes; return true; }
    return choco;
  }
  haySuelo(mundo) {
    const r = FISICA.ancho / 2 - 0.05, p = this.pos, y = Math.floor(p[1] - 0.05);
    for (const [ox, oz] of [[-r, -r], [r, -r], [-r, r], [r, r]])
      if (mundo.solido(Math.floor(p[0] + ox), y, Math.floor(p[2] + oz))) return true;
    return false;
  }

  // Devuelve true si choco en ese eje.
  mover(mundo, eje, d) {
    if (d === 0) return false;
    const p = this.pos;
    const r = FISICA.ancho / 2, alto = this.altoActual;
    p[eje] += d;
    const x0 = Math.floor(p[0] - r), x1 = Math.floor(p[0] + r - 1e-6);
    const y0 = Math.floor(p[1]), y1 = Math.floor(p[1] + alto - 1e-6);
    const z0 = Math.floor(p[2] - r), z1 = Math.floor(p[2] + r - 1e-6);
    for (let x = x0; x <= x1; x++) for (let y = y0; y <= y1; y++) for (let z = z0; z <= z1; z++) {
      if (!mundo.solido(x, y, z)) continue;
      if (eje === 0) p[0] = d > 0 ? x - r - 1e-4 : x + 1 + r + 1e-4;
      else if (eje === 2) p[2] = d > 0 ? z - r - 1e-4 : z + 1 + r + 1e-4;
      else p[1] = d > 0 ? y - alto - 1e-4 : y + 1;
      return true;
    }
    return false;
  }

  // ¿La caja del jugador ocupa este bloque? (para no colocar dentro de uno)
  ocupa(x, y, z) {
    const r = FISICA.ancho / 2, p = this.pos;
    return x + 1 > p[0] - r && x < p[0] + r && y + 1 > p[1] && y < p[1] + this.altoActual && z + 1 > p[2] - r && z < p[2] + r;
  }

  direccion() {
    const cp = Math.cos(this.pitch);
    return [-Math.sin(this.yaw) * cp, Math.sin(this.pitch), -Math.cos(this.yaw) * cp];
  }
}

// DDA (Amanatides & Woo): primer bloque apuntable en el rayo.
export function lanzarRayo(mundo, o, d, max) {
  let x = Math.floor(o[0]), y = Math.floor(o[1]), z = Math.floor(o[2]);
  const sx = Math.sign(d[0]), sy = Math.sign(d[1]), sz = Math.sign(d[2]);
  const tdx = sx ? Math.abs(1 / d[0]) : Infinity, tdy = sy ? Math.abs(1 / d[1]) : Infinity, tdz = sz ? Math.abs(1 / d[2]) : Infinity;
  let tx = sx ? ((sx > 0 ? x + 1 - o[0] : o[0] - x) * tdx) : Infinity;
  let ty = sy ? ((sy > 0 ? y + 1 - o[1] : o[1] - y) * tdy) : Infinity;
  let tz = sz ? ((sz > 0 ? z + 1 - o[2] : o[2] - z) * tdz) : Infinity;
  let n = [0, 0, 0], t = 0;
  while (t <= max) {
    const id = mundo.get(x, y, z);
    if (APUNTABLE[id]) return { x, y, z, id, n, t };
    if (tx < ty && tx < tz) { x += sx; t = tx; tx += tdx; n = [-sx, 0, 0]; }
    else if (ty < tz) { y += sy; t = ty; ty += tdy; n = [0, -sy, 0]; }
    else { z += sz; t = tz; tz += tdz; n = [0, 0, -sz]; }
  }
  return null;
}

const clamp = (v, a, b) => v < a ? a : v > b ? b : v;
