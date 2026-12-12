// =============================================================================
// IA DE FAUNA — nucleo generico (no sabe de ninguna especie)
// =============================================================================
// Implementa la arquitectura de decision de AI simulator/Mamiferos/
// 01_ARQUITECTURA_DEL_SISTEMA.json:
//
//   * Utility AI con RANK categorico + WEIGHT por consideraciones.
//     Cada comportamiento tiene un rank (prioridad) y una lista de
//     consideraciones; cada una pasa una ENTRADA (hambre, amenaza, ritmo...)
//     por una CURVA de respuesta y el producto (con compensacion por numero
//     de factores, IAUS) da el peso.
//   * Gana el rank mas alto que tenga algun comportamiento por encima del
//     umbral; dentro del rank, el de mas peso. El comportamiento actual
//     recibe un bono de inercia para no titubear.
//   * Los comportamientos con "interrumpe" (HUIR) se evaluan cada tick y
//     pueden saltarse el intervalo de decision.
//
// Una especie nueva es un JSON nuevo: este archivo no cambia.
// =============================================================================

const clamp01 = v => v < 0 ? 0 : v > 1 ? 1 : v;

export function curva(c, x) {
  switch (c.tipo) {
    case 'lineal': return clamp01((c.m ?? 1) * x + (c.b ?? 0));
    case 'cuadratica': return clamp01(Math.pow(clamp01(x), c.k ?? 2));
    case 'logistica': return 1 / (1 + Math.exp(-(c.pendiente ?? 10) * (x - (c.centro ?? 0.5))));
    case 'gaussiana': { const d = (x - (c.centro ?? 0.5)) / (c.ancho ?? 0.2); return Math.exp(-0.5 * d * d); }
    case 'umbral': return x >= (c.t ?? 0.5) ? 1 : 0;
    case 'constante': return c.v ?? 1;
    case 'inversa': return clamp01(1 - x);
    default: return clamp01(x);
  }
}

export function puntuar(comp, E) {
  const cs = comp.consideraciones;
  let s = 1;
  for (let i = 0; i < cs.length; i++) {
    s *= clamp01(curva(cs[i].curva, E[cs[i].entrada] ?? 0));
    if (s <= 0) return 0;
  }
  // Compensacion IAUS: multiplicar muchos factores <1 castiga de mas a los
  // comportamientos con mas consideraciones.
  const n = cs.length;
  if (n > 1) { const mod = 1 - 1 / n; s += (1 - s) * mod * s; }
  return s;
}

export class Cerebro {
  constructor(def) {
    this.comps = def.comportamientos;
    this.sel = Object.assign({ umbral_rank: 0.2, inercia: 0.12, intervalo_s: 0.6 }, def.seleccion);
    this.ranks = [...new Set(this.comps.map(c => c.rank))].sort((a, b) => b - a);
    this.interruptores = this.comps.filter(c => c.interrumpe);
  }

  // Devuelve { comp, puntos, tabla } — la tabla es para el panel de observacion.
  elegir(E, actual) {
    const tabla = this.comps.map(c => ({ c, s: puntuar(c, E) + (c === actual ? this.sel.inercia : 0) }));
    for (const r of this.ranks) {
      let mejor = null;
      for (const t of tabla) if (t.c.rank === r && t.s >= this.sel.umbral_rank && (!mejor || t.s > mejor.s)) mejor = t;
      if (mejor) return { comp: mejor.c, puntos: mejor.s, tabla };
    }
    const resto = tabla.reduce((a, b) => (b.s > a.s ? b : a));
    return { comp: resto.c, puntos: resto.s, tabla };
  }

  urgente(E, actual) {
    for (const c of this.interruptores) {
      if (c === actual) continue;
      if (puntuar(c, E) >= 0.6) return c;
    }
    return null;
  }
}

// Memoria espacial con olvido (01_ARQUITECTURA: 5-10 lugares, olvido por no
// revisita). Para el colibri cada flor guarda ademas CUANDO y CADA CUANTO
// (21_COLIBRI_IA extension_3_memoria_TEMPORAL_y_SECUENCIAL).
export class Memoria {
  constructor(cap, olvidoH) { this.cap = cap; this.olvidoH = olvidoH; this.lugares = []; this.vetos = new Map(); }

  // Un lugar al que no se pudo llegar no se vuelve a apuntar en unas horas
  // (si no, el animal lo redescubre y se atasca en bucle).
  vetar(e, hastaH) { this.vetos.set(e.x + ',' + e.y + ',' + e.z, hastaH); this.quitar(e); }

  recordar(tipo, x, y, z, horaAbs, extra = {}) {
    const v = this.vetos.get(x + ',' + y + ',' + z);
    if (v !== undefined) { if (horaAbs < v) return null; this.vetos.delete(x + ',' + y + ',' + z); }
    let e = this.lugares.find(l => l.tipo === tipo && l.x === x && l.y === y && l.z === z);
    if (e) { e.visto = horaAbs; Object.assign(e, extra); return e; }
    e = Object.assign({ tipo, x, y, z, visto: horaAbs, fuerza: 1 }, extra);
    // Ningun tipo puede llenar mas de la mitad de la memoria: junto al mar
    // el agua desplazaria a la comida y a la sombra.
    const mismos = this.lugares.filter(l => l.tipo === tipo);
    const limiteTipo = Math.ceil(this.cap / 2);
    if (mismos.length >= limiteTipo || this.lugares.length >= this.cap) {
      const pool = mismos.length >= limiteTipo ? mismos : this.lugares;
      // Se olvida lo que menos vale (si el lugar tiene valor) y, a igual
      // valor, lo mas viejo. Un sitio nuevo peor que todo lo sabido no entra.
      const val = l => l.valor ?? 0;
      let peor = pool[0];
      for (const l of pool) if (val(l) < val(peor) || (val(l) === val(peor) && l.visto < peor.visto)) peor = l;
      if (pool === mismos && val(e) < val(peor)) return null;
      this.lugares.splice(this.lugares.indexOf(peor), 1);
    }
    this.lugares.push(e);
    return e;
  }

  olvidar(horaAbs) {
    if (!this.olvidoH) return;
    this.lugares = this.lugares.filter(l => horaAbs - l.visto < this.olvidoH);
  }

  quitar(e) { const i = this.lugares.indexOf(e); if (i >= 0) this.lugares.splice(i, 1); }

  de(tipo) { return this.lugares.filter(l => l.tipo === tipo); }

  cercano(tipo, x, z, filtro) {
    let mejor = null, md = Infinity;
    for (const l of this.lugares) {
      if (l.tipo !== tipo || (filtro && !filtro(l))) continue;
      const d = (l.x - x) ** 2 + (l.z - z) ** 2;
      if (d < md) { md = d; mejor = l; }
    }
    return mejor;
  }
}

// Normal truncada (Box-Muller) con un generador dado.
export function normal(rng, media, sd, min = -Infinity, max = Infinity) {
  for (let i = 0; i < 8; i++) {
    const u = 1 - rng(), v = rng();
    const z = Math.sqrt(-2 * Math.log(u)) * Math.cos(2 * Math.PI * v);
    const x = media + z * sd;
    if (x >= min && x <= max) return x;
  }
  return Math.min(max, Math.max(min, media));
}
