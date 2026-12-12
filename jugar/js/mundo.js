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

import { B, SOLIDO, OPACO, BLOQUES, esFlor } from './bloques.js';
import { Ruido, hash2, hash3 } from './ruido.js';

export const CX = 16, CZ = 16, H = 80;
export const NIVEL_MAR = 28;
export const AREA = CX * CZ;
export const idx = (x, y, z) => x + (z << 4) + (y << 8);

export const BIOMA = { OCEANO: 0, PLAYA: 1, PLANICIE: 2, BOSQUE: 3, DESIERTO: 4, MONTANA: 5 };
export const NOMBRE_BIOMA = ['Océano', 'Playa', 'Altiplano', 'Bosque templado', 'Desierto', 'Montaña'];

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
  constructor(semilla, mods = {}) {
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
    if (h < NIVEL_MAR - 1) return BIOMA.OCEANO;
    if (h <= NIVEL_MAR + 1) return BIOMA.PLAYA;
    if (h > 54) return BIOMA.MONTANA;
    const { temp, hum } = this.clima(x, z);
    if (temp > 0.12 && hum < 0.02) return BIOMA.DESIERTO;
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
    if (c.datos[i] === id) return false;
    c.datos[i] = id;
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
        default: sup = B.PASTO; sub = B.TIERRA;
      }
      for (let y = 0; y <= h; y++) {
        let id;
        if (y === 0) id = B.LECHO;
        else if (y === h) id = sup;
        else if (y > h - prof) id = sub;
        else {
          // Bandas de caliza en la roca (el subsuelo karstico del juego de PC)
          id = (this.r.s3(x / 30, y / 7, z / 30) > 0.45) ? B.CALIZA : B.PIEDRA;
          if (y < h - 6 && hash3(x, y, z, this.semilla) < 0.008) id = B.CARBON;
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
        if (this.rCueva.s2(x / 18, z / 18) > 0.82) {
          for (let y = h; y > h - 9 && y > 3; y--) d[lx + (lz << 4) + (y << 8)] = B.AIRE;
        }
      }
    }

    this.decorar(c, x0, z0, alturas, biomas);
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
        if (h > NIVEL_MAR + 1 && h < 56) return { x: px + 0.5, z: pz + 0.5, y: h + 1 };
        if (r === 0) break;
      }
    }
    return { x: x + 0.5, z: z + 0.5, y: this.alturaTerreno(x, z) + 1 };
  }
}
