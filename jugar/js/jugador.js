// =============================================================================
// JUGADOR — fisica con paso fijo y raycast
// =============================================================================
// Las constantes son las de src/player/PlayerTypes.h del juego de PC, para que
// se sienta igual: caja de 0.6 x 1.8, ojo a 1.62, caminar 4.317 b/s, correr
// 5.612, gravedad 28 con 1.28 extra al caer, salto de 1.252 bloques.
// Paso fijo de 120 Hz como el nativo: mismo movimiento a cualquier framerate.
//
// ⭐ Movil 1.3 — EL AGUA COMO AGUA Y EL NADO DEL PC
// PEDIDO: "si presionas W dos veces, empiezas a nadar, y gaste energia como si
// corrieras, pero con animacion de nadar y flotes etc y si miras abajo te
// hundes y si miras arriba subes a la superficie" (en el PC) y "añade todos los
// sistemas originales de la version de Computadora [...] en telefono".
// Traduccion de PhysicsSystem.h, MovementSystem.h, GravitySystem.h,
// JumpSystem.h y CollisionSystem.h (inmersion/profundidad):
//   - Lo que cuenta es CUANTA agua le cubre (inmersion 0..1), no tocarla.
//   - Solo esta EN el agua si la columna tiene 1.75 bloques (sale con 1.60) y
//     le cubre 0.60 (sale con 0.45): con menos VADEA, anda por el fondo, mas
//     despacio y saltando menos cuanto mas le cubre.
//   - En el agua honda flota por Arquimedes (linea de flotacion 0.90): quieto,
//     queda con la cabeza fuera. Sin mas, CHAPOTEA (1.15 b/s); con el doble
//     toque de avanzar NADA (2.2 b/s) y gasta como correr (barras.js).
//   - Bajo el agua, o nadando desde la superficie mirando abajo mas de 8°,
//     avanza hacia donde mira: mirando abajo se hunde, mirando arriba sube.
//   - Agacharse lo hunde; el salto lo sube (3.2 b/s) y, contra la orilla con la
//     cabeza fuera, lo saca de un impulso (7 b/s).
// En tierra todo queda como en Movil 1.2 (sin regresiones).
// =============================================================================

import { B, SOLIDO, APUNTABLE, BLOQUES, AGUA, NIVEL } from './bloques.js';
import { H } from './mundo.js';

export const FISICA = {
  ancho: 0.6, alto: 1.8, altoAgachado: 1.5, ojo: 1.62, ojoAgachado: 1.27,
  caminar: 4.317, correr: 5.612, agachado: 1.31, nadar: 2.2, volar: 10, volarRapido: 21,
  gravedad: 28, extraCaida: 1.28, velMaxCaida: 78.4, gravedadAgua: 4.5,
  alturaSalto: 1.252, nadoArriba: 3.2, aceleracion: 40, friccionAire: 0.25,
  alcance: 5.0,
  // ---- ⭐ El agua del PC (PlayerTypes.h, MEDIDO = las constantes del PC) ----
  chapotear: 1.15, aceleracionAgua: 12, friccionAgua: 6, salirOrilla: 7,
  entrarNado: 0.60, salirNado: 0.45, lineaFlotacion: 0.90, frenoVadeo: 0.55, saltoVadeo: 0.45, vadeoMin: 0.08,
  hondoEntrar: 1.75, hondoSalir: 1.60, buceoMin: 8 * Math.PI / 180, amortiguaAgua: 2.2, hundirMax: -6,
  // ESTIMADO-MOVIL: la lava frena como vadear con el agua al pecho (el PC no
  // tiene fisica propia de lava: solo dano)
  frenoLava: 0.5,
};
const PASO = 1 / 120;
const MARGEN_OJO = 0.1;
const HONDO = 8;         // CollisionSystem.h: "lo que pase de ahi cuenta como hondo"

// El agua que hay en una casilla (0..1): un nivel n llena n/8; llena si encima
// tambien hay agua (la columna de un rio o del mar).
function nivelLiquido(mundo, x, y, z) {
  const id = mundo.get(x, y, z);
  if (!AGUA[id]) return 0;
  return AGUA[mundo.get(x, y + 1, z)] ? 1 : NIVEL[id] / 8;
}
const damp = (v, obj, tasa, dt) => v + (obj - v) * (1 - Math.exp(-tasa * dt));

export class Jugador {
  constructor(x, y, z) {
    this.pos = [x, y, z]; this.vel = [0, 0, 0];
    this.yaw = 0; this.pitch = 0;
    this.enSuelo = false; this.enAgua = false; this.ojoEnAgua = false;
    this.volando = false; this.agachado = false; this.corriendo = false;
    this.nadando = false; this.vadeando = false; this.inmersion = 0; this.profundidad = 0;
    this.profCabeza = 0; this.enLava = false; this.chocoPared = false;
    this.acum = 0; this.ojoSuave = FISICA.ojo;
    this.distCaida = 0; this.pasoFase = 0; this.nadoFase = 0;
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

  // ---- CollisionSystem.h: inmersion (0..1) y profundidad de la columna ----
  medirAgua(mundo) {
    const p = this.pos, alto = this.altoActual;
    const x = Math.floor(p[0]), z = Math.floor(p[2]);
    const y0 = Math.floor(p[1]), y1 = Math.floor(p[1] + alto);
    let sup = -1e9, fondo = 1e9;
    for (let y = y0; y <= y1; y++) {
      const n = nivelLiquido(mundo, x, y, z);
      if (n <= 0) continue;
      if (y < fondo) fondo = y;
      if (y + n > sup) sup = y + n;
    }
    let inm = 0;
    if (sup > -1e8) {
      if (nivelLiquido(mundo, x, y1 + 1, z) > 0 && sup >= y1 + 1 - 0.08) inm = 1;
      else inm = Math.max(0, Math.min(1, (sup - Math.max(fondo, p[1])) / alto));
    }
    this.inmersion = inm;
    // Profundidad: solo hace falta saber si llega a 2 (PC: de +3 sobre la cabeza a -4 bajo los pies)
    let prof = 0;
    if (inm > FISICA.vadeoMin) {
      const arriba = y1 + 3;
      if (nivelLiquido(mundo, x, arriba, z) > 0) prof = HONDO;
      else {
        let ys = arriba - 1;
        while (ys >= y0 - 1 && nivelLiquido(mundo, x, ys, z) <= 0) ys--;
        if (ys >= y0 - 1) {
          const s = ys + nivelLiquido(mundo, x, ys, z);
          let yf = ys;
          prof = -1;
          while (nivelLiquido(mundo, x, yf - 1, z) > 0) { if (--yf < y0 - 4) { prof = HONDO; break; } }
          if (prof < 0) prof = s - yf;
        }
      }
    }
    this.profundidad = prof;
    // Agua sobre la cabeza (para el aire): de los ojos a la superficie
    const ey = p[1] + this.ojoSuave, ec = Math.floor(ey);
    const nOjo = nivelLiquido(mundo, x, ec, z);
    // ESTIMADO-MOVIL: flotando quieto la linea de flotacion (0.90 x 1.80 =
    // 1.62) cae justo en el ojo; con 0.1 de margen la cabeza fuera respira y
    // el ojo no entra y sale del agua a cada vaiven.
    this.ojoEnAgua = nOjo > 0 && ey < ec + nOjo - (AGUA[mundo.get(x, ec + 1, z)] ? 0 : MARGEN_OJO);
    if (this.ojoEnAgua) {
      let y = ec;
      while (y < H - 1 && y - ec < 40 && nivelLiquido(mundo, x, y + 1, z) > 0) y++;
      this.profCabeza = y + nivelLiquido(mundo, x, y, z) - ey;
    } else this.profCabeza = 0;
    const pies = mundo.get(x, Math.floor(p[1] + 0.1), z), pecho = mundo.get(x, Math.floor(p[1] + 1.0), z);
    this.enLava = pies === B.LAVA || pecho === B.LAVA;
  }

  paso(dt, mundo, ent, creativo) {
    const p = this.pos, v = this.vel, F = FISICA;
    if (!creativo) this.volando = false;
    this.medirAgua(mundo);
    // Con histeresis: el oleaje no lo saca y lo mete de nadar a cada ola.
    const hondo = this.profundidad >= (this.enAgua ? F.hondoSalir : F.hondoEntrar);
    this.enAgua = !this.volando && hondo && (this.enAgua ? this.inmersion > F.salirNado : this.inmersion >= F.entrarNado);
    this.vadeando = !this.enAgua && !this.volando && this.inmersion > F.vadeoMin;
    // En el agua agacharse es hundirse: no encoge la caja
    this.agachado = !!ent.bajar && !this.volando && !this.enAgua;
    const avanza = ent.mz > 0.1;

    // Direccion deseada en el plano, relativa a la mirada
    const s = Math.sin(this.yaw), c = Math.cos(this.yaw);
    let dx = ent.mx * c - ent.mz * s;   // mz positivo = adelante
    let dz = -ent.mx * s - ent.mz * c;
    const mag = Math.hypot(dx, dz);
    if (mag > 1) { dx /= mag; dz /= mag; }
    // NADAR: el mismo doble toque que corre en tierra (PhysicsSystem.h)
    this.nadando = this.enAgua && !!ent.correr && avanza && !ent.agotado;
    this.corriendo = this.enAgua ? this.nadando : (!!ent.correr && ent.mz > 0.3 && !this.agachado && !ent.agotado);
    const buceaVista = this.enAgua && !ent.bajar && !ent.salto && avanza &&
      (this.inmersion >= 0.999 || (this.nadando && this.pitch < -F.buceoMin));
    const pitchBuceo = Math.abs(this.pitch) < F.buceoMin ? 0 : this.pitch;

    let vmax;
    if (this.volando) vmax = this.corriendo ? F.volarRapido : F.volar;
    else if (this.enAgua) vmax = this.nadando ? F.nadar : F.chapotear;
    else {
      vmax = this.agachado ? F.agachado : this.corriendo ? F.correr : F.caminar;
      if (this.vadeando) vmax *= 1 - F.frenoVadeo * Math.min(1, this.inmersion / F.entrarNado);
    }
    if (this.enLava) vmax *= F.frenoLava;
    let vHoriz = vmax;
    if (buceaVista) vHoriz *= Math.cos(pitchBuceo);
    const objX = dx * vHoriz, objZ = dz * vHoriz;
    if (this.enAgua) {
      // Modelo exponencial del PC (independiente del paso)
      const tasa = mag > 1e-4 ? F.aceleracionAgua : F.friccionAgua;
      v[0] = damp(v[0], objX, tasa, dt); v[2] = damp(v[2], objZ, tasa, dt);
    } else {
      const acel = (this.enSuelo || this.volando) ? F.aceleracion : F.aceleracion * F.friccionAire;
      v[0] += clamp(objX - v[0], -acel * dt, acel * dt);
      v[2] += clamp(objZ - v[2], -acel * dt, acel * dt);
    }

    if (this.volando) {
      const vy = (ent.salto ? 1 : 0) - (ent.bajarVuelo ? 1 : 0);
      const acel = F.aceleracion;
      v[1] += clamp(vy * vmax * 0.8 - v[1], -acel * dt, acel * dt);
    } else if (this.enAgua) {
      // MovementSystem: hundirse agachado, o bucear hacia donde mira
      if (ent.bajar) v[1] = damp(v[1], -F.nadar, F.aceleracionAgua, dt);
      else if (buceaVista) v[1] = damp(v[1], Math.sin(pitchBuceo) * vmax * Math.min(1, ent.mz), F.aceleracionAgua, dt);
      // JumpSystem: el salto sube; contra la orilla con la cabeza fuera, sale
      if (ent.salto) {
        const orilla = this.chocoPared && !this.ojoEnAgua && mag > 0.1;
        v[1] = orilla ? F.salirOrilla : F.nadoArriba;
      }
      // GravitySystem: Arquimedes + amortiguacion
      v[1] -= F.gravedadAgua * (1 - this.inmersion / F.lineaFlotacion) * dt;
      v[1] = damp(v[1], 0, F.amortiguaAgua, dt);
      if (v[1] < F.hundirMax) v[1] = F.hundirMax;
    } else {
      const g = F.gravedad * (v[1] < 0 ? F.extraCaida : 1);
      v[1] = Math.max(v[1] - g * dt, -F.velMaxCaida);
      if (ent.salto && this.enSuelo) {
        v[1] = Math.sqrt(2 * F.gravedad * F.alturaSalto);
        // Con agua hasta la cintura se salta menos: hay que sacar las piernas
        if (this.vadeando) v[1] *= 1 - F.saltoVadeo * Math.min(1, this.inmersion / F.entrarNado);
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
    this.chocoPared = chocoX || chocoZ;
    // Salto automatico (pensado para la pantalla tactil): si choca andando
    // contra un escalon de un bloque con hueco encima, sube solo.
    if ((chocoX || chocoZ) && this.enSuelo && ent.autoSalto && mag > 0.2 && !this.volando && !this.enAgua) {
      const fx = Math.floor(p[0] + Math.sign(dx) * 0.5), fz = Math.floor(p[2] + Math.sign(dz) * 0.5), fy = Math.floor(p[1]);
      if (mundo.solido(fx, fy, fz) && !mundo.solido(fx, fy + 1, fz) && !mundo.solido(fx, fy + 2, fz))
        v[1] = Math.sqrt(2 * F.gravedad * F.alturaSalto);
    }
    if (chocoX) v[0] = 0;
    if (chocoZ) v[2] = 0;
    const chocoY = this.mover(mundo, 1, v[1] * dt);
    if (chocoY) {
      if (v[1] < 0) this.enSuelo = true;
      v[1] = 0;
    } else this.enSuelo = false;

    // El agua (aunque sea poca) y el vuelo amortiguan la caida, como en 1.2
    const amortigua = this.enAgua || this.inmersion > F.vadeoMin || this.volando;
    if (!this.enSuelo && v[1] < 0 && !amortigua) this.distCaida += -v[1] * dt;
    else if (this.enSuelo || amortigua) {
      // al tocar suelo se anota la caida
      if (this.enSuelo && !amortigua && this.distCaida > 0.05) this.aterrizajes.push(this.distCaida);
      this.distCaida = 0;
    }

    const hv = Math.hypot(v[0], v[2]);
    if (this.enSuelo && hv > 0.5) this.pasoFase += hv * dt;
    if (this.enAgua && hv > 0.2) this.nadoFase += hv * dt;   // brazadas (animacion de la mano)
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

  // ⭐ Los bloques solidos que tiene encima de la cabeza hasta el cielo (para
  // el aire de las cuevas, Barras.h). Barato: si la cabeza esta sobre la
  // superficie del chunk no hay nada; si no, se cuenta la columna (<= 80).
  rocaEncima(mundo) {
    const x = Math.floor(this.pos[0]), z = Math.floor(this.pos[2]);
    const y0 = Math.floor(this.pos[1] + this.ojoSuave) + 1;
    const tope = mundo.alturaSuperficie(x, z);
    let n = 0;
    for (let y = y0; y < tope; y++) if (SOLIDO[mundo.get(x, y, z)]) n++;
    return n;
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
