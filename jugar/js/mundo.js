// =============================================================================
// MUNDO — terreno por semilla, biomas mexicanos y chunks
// =============================================================================
// Version reducida del generador multicapa del juego de PC (src/terrain/):
// continentalidad + relieve + cordilleras ridged, clima de dos mapas
// (temperatura y humedad) y cinco biomas. Altura 80 en vez de 128: en un
// telefono cada chunk pesa 20 KB y se mallan menos caras bajo tierra.
//
// Determinista: la vegetacion que cruza fronteras de chunk (arboles) se
// decide por celdas de una rejilla global, no por chunk, asi que un arbol
// partido entre dos chunks sale identico en los dos.
// =============================================================================

import { B, SOLIDO, OPACO, BLOQUES, esFlor, AGUA, NIVEL, ARBOLES, AGAVES, MINERALES } from './bloques.js';
import { Ruido, hash2, hash3 } from './ruido.js';

export const CX = 16, CZ = 16, H = 80;
export const NIVEL_MAR = 28;
export const AREA = CX * CZ;
export const idx = (x, y, z) => x + (z << 4) + (y << 8);

// ⭐ Movil 1.3: tres biomas mas (solo en mundos nuevos, gen 2): el matorral de
// los agaves mezcaleros, la selva baja caducifolia y los volcanes. Van al
// final: el numero de bioma no se guarda, pero la fauna lo lee por indice.
export const BIOMA = { OCEANO: 0, PLAYA: 1, PLANICIE: 2, BOSQUE: 3, DESIERTO: 4, MONTANA: 5, MATORRAL: 6, SELVA_SECA: 7, VOLCAN: 8 };
export const NOMBRE_BIOMA = ['Océano', 'Playa', 'Altiplano', 'Bosque templado', 'Desierto', 'Montaña', 'Matorral', 'Selva seca', 'Volcán'];

// El agua que corre (ver procesarAgua): pasos por segundo y celdas por paso.
// ESTIMADO-MOVIL: el PC simula el agua a 500 Hz con volumen (VHFE.h); en el
// telefono basta con que se derrame por niveles, sin trabar el cuadro.
export const AGUA_HZ = 5, AGUA_POR_PASO = 48;
const AGUA_DE_NIVEL = [0, B.AGUA_1, B.AGUA_2, B.AGUA_3, B.AGUA_4, B.AGUA_5, B.AGUA_6, B.AGUA_7, B.AGUA];

export class Chunk {
  constructor(cx, cz) {
    this.cx = cx; this.cz = cz;
    this.datos = new Uint8Array(AREA * H);
    this.alturas = new Uint8Array(AREA);     // y del bloque opaco mas alto + 1
    this.malla = null;                         // la pone el render
    this.sucio = true;
    this.modificado = false;
  }
  get(x, y, z) { return this.datos[idx(x, y, z)]; }
  recalcularAltura(x, z) {
    let y = H - 1;
    while (y > 0 && !OPACO[this.datos[idx(x, y, z)]]) y--;
    this.alturas[x + (z << 4)] = y + 1;
  }
}

export class Mundo {
  // gen: 1 = el generador de Movil 1.0-1.2, tal cual (los mundos guardados
  // antes de 1.3 siguen saliendo identicos: sus cambios del jugador se guardan
  // como diferencias sobre el terreno generado); 2 = el de 1.3.
  constructor(semilla, mods = {}, gen = 1) {
    this.gen = gen;
    this.aguaCola = new Map();      // "x,y,z" -> [x,y,z]: celdas donde el agua tiene que decidir
    this.semilla = semilla >>> 0;
    this.r = new Ruido(this.semilla);
    this.rClima = new Ruido((this.semilla ^ 0x9E3779B9) >>> 0);
    this.rCueva = new Ruido((this.semilla + 7919) >>> 0);
    this.chunks = new Map();
    this.mods = mods;               // "cx,cz" -> { indice: id } — lo que toco el jugador o la fauna
    this.nectar = new Map();        // "x,y,z" -> { n, t } estado de nectar de flores visitadas
    this.rebrotes = [];             // [{x,y,z,id,t}] plantas comidas que vuelven a crecer
    this.alCambiar = null;          // callback(x,y,z) para remallar
  }

  // ---------------------------------------------------------------- clima
  clima(x, z) {
    const t = this.rClima.fbm2(x / 900 + 31.7, z / 900 - 12.3, 3);
    const h = this.rClima.fbm2(x / 700 - 77.1, z / 700 + 45.9, 3);
    return { temp: t, hum: h };
  }

  // Altura del terreno (sin cuevas ni agua). Funcion pura de (x, z).
  alturaTerreno(x, z) {
    if (this.gen >= 2) return this.alturaTerreno2(x, z);
    return this.alturaBase(x, z);
  }
  alturaBase(x, z) {
    const r = this.r;
    const cont = r.fbm2(x / 520, z / 520, 4);                    // continentes y mares
    const colinas = r.fbm2(x / 140 + 100, z / 140 - 100, 4);      // relieve medio
    const detalle = r.s2(x / 28, z / 28) * 1.6;
    const masc = Math.max(0, r.fbm2(x / 380 - 300, z / 380 + 300, 3) * 1.6 - 0.25); // donde hay cordillera
    const cresta = 1 - Math.abs(r.fbm2(x / 110 + 51, z / 110 + 17, 4));
    let h = 32 + cont * 20 + colinas * 7 + detalle;
    h += masc * cresta * cresta * 34;
    return Math.max(4, Math.min(H - 6, Math.round(h)));
  }

  bioma(x, z, h = this.alturaTerreno(x, z)) {
    if (this.gen >= 2) return this.bioma2(x, z, h);
    if (h < NIVEL_MAR - 1) return BIOMA.OCEANO;
    if (h <= NIVEL_MAR + 1) return BIOMA.PLAYA;
    if (h > 54) return BIOMA.MONTANA;
    const { temp, hum } = this.clima(x, z);
    if (temp > 0.12 && hum < 0.02) return BIOMA.DESIERTO;
    if (hum > -0.05) return BIOMA.BOSQUE;
    return BIOMA.PLANICIE;
  }

  // ===========================================================================
  // ⭐ Movil 1.3 — RELIEVE Y BIOMAS COMO EL PC (gen 2)
  // ===========================================================================
  // PEDIDO: "la generacion de terreno/biomas lo mas fiel posible a PC
  // (cordilleras, volcanes, rios, lagos, costas, cuevas, flora mexicana)".
  // Sobre el relieve de siempre (continentes + colinas + cordilleras ridged):
  //   VOLCANES  uno como mucho por celda de 640 bloques (35 %), cono de 40-60
  //             de radio con crater de lava (src/terrain: lava y basalto).
  //   RIOS      un cauce donde un ruido cruza el cero (|n| < 0.04): en tierra
  //             baja baja hasta el nivel del mar y se llena; en la sierra
  //             queda una barranca seca (el telefono no tiene agua en cota).
  //   LAGOS     manchas de ruido en el altiplano bajo, hundidas bajo el mar.
  centroVolcan(gx, gz) {
    const C = 640;
    if (hash2(gx, gz, this.semilla + 501) > 0.35) return null;
    const R = 40 + Math.floor(hash2(gx, gz, this.semilla + 502) * 20);
    const vx = gx * C + R + 8 + Math.floor(hash2(gx, gz, this.semilla + 503) * (C - 2 * R - 16));
    const vz = gz * C + R + 8 + Math.floor(hash2(gz, gx, this.semilla + 504) * (C - 2 * R - 16));
    return { R, vx, vz };
  }
  volcan(x, z) {
    const v = this.centroVolcan(Math.floor(x / 640), Math.floor(z / 640));
    if (!v) return null;
    const d = Math.hypot(x - v.vx, z - v.vz);
    if (d >= v.R * 1.15) return null;
    return { d, R: v.R, vx: v.vx, vz: v.vz };
  }
  alturaTerreno2(x, z) {
    let h = this.alturaBase(x, z);
    const v = this.volcan(x, z);
    if (v && h > NIVEL_MAR) {
      const t = Math.max(0, 1 - v.d / v.R);
      const cima = Math.min(H - 6, h + 40);
      h = Math.round(h + (cima - h) * Math.pow(t, 1.3));
      if (v.d < 5) h = cima - 5 + Math.round(v.d * 0.6);          // el crater
      return Math.max(4, Math.min(H - 6, h));
    }
    const r = this.r;
    const rio = Math.abs(r.fbm2(x / 260 + 700, z / 260 - 300, 3));
    if (rio < 0.04 && h >= NIVEL_MAR - 1) {
      const f = 1 - rio / 0.04, s = f * f * (3 - 2 * f);
      if (h < 46) h = Math.round(h + (NIVEL_MAR - 2 - h) * Math.min(1, s * 1.6));
      else h = Math.round(h - s * 6);
    }
    const lago = r.fbm2(x / 180 - 900, z / 180 + 400, 3);
    if (lago > 0.5 && h < 42 && h >= NIVEL_MAR - 1) {
      const f = Math.min(1, (lago - 0.5) / 0.12);
      h = Math.round(h + (NIVEL_MAR - 4 - h) * f * f * (3 - 2 * f));
    }
    return Math.max(4, Math.min(H - 6, h));
  }
  bioma2(x, z, h) {
    if (h < NIVEL_MAR - 1) return BIOMA.OCEANO;
    if (h <= NIVEL_MAR + 1) return BIOMA.PLAYA;
    const v = this.volcan(x, z);
    if (v && v.d < v.R * 0.8) return BIOMA.VOLCAN;
    if (h > 54) return BIOMA.MONTANA;
    const { temp, hum } = this.clima(x, z);
    if (temp > 0.12) {
      if (hum < -0.06) return BIOMA.DESIERTO;
      if (hum < 0.14) return BIOMA.MATORRAL;
      return h < 42 ? BIOMA.SELVA_SECA : BIOMA.BOSQUE;
    }
    if (hum > -0.05) return BIOMA.BOSQUE;
    return BIOMA.PLANICIE;
  }

  // Temperatura ambiente en grados C: clima + altitud + hora. La usa la fauna
  // (estres termico del pecari, coste nocturno del colibri).
  temperatura(x, y, z, hora) {
    const { temp } = this.clima(x, z);
    const base = 20 + temp * 16;                         // 4-36 C de media regional
    const altitud = Math.max(0, y - NIVEL_MAR) * 0.32;   // ~-6.5 C/km con bloques de 0.6 m * escala de juego
    const diaria = 7 * Math.sin(((hora - 9) / 24) * Math.PI * 2); // max ~15 h, min ~3 h
    return base - altitud + diaria;
  }

  // -------------------------------------------------------------- acceso
  claveChunk(cx, cz) { return cx + ',' + cz; }
  chunk(cx, cz) { return this.chunks.get(cx + ',' + cz); }

  get(x, y, z) {
    if (y < 0) return B.LECHO;
    if (y >= H) return B.AIRE;
    const c = this.chunks.get((x >> 4) + ',' + (z >> 4));
    if (!c) return B.AIRE;
    return c.datos[(x & 15) + ((z & 15) << 4) + (y << 8)];
  }
  // Para colision: un chunk sin cargar cuenta como solido, asi nadie se cae
  // por el borde del mundo mientras se genera.
  solido(x, y, z) {
    if (y < 0) return true;
    if (y >= H) return false;
    const c = this.chunks.get((x >> 4) + ',' + (z >> 4));
    if (!c) return true;
    return SOLIDO[c.datos[(x & 15) + ((z & 15) << 4) + (y << 8)]] === 1;
  }
  cargado(x, z) { return this.chunks.has((x >> 4) + ',' + (z >> 4)); }

  alturaSuperficie(x, z) {
    const c = this.chunks.get((x >> 4) + ',' + (z >> 4));
    if (!c) return this.alturaTerreno(x, z) + 1;
    return c.alturas[(x & 15) + ((z & 15) << 4)];
  }

  // Cambia un bloque y lo apunta para el guardado.
  set(x, y, z, id, guardar = true) {
    if (y < 0 || y >= H) return false;
    const cx = x >> 4, cz = z >> 4;
    const c = this.chunks.get(cx + ',' + cz);
    if (!c) return false;
    const lx = x & 15, lz = z & 15, i = idx(lx, y, lz);
    const antes = c.datos[i];
    if (antes === id) return false;
    c.datos[i] = id;
    // ⭐ 1.3: si cambia algo junto al agua, el agua decide (procesarAgua)
    if (AGUA[antes] || AGUA[id] || AGUA[this.get(x + 1, y, z)] || AGUA[this.get(x - 1, y, z)] || AGUA[this.get(x, y, z + 1)] || AGUA[this.get(x, y, z - 1)] || AGUA[this.get(x, y + 1, z)])
      this.apuntarVecinosAgua(x, y, z);
    c.sucio = true; c.modificado = true;
    if (y + 1 >= c.alturas[lx + (lz << 4)] || OPACO[id]) c.recalcularAltura(lx, lz);
    if (guardar) {
      const k = cx + ',' + cz;
      (this.mods[k] ||= {})[i] = id;
    }
    // Los vecinos comparten cara: si el bloque esta en el borde, se remallan.
    const marcar = (ax, az) => { const v = this.chunks.get(ax + ',' + az); if (v) v.sucio = true; };
    if (lx === 0) marcar(cx - 1, cz); else if (lx === 15) marcar(cx + 1, cz);
    if (lz === 0) marcar(cx, cz - 1); else if (lz === 15) marcar(cx, cz + 1);
    if (!esFlor(id)) this.nectar.delete(x + ',' + y + ',' + z);
    this.alCambiar && this.alCambiar(x, y, z);
    return true;
  }

  // ----------------------------------------------------------- nectar
  // Recarga saturante (MEDIDO en Echeveria gibbiflora: la flor se llena hasta
  // un maximo). periodoH = horas de juego para llenarse de vacio.
  nectarEn(x, y, z, horaAbs) {
    const id = this.get(x, y, z);
    const d = BLOQUES[id];
    if (!d || !d.nectar) return 0;
    const e = this.nectar.get(x + ',' + y + ',' + z);
    if (!e) return 1;
    const periodoH = 6;
    return Math.min(1, e.n + (horaAbs - e.t) / periodoH);
  }
  beberNectar(x, y, z, horaAbs, cantidad) {
    const n = this.nectarEn(x, y, z, horaAbs);
    const tomado = Math.min(n, cantidad);
    this.nectar.set(x + ',' + y + ',' + z, { n: n - tomado, t: horaAbs });
    return tomado;
  }

  // Una planta comida vuelve a brotar con el tiempo (resiliencia obligatoria
  // del framework: un ecosistema sin amortiguadores colapsa).
  programarRebrote(x, y, z, id, horaAbs, enHoras) { this.rebrotes.push({ x, y, z, id, t: horaAbs + enHoras }); }
  procesarRebrotes(horaAbs) {
    if (!this.rebrotes.length) return;
    this.rebrotes = this.rebrotes.filter(r => {
      if (r.t > horaAbs) return true;
      if (!this.cargado(r.x, r.z)) return true;
      if (this.get(r.x, r.y, r.z) === B.AIRE && SOLIDO[this.get(r.x, r.y - 1, r.z)]) this.set(r.x, r.y, r.z, r.id);
      return false;
    });
  }

  // ======================================================= GENERACION
  generar(cx, cz) {
    const c = new Chunk(cx, cz);
    const d = c.datos;
    const x0 = cx * CX, z0 = cz * CZ;
    const alturas = new Int16Array(AREA);
    const biomas = new Uint8Array(AREA);

    for (let lz = 0; lz < CZ; lz++) for (let lx = 0; lx < CX; lx++) {
      const x = x0 + lx, z = z0 + lz;
      const h = this.alturaTerreno(x, z);
      const bi = this.bioma(x, z, h);
      alturas[lx + (lz << 4)] = h; biomas[lx + (lz << 4)] = bi;
      const prof = 3 + Math.floor(hash2(x, z, this.semilla) * 2);
      let sup, sub;
      switch (bi) {
        case BIOMA.OCEANO: sup = h > NIVEL_MAR - 6 ? B.ARENA : (hash2(x, z, 3) < 0.5 ? B.GRAVA : B.ARCILLA); sub = B.ARENA; break;
        case BIOMA.PLAYA: sup = B.ARENA; sub = B.ARENA; break;
        case BIOMA.DESIERTO: sup = this.r.s2(x / 40, z / 40) > 0.35 ? B.ARENA_ARCILLOSA : B.ARENA; sub = B.ARENA_ARCILLOSA; break;
        case BIOMA.MONTANA: sup = h > 64 ? B.NIEVE : (h > 58 ? B.PIEDRA : B.PASTO); sub = h > 58 ? B.PIEDRA : B.TIERRA; break;
        case BIOMA.PLANICIE: sup = B.PASTO; sub = this.r.s2(x / 60, z / 60) > 0.4 ? B.TIERRA_ARCILLOSA : B.TIERRA; break;
        // ⭐ 1.3 (gen 2)
        case BIOMA.MATORRAL: { const n = this.r.s2(x / 30, z / 30); sup = n > 0.45 ? B.ARENA_ARCILLOSA : (n < -0.5 ? B.TIERRA_ARCILLOSA : B.PASTO); sub = B.TIERRA_ARCILLOSA; break; }
        case BIOMA.SELVA_SECA: sup = B.PASTO; sub = B.TIERRA; break;
        case BIOMA.VOLCAN: sup = h > 60 || this.r.s2(x / 14, z / 14) > 0.2 ? B.BASALTO : B.GRAVA; sub = B.BASALTO; break;
        default: sup = B.PASTO; sub = B.TIERRA;
      }
      // En gen 2 la orilla del rio y del lago es de arena o grava, no de pasto.
      if (this.gen >= 2 && h <= NIVEL_MAR && bi !== BIOMA.OCEANO) { sup = hash2(x, z, 7) < 0.6 ? B.ARENA : B.GRAVA; sub = B.ARENA; }
      for (let y = 0; y <= h; y++) {
        let id;
        if (y === 0) id = B.LECHO;
        else if (y === h) id = sup;
        else if (y > h - prof) id = sub;
        else {
          // Bandas de caliza en la roca (el subsuelo karstico del juego de PC)
          id = (this.r.s3(x / 30, y / 7, z / 30) > 0.45) ? B.CALIZA : B.PIEDRA;
          // gen 2: sin vetas de carbon en cubo (el PC las retiro: los minerales
          // son cristales, ver mineralizar). Bajo los volcanes, basalto.
          if (this.gen >= 2) { if (bi === BIOMA.VOLCAN && y > h - 14) id = B.BASALTO; }
          else if (y < h - 6 && hash3(x, y, z, this.semilla) < 0.008) id = B.CARBON;
        }
        d[lx + (lz << 4) + (y << 8)] = id;
      }
      for (let y = h + 1; y <= NIVEL_MAR; y++) d[lx + (lz << 4) + (y << 8)] = B.AGUA;

      // Cuevas: solo lejos del mar (sin simulacion de flujo, un hueco bajo el
      // agua dejaria agua flotando).
      if (h > NIVEL_MAR + 3) {
        const techo = h - 5;
        for (let y = 4; y < techo; y++) {
          const n = this.rCueva.s3(x / 26, y / 15, z / 26);
          if (n > 0.52) d[lx + (lz << 4) + (y << 8)] = B.AIRE;
        }
        // Boca natural ocasional: el embudo que conecta con la superficie
        if (this.rCueva.s2(x / 18, z / 18) > 0.82 && bi !== BIOMA.VOLCAN) {
          for (let y = h; y > h - 9 && y > 3; y--) d[lx + (lz << 4) + (y << 8)] = B.AIRE;
        }
        // ⭐ gen 2: en el fondo de las cuevas hondas, lagos de lava (como el PC)
        if (this.gen >= 2) for (let y = 4; y <= 6; y++) if (d[lx + (lz << 4) + (y << 8)] === B.AIRE && this.rCueva.s2(x / 40 + 3, z / 40 - 7) > 0.35) d[lx + (lz << 4) + (y << 8)] = B.LAVA;
      }
      // ⭐ gen 2: el crater del volcan, lleno de lava hasta 2 bajo el borde
      if (this.gen >= 2 && bi === BIOMA.VOLCAN) {
        const v = this.volcan(x, z);
        if (v && v.d < 5) { const borde = Math.min(H - 6, this.alturaBase(v.vx, v.vz) + 40); for (let y = h + 1; y <= borde - 2; y++) d[lx + (lz << 4) + (y << 8)] = B.LAVA; }
      }
    }

    if (this.gen >= 2) { this.mineralizar(c, x0, z0, alturas, biomas); this.decorar2(c, x0, z0, alturas, biomas); }
    else this.decorar(c, x0, z0, alturas, biomas);
    this.aplicarMods(c);
    for (let lz = 0; lz < CZ; lz++) for (let lx = 0; lx < CX; lx++) c.recalcularAltura(lx, lz);
    this.chunks.set(cx + ',' + cz, c);
    // Los vecinos ya mallados tienen caras de borde que ahora quedan tapadas.
    for (const [ax, az] of [[cx - 1, cz], [cx + 1, cz], [cx, cz - 1], [cx, cz + 1]]) {
      const v = this.chunks.get(ax + ',' + az); if (v) v.sucio = true;
    }
    return c;
  }

  aplicarMods(c) {
    const m = this.mods[c.cx + ',' + c.cz];
    if (!m) return;
    for (const k in m) c.datos[+k] = m[k];
    c.modificado = true;
  }

  // ---------------------------------------------------------- vegetacion
  decorar(c, x0, z0, alturas, biomas) {
    const pon = (x, y, z, id, soloAire = true) => {
      const lx = x - x0, lz = z - z0;
      if (lx < 0 || lx >= CX || lz < 0 || lz >= CZ || y < 1 || y >= H) return;
      const i = lx + (lz << 4) + (y << 8);
      if (soloAire && c.datos[i] !== B.AIRE && !(BLOQUES[c.datos[i]].forma === 'cruz')) return;
      c.datos[i] = id;
    };
    const s = this.semilla;

    // 1) Plantas de una sola celda (no cruzan chunks)
    for (let lz = 0; lz < CZ; lz++) for (let lx = 0; lx < CX; lx++) {
      const x = x0 + lx, z = z0 + lz, h = alturas[lx + (lz << 4)], bi = biomas[lx + (lz << 4)];
      const suelo = c.datos[lx + (lz << 4) + (h << 8)];
      if (c.datos[lx + (lz << 4) + ((h + 1) << 8)] !== B.AIRE) continue;
      const r = hash2(x, z, s + 11);
      const flores = this.r.s2(x / 22 + 9, z / 22 - 4);        // las flores salen en manchones
      if (bi === BIOMA.DESIERTO && (suelo === B.ARENA || suelo === B.ARENA_ARCILLOSA)) {
        if (r < 0.010) { const n = 1 + Math.floor(hash2(x, z, s + 12) * 3); for (let k = 1; k <= n; k++) pon(x, h + k, z, B.NOPAL); }
        else if (r < 0.016) pon(x, h + 1, z, B.BIZNAGA);
        else if (r < 0.020) pon(x, h + 1, z, B.AGAVE_AZUL);
        else if (r < 0.023) pon(x, h + 1, z, B.MAGUEY);
      } else if (suelo === B.PASTO) {
        if (bi === BIOMA.PLANICIE) {
          // El Altiplano: magueyes pulqueros en colonia, nopaleras, flores.
          const colonia = this.r.s2(x / 35 - 20, z / 35 + 20) > 0.45;
          if (colonia && r < 0.06) pon(x, h + 1, z, B.MAGUEY);
          else if (r < 0.006) { const n = 1 + Math.floor(hash2(x, z, s + 12) * 3); for (let k = 1; k <= n; k++) pon(x, h + k, z, B.NOPAL); }
          else if (flores > 0.55 && r < 0.20) pon(x, h + 1, z, hash2(x, z, s + 13) < 0.6 ? B.CEMPASUCHIL : B.COSMOS);
          else if (r < 0.30) pon(x, h + 1, z, B.PASTO_CORTO);
        } else if (bi === BIOMA.BOSQUE) {
          if (flores > 0.6 && r < 0.12) pon(x, h + 1, z, hash2(x, z, s + 13) < 0.5 ? B.DALIA : B.NOCHEBUENA);
          else if (r < 0.22) pon(x, h + 1, z, B.PASTO_CORTO);
        } else if (bi === BIOMA.MONTANA) {
          if (r < 0.12) pon(x, h + 1, z, B.PASTO_CORTO);
          else if (flores > 0.65 && r < 0.16) pon(x, h + 1, z, B.DALIA);
        }
      }
    }

    // 2) Arboles: una candidata por celda de 7x7 de una rejilla global.
    const R = 4, CELDA = 7;
    const gx0 = Math.floor((x0 - R) / CELDA), gx1 = Math.floor((x0 + CX + R) / CELDA);
    const gz0 = Math.floor((z0 - R) / CELDA), gz1 = Math.floor((z0 + CZ + R) / CELDA);
    for (let gz = gz0; gz <= gz1; gz++) for (let gx = gx0; gx <= gx1; gx++) {
      const tx = gx * CELDA + Math.floor(hash2(gx, gz, s + 21) * (CELDA - 2)) + 1;
      const tz = gz * CELDA + Math.floor(hash2(gx, gz, s + 22) * (CELDA - 2)) + 1;
      const h = this.alturaTerreno(tx, tz);
      const bi = this.bioma(tx, tz, h);
      const p = hash2(gx, gz, s + 23);
      let especie = null;
      if (bi === BIOMA.BOSQUE) {
        const densidad = 0.55 + this.r.s2(tx / 90, tz / 90) * 0.35;
        if (p < densidad) especie = h > 46 ? (hash2(gx, gz, 5) < 0.6 ? 'oyamel' : 'ocote') : h > 38 ? (hash2(gx, gz, 6) < 0.55 ? 'pino' : 'ocote') : (hash2(gx, gz, 7) < 0.7 ? 'encino' : 'pino');
      } else if (bi === BIOMA.PLANICIE) {
        if (p < 0.06) especie = 'encino';
      } else if (bi === BIOMA.MONTANA && h < 62) {
        if (p < 0.35) especie = hash2(gx, gz, 8) < 0.6 ? 'oyamel' : 'pino';
      }
      if (!especie) continue;
      // Arbol solo sobre suelo con raiz (no sobre una boca de cueva)
      if (this.rCueva.s2(tx / 18, tz / 18) > 0.82) continue;
      this.arbol(especie, tx, h + 1, tz, hash2(tx, tz, s + 31), pon);
    }
  }

  // ===========================================================================
  // ⭐ Movil 1.3 — LOS MINERALES COMO EN EL PC (src/Minerales.h)
  // ===========================================================================
  // Cristales en las casillas de AIRE de las cuevas pegadas a la roca, y en la
  // roca al aire de la sierra. Que especie sale depende de la HONDURA (bloques
  // bajo la superficie de esa columna) y del TERRENO (sierra, arido, humedo,
  // cuenca), con los mismos trapecios y factores que abundancia() del PC.
  // Densidad: POR_CARA del PC (0.0018 por cara de roca con abundancia 1) x 3:
  // las cuevas del telefono son mas bajas y cortas (ESTIMADO-MOVIL: ~10-20
  // cristales por chunk con cuevas, lo que medio el PC con su densidad).
  mineralizar(c, x0, z0, alturas, biomas) {
    const d = c.datos, s = this.semilla;
    const roca = id => id === B.PIEDRA || id === B.CALIZA || id === B.BASALTO;
    const pesos = new Float32Array(MINERALES.length);
    for (let lz = 0; lz < CZ; lz++) for (let lx = 0; lx < CX; lx++) {
      const h = alturas[lx + (lz << 4)], bi = biomas[lx + (lz << 4)];
      const t = { sierra: bi === BIOMA.MONTANA || bi === BIOMA.VOLCAN, arido: bi === BIOMA.DESIERTO || bi === BIOMA.MATORRAL,
        humedo: bi === BIOMA.BOSQUE || bi === BIOMA.SELVA_SECA || h <= NIVEL_MAR + 1, cuenca: bi === BIOMA.PLANICIE };
      const x = x0 + lx, z = z0 + lz;
      for (let y = 2; y <= Math.min(H - 2, h + 1); y++) {
        const i = lx + (lz << 4) + (y << 8);
        if (d[i] !== B.AIRE) continue;
        // ¿Toca roca? (suelo, techo o pared dentro del chunk)
        let toca = roca(d[i - 256]) || (y + 1 < H && roca(d[i + 256]));
        if (!toca && lx > 0) toca = roca(d[i - 1]);
        if (!toca && lx < 15) toca = roca(d[i + 1]);
        if (!toca && lz > 0) toca = roca(d[i - 16]);
        if (!toca && lz < 15) toca = roca(d[i + 16]);
        if (!toca) continue;
        const dado = hash3(x, y, z, s + 97);
        if (dado > 0.02) continue;      // puerta barata: casi ninguna casilla pasa
        const hondura = Math.max(0, h - y);
        let total = 0;
        for (let e = 0; e < MINERALES.length; e++) { pesos[e] = abundancia(MINERALES[e].abund, hondura, t); total += pesos[e]; }
        if (total <= 0) continue;
        const sale = Math.min(0.02, total * 0.0018 * 3);   // probabilidad total (cabe bajo la puerta del 2 %)
        if (dado >= sale) continue;
        let r = dado / sale * total, e = 0;
        while (e < MINERALES.length - 1 && r >= pesos[e]) { r -= pesos[e]; e++; }
        d[i] = MINERALES[e].id;
      }
    }
  }

  // ===========================================================================
  // ⭐ Movil 1.3 — VEGETACION Y FLORA MEXICANA DEL PC (gen 2)
  // ===========================================================================
  decorar2(c, x0, z0, alturas, biomas) {
    const pon = (x, y, z, id, soloAire = true) => {
      const lx = x - x0, lz = z - z0;
      if (lx < 0 || lx >= CX || lz < 0 || lz >= CZ || y < 1 || y >= H) return;
      const i = lx + (lz << 4) + (y << 8);
      if (soloAire && c.datos[i] !== B.AIRE && !(BLOQUES[c.datos[i]].forma === 'cruz')) return;
      c.datos[i] = id;
    };
    const s = this.semilla;
    const AG = k => B[k];
    const AG_MATORRAL = ['MAGUEY_ESPADIN', 'AGAVE_POTATORUM', 'AGAVE_KARWINSKII', 'AGAVE_CUISHE', 'AGAVE_MADRECUIXE', 'AGAVE_TOBAZICHE', 'AGAVE_CIRIAL', 'AGAVE_ALBOMARGINATA'].map(AG);
    const AG_DESIERTO = [B.AGAVE_AZUL, B.MAGUEY, B.AGAVE_ABISAII, B.AGAVE_AKTITES];
    const AG_ALTIPLANO = [B.MAGUEY, B.MAGUEY, B.MAGUEY_SALMIANA, B.AGAVE_AMERICANA];
    const AG_SELVA = [B.AGAVE_FOURCROYDES, B.MAGUEY_SISAL];
    const sorteo = (lista, u) => lista[Math.min(lista.length - 1, Math.floor(u * lista.length))];
    const nopal = (x, h, z) => {
      const n = 1 + Math.floor(hash2(x, z, s + 12) * 3);
      for (let k = 1; k <= n; k++) pon(x, h + k, z, B.NOPAL);
      // La tuna sale encima de la penca de arriba (35 %): verde, amarilla o roja.
      const u = hash2(x, z, s + 14);
      if (u < 0.35) pon(x, h + n + 1, z, u < 0.15 ? B.TUNA_VERDE : u < 0.26 ? B.TUNA_ROJA : B.TUNA_AMARILLA);
    };

    // 1) Plantas de una sola celda (no cruzan chunks)
    for (let lz = 0; lz < CZ; lz++) for (let lx = 0; lx < CX; lx++) {
      const x = x0 + lx, z = z0 + lz, h = alturas[lx + (lz << 4)], bi = biomas[lx + (lz << 4)];
      const suelo = c.datos[lx + (lz << 4) + (h << 8)];
      const r = hash2(x, z, s + 11), u = hash2(x, z, s + 13);
      // Bajo el agua: algas en el fondo y coral en el mar templado y somero.
      if (h < NIVEL_MAR) {
        const prof = NIVEL_MAR - h;
        if (bi === BIOMA.OCEANO && prof >= 3 && prof <= 9 && this.clima(x, z).temp > 0.05 && this.r.s2(x / 16, z / 16) > 0.3) { c.datos[lx + (lz << 4) + (h << 8)] = B.CORAL; if (r < 0.3) pon(x, h + 1, z, B.CORAL, false); }
        else if (r < 0.08 && prof >= 2) { const n = 1 + Math.floor(u * Math.min(3, prof - 1)); for (let k = 1; k <= n; k++) { const i = lx + (lz << 4) + ((h + k) << 8); if (c.datos[i] === B.AGUA) c.datos[i] = B.ALGAS; } }
        continue;
      }
      if (c.datos[lx + (lz << 4) + ((h + 1) << 8)] !== B.AIRE) continue;
      const flores = this.r.s2(x / 22 + 9, z / 22 - 4);
      if (bi === BIOMA.DESIERTO && (suelo === B.ARENA || suelo === B.ARENA_ARCILLOSA)) {
        if (r < 0.010) nopal(x, h, z);
        else if (r < 0.016) pon(x, h + 1, z, B.BIZNAGA);
        else if (r < 0.026) pon(x, h + 1, z, sorteo(AG_DESIERTO, u));
      } else if (bi === BIOMA.MATORRAL) {
        // El matorral de Oaxaca y Puebla: los agaves del mezcal, nopal y pasto.
        const colonia = this.r.s2(x / 28 + 40, z / 28 - 40) > 0.35;
        if (colonia && r < 0.05) pon(x, h + 1, z, sorteo(AG_MATORRAL, u));
        else if (r < 0.012) nopal(x, h, z);
        else if (r < 0.016) pon(x, h + 1, z, B.BIZNAGA);
        else if (suelo === B.PASTO && r < 0.22) pon(x, h + 1, z, B.PASTO_CORTO);
        else if (flores > 0.6 && r < 0.26) pon(x, h + 1, z, B.COSMOS);
      } else if (bi === BIOMA.SELVA_SECA && suelo === B.PASTO) {
        if (r < 0.006) pon(x, h + 1, z, sorteo(AG_SELVA, u));
        else if (r < 0.010) nopal(x, h, z);
        else if (r < 0.30) pon(x, h + 1, z, B.PASTO_CORTO);
        else if (flores > 0.62 && r < 0.36) pon(x, h + 1, z, B.NOCHEBUENA);   // la nochebuena silvestre es de la selva seca
      } else if (bi === BIOMA.VOLCAN) {
        if (r < 0.02) pon(x, h + 1, z, B.OBSIDIANA);
        else if (suelo === B.GRAVA && r < 0.06) pon(x, h + 1, z, B.PASTO_CORTO);
      } else if (suelo === B.PASTO) {
        if (bi === BIOMA.PLANICIE) {
          const colonia = this.r.s2(x / 35 - 20, z / 35 + 20) > 0.45;
          if (colonia && r < 0.06) pon(x, h + 1, z, sorteo(AG_ALTIPLANO, u));
          else if (r < 0.006) nopal(x, h, z);
          else if (flores > 0.55 && r < 0.20) pon(x, h + 1, z, u < 0.6 ? B.CEMPASUCHIL : B.COSMOS);
          else if (r < 0.30) pon(x, h + 1, z, B.PASTO_CORTO);
        } else if (bi === BIOMA.BOSQUE) {
          if (flores > 0.6 && r < 0.12) pon(x, h + 1, z, u < 0.5 ? B.DALIA : B.NOCHEBUENA);
          else if (r < 0.22) pon(x, h + 1, z, B.PASTO_CORTO);
        } else if (bi === BIOMA.MONTANA) {
          if (r < 0.12) pon(x, h + 1, z, B.PASTO_CORTO);
          else if (flores > 0.65 && r < 0.16) pon(x, h + 1, z, B.DALIA);
        }
      }
    }

    // 2) Arboles: una candidata por celda de 7x7 de una rejilla global (igual
    // que gen 1, para que un arbol partido entre chunks salga igual en los dos)
    const R = 4, CELDA = 7;
    const A = Object.fromEntries(ARBOLES.map(a => [a.k, a]));
    const gx0 = Math.floor((x0 - R) / CELDA), gx1 = Math.floor((x0 + CX + R) / CELDA);
    const gz0 = Math.floor((z0 - R) / CELDA), gz1 = Math.floor((z0 + CZ + R) / CELDA);
    for (let gz = gz0; gz <= gz1; gz++) for (let gx = gx0; gx <= gx1; gx++) {
      const tx = gx * CELDA + Math.floor(hash2(gx, gz, s + 21) * (CELDA - 2)) + 1;
      const tz = gz * CELDA + Math.floor(hash2(gx, gz, s + 22) * (CELDA - 2)) + 1;
      const h = this.alturaTerreno(tx, tz);
      if (h <= NIVEL_MAR) continue;
      const bi = this.bioma(tx, tz, h);
      const p = hash2(gx, gz, s + 23), q = hash2(gx, gz, s + 24);
      let e = null;       // { copa, tronco, hoja }
      const de = k => ({ copa: A[k].copa, tronco: A[k].tronco, hoja: A[k].hoja });
      if (bi === BIOMA.BOSQUE) {
        const densidad = 0.55 + this.r.s2(tx / 90, tz / 90) * 0.35;
        const { hum } = this.clima(tx, tz);
        if (p < densidad) {
          if (h > 46) e = q < 0.45 ? { copa: 'oyamel', tronco: B.OYAMEL, hoja: B.HOJAS_OYAMEL } : q < 0.8 ? { copa: 'ocote', tronco: B.OCOTE, hoja: B.HOJAS_OCOTE } : de('ALTURAS');
          // Los ocotales (BiomeTypes.h): el blanco sube mas, el chino es de cota media y mas seca
          else if (h > 38) e = q < 0.3 ? { copa: 'pino', tronco: B.PINO, hoja: B.HOJAS_PINO } : q < 0.55 ? { copa: 'ocote', tronco: B.OCOTE, hoja: B.HOJAS_OCOTE } : q < 0.75 ? { ...de('OCOTE_CHINO'), copa: 'ocote' } : (hum > 0.15 ? de('PATULA') : de('PSEUDOSTROBUS'));
          else e = q < 0.6 ? { copa: 'encino', tronco: B.ENCINO, hoja: B.HOJAS_ENCINO } : q < 0.8 ? { copa: 'pino', tronco: B.PINO, hoja: B.HOJAS_PINO } : de('PSEUDOSTROBUS');
        }
      } else if (bi === BIOMA.PLANICIE) {
        if (p < 0.05) e = { copa: 'encino', tronco: B.ENCINO, hoja: B.HOJAS_ENCINO };
        else if (p < 0.08 && h > 36) e = de('PINONERO');     // piñonar del altiplano seco
      } else if (bi === BIOMA.MONTANA && h < 62) {
        if (p < 0.35) e = q < 0.45 ? de('ALTURAS') : q < 0.8 ? { copa: 'oyamel', tronco: B.OYAMEL, hoja: B.HOJAS_OYAMEL } : { copa: 'pino', tronco: B.PINO, hoja: B.HOJAS_PINO };
      } else if (bi === BIOMA.DESIERTO) {
        if (p < 0.05) e = q < 0.6 ? de('MEZQUITE') : de('PARKINSONIA');
      } else if (bi === BIOMA.MATORRAL) {
        if (p < 0.18) e = q < 0.55 ? de('MEZQUITE') : q < 0.8 ? de('PARKINSONIA') : de('GUAYACAN');
      } else if (bi === BIOMA.SELVA_SECA) {
        if (p < 0.6) e = q < 0.3 ? de('GUAYACAN') : q < 0.55 ? de('CAMPECHE') : q < 0.8 ? de('DALBERGIA') : de('PARKINSONIA');
      } else if (bi === BIOMA.VOLCAN) {
        const v = this.volcan(tx, tz);
        if (v && v.d > v.R * 0.55 && p < 0.12) e = de('ALTURAS');
      }
      if (!e) continue;
      if (this.rCueva.s2(tx / 18, tz / 18) > 0.82) continue;
      this.arbol2(e, tx, h + 1, tz, hash2(tx, tz, s + 31), pon);
    }
  }

  // Los arboles de gen 2: las copas de siempre con cualquier especie, y dos
  // nuevas: 'redonda' (guayacan, campeche, granadillo, piñonero: copa baja y
  // redonda) y 'parasol' (mezquite, palo verde: copa ancha y plana sobre un
  // tronco corto que se abre).
  arbol2(e, x, y, z, r, pon) {
    const T = e.tronco, Hh = e.hoja;
    const tronco = (alto) => { for (let k = 0; k < alto; k++) pon(x, y + k, z, T, false); };
    const hoja = (ax, ay, az) => pon(ax, ay, az, Hh, true);
    if (e.copa === 'redonda') {
      const alto = 3 + Math.floor(r * 2); tronco(alto);
      const cy = y + alto, rad = 2;
      for (let dy = -1; dy <= 2; dy++) for (let dx = -rad - 1; dx <= rad + 1; dx++) for (let dz = -rad - 1; dz <= rad + 1; dz++) {
        const dd = dx * dx + dz * dz + (dy - 0.5) * (dy - 0.5) * 2.5;
        if (dd <= rad * rad + 2 && hash3(x + dx, cy + dy, z + dz, 79) > 0.15) hoja(x + dx, cy + dy, z + dz);
      }
    } else if (e.copa === 'parasol') {
      const alto = 2 + Math.floor(r * 2); tronco(alto);
      // dos o tres ramas que se abren en diagonal y una copa plana encima
      const dirs = [[1, 0], [-1, 1], [0, -1]];
      for (const [dx, dz] of dirs) pon(x + dx, y + alto, z + dz, T, false);
      const cy = y + alto + 1, rad = 3;
      for (let dy = 0; dy <= 1; dy++) for (let dx = -rad; dx <= rad; dx++) for (let dz = -rad; dz <= rad; dz++) {
        const dd = dx * dx + dz * dz;
        if (dd <= rad * rad - (dy ? 3 : 0) && hash3(x + dx, cy + dy, z + dz, 81) > 0.22) hoja(x + dx, cy + dy, z + dz);
      }
    } else {
      // las copas de gen 1 ('encino', 'pino', 'oyamel', 'ocote') con la especie pedida
      const ids = { encino: [B.ENCINO, B.HOJAS_ENCINO], pino: [B.PINO, B.HOJAS_PINO], oyamel: [B.OYAMEL, B.HOJAS_OYAMEL], ocote: [B.OCOTE, B.HOJAS_OCOTE] }[e.copa];
      const cambia = id => id === ids[0] ? T : id === ids[1] ? Hh : id;
      this.arbol(e.copa, x, y, z, r, (ax, ay, az, id, s) => pon(ax, ay, az, cambia(id), s));
    }
  }

  // ===========================================================================
  // ⭐ Movil 1.3 — EL AGUA QUE CORRE
  // ===========================================================================
  // Por niveles, como el agua clasica: la fuente (B.AGUA) es 8; una celda de
  // aire junto al agua toma el nivel del vecino mas alto menos 1 (si ese
  // vecino no puede caer), y lo que tiene agua encima cae con nivel 7. Con
  // nivel 0 no hay agua. Al cambiar un bloque (set) se apuntan las celdas que
  // pueden cambiar; procesarAgua() atiende AGUA_POR_PASO por paso, AGUA_HZ
  // pasos por segundo. Lo que no cabe espera al siguiente paso.
  // Coste: ~50 lecturas por celda; ningun barrido del mundo. El agua que corre
  // se guarda como cualquier cambio (mods) y no se seca sola (INFERIDO:
  // jugabilidad; el PC si la seca con su volumen).
  apuntarAgua(x, y, z) {
    if (y < 1 || y >= H) return;
    const k = x + ',' + y + ',' + z;
    if (!this.aguaCola.has(k)) this.aguaCola.set(k, [x, y, z]);
  }
  apuntarVecinosAgua(x, y, z) {
    this.apuntarAgua(x, y, z);
    this.apuntarAgua(x + 1, y, z); this.apuntarAgua(x - 1, y, z);
    this.apuntarAgua(x, y, z + 1); this.apuntarAgua(x, y, z - 1);
    this.apuntarAgua(x, y - 1, z); this.apuntarAgua(x, y + 1, z);
  }
  nivelQueLlega(x, y, z) {
    if (AGUA[this.get(x, y + 1, z)]) return 7;          // cae desde arriba
    let n = 0;
    for (const [dx, dz] of [[1, 0], [-1, 0], [0, 1], [0, -1]]) {
      const v = this.get(x + dx, y, z + dz);
      if (!AGUA[v]) continue;
      // un agua que puede caer no se extiende de lado (salvo la fuente)
      const debajo = this.get(x + dx, y - 1, z + dz);
      if (NIVEL[v] < 8 && !SOLIDO[debajo] && !AGUA[debajo]) continue;
      n = Math.max(n, NIVEL[v] - 1);
    }
    return n;
  }
  procesarAgua() {
    if (!this.aguaCola.size) return 0;
    let hechos = 0;
    for (const [k, p] of this.aguaCola) {
      if (hechos >= AGUA_POR_PASO) break;
      this.aguaCola.delete(k);
      const [x, y, z] = p;
      if (!this.cargado(x, z)) continue;
      const id = this.get(x, y, z);
      hechos++;
      if (id === B.AGUA || id === B.ALGAS || SOLIDO[id] || B.LAVA === id) continue;   // fuentes y bloques: no cambian
      const f = BLOQUES[id].forma;
      if (!(id === B.AIRE || AGUA[id] || f === 'cruz' || f === 'tuna')) continue;
      const n = this.nivelQueLlega(x, y, z);
      const actual = NIVEL[id];
      if (n === actual) continue;
      const nuevo = n <= 0 ? B.AIRE : AGUA_DE_NIVEL[n];
      if (!AGUA[id] && n <= 0) continue;
      this.set(x, y, z, nuevo, true, true);
    }
    return hechos;
  }

  arbol(especie, x, y, z, r, pon) {
    const tronco = (alto, id) => { for (let k = 0; k < alto; k++) pon(x, y + k, z, id, false); };
    const hoja = (ax, ay, az, id) => pon(ax, ay, az, id, true);
    if (especie === 'encino') {
      // Copa ancha y redondeada, tronco corto y grueso.
      const alto = 4 + Math.floor(r * 2); tronco(alto, B.ENCINO);
      const cy = y + alto, rad = 3;
      for (let dy = -2; dy <= 2; dy++) for (let dx = -rad; dx <= rad; dx++) for (let dz = -rad; dz <= rad; dz++) {
        const dd = dx * dx + dz * dz + dy * dy * 2.2;
        if (dd <= rad * rad + 1 && hash3(x + dx, cy + dy, z + dz, 77) > 0.12) hoja(x + dx, cy + dy, z + dz, B.HOJAS_ENCINO);
      }
    } else if (especie === 'pino') {
      const alto = 6 + Math.floor(r * 3); tronco(alto, B.PINO);
      for (let k = 2; k <= alto + 1; k++) {
        const rad = Math.max(0, Math.round((alto + 1 - k) * 0.45));
        for (let dx = -rad; dx <= rad; dx++) for (let dz = -rad; dz <= rad; dz++)
          if (dx * dx + dz * dz <= rad * rad + 0.5) hoja(x + dx, y + k, z + dz, B.HOJAS_PINO);
      }
      hoja(x, y + alto + 1, z, B.HOJAS_PINO);
    } else if (especie === 'oyamel') {
      // Cono estrecho y alto: el abeto de los bosques de la Monarca.
      const alto = 8 + Math.floor(r * 4); tronco(alto, B.OYAMEL);
      for (let k = 2; k <= alto + 1; k++) {
        const rad = Math.round(((alto + 1 - k) / alto) * 2.6 * ((k % 2) ? 1 : 0.75));
        for (let dx = -rad; dx <= rad; dx++) for (let dz = -rad; dz <= rad; dz++)
          if (Math.abs(dx) + Math.abs(dz) <= rad + 0.5) hoja(x + dx, y + k, z + dz, B.HOJAS_OYAMEL);
      }
      hoja(x, y + alto + 1, z, B.HOJAS_OYAMEL); hoja(x, y + alto + 2, z, B.HOJAS_OYAMEL);
    } else if (especie === 'ocote') {
      // Pinus montezumae: fuste limpio la mitad de abajo, ramas en pisos
      // horizontales y aciculas que cuelgan (ver README, "Ocote").
      const alto = 10 + Math.floor(r * 3); tronco(alto, B.OCOTE);
      for (let k = Math.floor(alto / 2); k <= alto; k += 2) {
        const largo = Math.max(1, Math.round(Math.sin(((k - alto / 2) / (alto / 2 + 1)) * Math.PI) * 3));
        const dirs = (k / 2) % 2 ? [[1, 0], [-1, 0], [0, 1], [0, -1]] : [[1, 1], [-1, -1], [1, -1], [-1, 1]];
        for (const [dx, dz] of dirs) for (let l = 1; l <= largo; l++) {
          hoja(x + dx * l, y + k, z + dz * l, B.HOJAS_OCOTE);
          if (l < largo || largo === 1) hoja(x + dx * l, y + k - 1, z + dz * l, B.HOJAS_OCOTE); // mechon colgante
        }
      }
      hoja(x, y + alto, z, B.HOJAS_OCOTE); hoja(x, y + alto + 1, z, B.HOJAS_OCOTE);
    }
  }

  // Busca un punto de aparicion seguro cerca de (x, z): tierra firme y seca.
  puntoSeguro(x, z) {
    for (let r = 0; r < 400; r += 8) {
      for (let k = 0; k < 8; k++) {
        const a = k * Math.PI / 4;
        const px = Math.round(x + Math.cos(a) * r), pz = Math.round(z + Math.sin(a) * r);
        const h = this.alturaTerreno(px, pz);
        // 1.3 (gen 2): nunca dentro del cono de un volcan (lava en el crater)
        const enVolcan = this.gen >= 2 && (this.volcan(px, pz)?.d ?? Infinity) < 30;
        if (h > NIVEL_MAR + 1 && h < 56 && !enVolcan) return { x: px + 0.5, z: pz + 0.5, y: h + 1 };
        if (r === 0) break;
      }
    }
    return { x: x + 0.5, z: z + 0.5, y: this.alturaTerreno(x, z) + 1 };
  }
}

// Minerales.h abundancia(): trapecio de hondura x factores del terreno.
// a = [p, a, b, c, d, cuenca, humedo, sierra, arido]
function trapecio(x, a, b, c, d) { if (x < a || x > d) return 0; if (x < b) return b > a ? (x - a) / (b - a) : 1; if (x > c) return d > c ? (d - x) / (d - c) : 1; return 1; }
export function abundancia(A, hondura, t) {
  let k = 1;
  if (t.cuenca) k *= A[5]; if (t.humedo) k *= A[6]; if (t.sierra) k *= A[7]; if (t.arido) k *= A[8];
  return A[0] * trapecio(hondura, A[1], A[2], A[3], A[4]) * k;
}
