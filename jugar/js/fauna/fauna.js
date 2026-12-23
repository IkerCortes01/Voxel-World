// =============================================================================
// FAUNA — poblacion, percepcion, necesidades y acciones
// =============================================================================
// El cerebro (ia.js) decide QUE hacer; aqui se decide COMO, contra el mundo de
// voxeles real:
//
//   * Percepcion: cada animal muestrea columnas a su alrededor y recuerda
//     agua, comida, sombra, flores y perchas (memoria con olvido).
//   * Necesidades: suben y bajan con tasas por hora de juego (1 dia = 24 min
//     reales, MINUTOS_POR_DIA del motor nativo), moduladas por actividad,
//     temperatura del bioma y hora.
//   * Acciones: moverse sobre el terreno (o volando), comer bloques reales
//     (el nopal desaparece y rebrota), hozar (el pasto queda en tierra),
//     revolcarse (deja lodo), beber nectar (la flor se vacia y se recarga).
//   * Presupuesto de telefono: maximo de individuos por especie, LOD por
//     distancia (cerca: cada frame; lejos: 2 Hz) y retirada mas alla de 150.
// =============================================================================

import { B, BLOQUES, SOLIDO, OPACO, FORMA, esHoja, esFlor, esTronco } from '../bloques.js';
import { NIVEL_MAR, BIOMA } from '../mundo.js';
import { hash2, mulberry32 } from '../ruido.js';
import { Cerebro, Memoria, normal } from './ia.js';
import { GeometriaFauna } from './cuerpo.js';

const NOMBRE_BIOMA_ID = ['OCEANO', 'PLAYA', 'PLANICIE', 'BOSQUE', 'DESIERTO', 'MONTANA', 'MATORRAL', 'SELVA_SECA', 'VOLCAN'];   // 1.3: +3 biomas
const SEG_POR_HORA = 60;            // 1 hora de juego = 60 s reales
// Defensa del pecari: mismas constantes que src/fauna/PecariEntidad.h
// (PecariAmenaza). DURACION comprimida a escala jugable, como alli.
export const DEF = { DURACION: 10, RADIO_ALARMA: 12, RADIO_CRIA: 8, ALCANCE_EMBESTIDA: 1.6, AUDACIA_ENCARA: 0.78, ALCANCE_GOLPE: 1.9, ENTRE_GOLPES: 1.2 };
const DIST_LOD = 56, DIST_RETIRO = 150;

// =============================================================================
// ⭐ LA VIDA EN EL TELEFONO (Movil 1.2)
// =============================================================================
// PEDIDO: "actualiza la app [...] PC y telefono": llevar al telefono lo que ya
// tiene el PC (src/fauna/Colibri.h, seccion "vida" de 21_COLIBRI_IA.json):
// dormir de noche, morir dejando cadaver y reproducirse, con la poblacion
// acotada.
// Diferencias declaradas con el PC (ESTIMADO-MOVIL, no biologia):
//   * El telefono NO guarda la fauna: los animales existen alrededor del
//     jugador y se retiran a 150 bloques, con sus nidos y cadaveres.
//   * Sin calendario ni estaciones: la temporada de nido no se aplica.
//   * Eje demografico x24 (el PC usa x8): 1 hora de juego = 1 dia biologico,
//     para que un nido (construccion + incubacion + pollos, ~45 dias reales
//     del ave) se complete en ~45 min de juego en una sesion de telefono.
//     Lo dice cada JSON en vida.factor_demografico_movil.
//   * Topes: 12 cadaveres y 3 nidos a la vez en todo el mundo cargado.
// La regla de cada especie vive en su JSON ("vida", "cadaver"): este archivo
// no sabe de ninguna especie.
// =============================================================================
const VIDA_MOVIL = { MAX_CADAVERES: 12, MAX_NIDOS: 3, RADIO_PAREJA: 15, RADIO_EVENTO: 48 };
// Pose de un cadaver: patas quietas, cabeza caida, alas plegadas, cresta lisa.
const POSE_CADAVER = { fasePaso: 0, ampPaso: 0, cabeza: 0.35, cresta: 0, echado: 0, alas: 0.12, cola: 0 };

let siguienteId = 1;

export class Fauna {
  constructor(mundo, especies) {
    this.mundo = mundo;
    this.esp = {};
    for (const e of especies) {
      e.cerebro = new Cerebro(e);
      e.dietaPorBloque = {};
      for (const d of e.dieta || []) e.dietaPorBloque[B[d.bloque]] = d;
      this.esp[e.id] = e;
    }
    this.agentes = [];
    this.manadas = [];
    this.regiones = new Set();       // regiones ya decididas: "esp:rx,rz"
    this.geo = new GeometriaFauna();
    this.tPoblar = 0;
    this.rng = mulberry32(mundo.semilla ^ 0xA11CE);
    this.eventos = [];               // para el HUD: "Un pecari comio nopal"
    // ⭐ Movil 1.2: cadaveres y nidos (ver VIDA_MOVIL)
    this.cadaveres = [];
    this.nidos = [];
    this.estad = { nidos: 0, puestas: 0, volantones: 0, fracasos: {}, muertes: {} };
    // Grupos de aparicion: las especies de un grupo (los colibries) se
    // reparten las mismas regiones y un tope comun, como la rejilla de
    // Colibri.h (una celda, una especie sorteada por abundancia y bioma).
    this.grupos = {};
    for (const e of especies) if (e.aparicion.grupo) (this.grupos[e.aparicion.grupo] ||= []).push(e);
    this.cuenta = {};                // individuos vivos por especie y por grupo (se recalcula cada tick)
  }

  // Tope de poblacion que aplica a una especie (el de su grupo si lo tiene).
  topeDe(e) {
    const g = e.aparicion.grupo;
    if (!g) return { clave: e.id, tope: e.aparicion.max_global_movil };
    const base = this.grupos[g].find(x => x.aparicion.tope_grupo_movil != null) || e;
    return { clave: 'grupo:' + g, tope: base.aparicion.tope_grupo_movil ?? e.aparicion.max_global_movil };
  }

  contar() {
    const c = {};
    for (const a of this.agentes) {
      if (a.muerto) continue;
      c[a.esp.id] = (c[a.esp.id] || 0) + 1;
      if (a.esp.aparicion.grupo) { const k = 'grupo:' + a.esp.aparicion.grupo; c[k] = (c[k] || 0) + 1; }
    }
    this.cuenta = c;
    return c;
  }

  // ¿Cabe uno mas de esta especie (y de su grupo)?
  cabe(e, n = 1) {
    const c = this.cuenta, t = this.topeDe(e);
    return (c[e.id] || 0) + n <= e.aparicion.max_global_movil && (c[t.clave] || 0) + n <= t.tope;
  }

  static async cargar(mundo, urls) {
    const defs = await Promise.all(urls.map(u => fetch(u).then(r => { if (!r.ok) throw new Error('No se pudo leer ' + u); return r.json(); })));
    return new Fauna(mundo, defs);
  }

  // ============================================================ POBLACION
  poblar(jx, jz, horaAbs) {
    const m = this.mundo;
    // Retirar lo que quedo muy lejos (la region vuelve a poder poblarse)
    for (const a of this.agentes) {
      if (Math.hypot(a.x - jx, a.z - jz) > DIST_RETIRO) a.retirar = true;
    }
    for (const man of this.manadas) {
      if (man.miembros.every(a => a.retirar || a.muerto)) { man.fin = true; this.regiones.delete(man.region); }
    }
    for (const a of this.agentes) if (a.retirar && !a.manada) this.regiones.delete(a.region);
    this.agentes = this.agentes.filter(a => !a.retirar && !a.muerto);
    this.manadas = this.manadas.filter(mn => !mn.fin);

    // Pobladores: cada especie suelta, y cada grupo como uno solo (Movil 1.2).
    // La "sal" del ruido es la de siempre (largo del id) para que el pecari de
    // collar y el colibri de pico ancho aparezcan donde aparecian en 1.1.
    const pobladores = [];
    for (const e of Object.values(this.esp)) if (!e.aparicion.grupo) pobladores.push({ id: e.id, lista: [e], ap: e.aparicion, sal: e.aparicion.sal ?? e.id.length });
    for (const g in this.grupos) {
      const l = this.grupos[g], base = l.find(x => x.aparicion.tope_grupo_movil != null) || l[0];
      pobladores.push({ id: g, lista: l, ap: base.aparicion, sal: base.aparicion.sal ?? base.id.length, grupo: true });
    }
    this.contar();
    for (const Pb of pobladores) {
      const ap = Pb.ap, R = ap.region_bloques;
      if (!Pb.lista.some(e => this.cabe(e))) continue;
      const rx0 = Math.floor((jx - 110) / R), rx1 = Math.floor((jx + 110) / R);
      const rz0 = Math.floor((jz - 110) / R), rz1 = Math.floor((jz + 110) / R);
      for (let rz = rz0; rz <= rz1; rz++) for (let rx = rx0; rx <= rx1; rx++) {
        const clave = Pb.id + ':' + rx + ',' + rz;
        if (this.regiones.has(clave)) continue;
        // Punto candidato dentro de la region, determinista por semilla.
        const px = Math.floor((rx + 0.15 + hash2(rx, rz, m.semilla + Pb.sal * 101) * 0.7) * R);
        const pz = Math.floor((rz + 0.15 + hash2(rz, rx, m.semilla + Pb.sal * 103) * 0.7) * R);
        const d = Math.hypot(px - jx, pz - jz);
        if (d < 18 || d > 105) continue;                 // ni encima del jugador ni fuera del mundo cargado
        if (!m.cargado(px, pz)) continue;
        this.regiones.add(clave);
        const h = m.alturaTerreno(px, pz);
        const bi = NOMBRE_BIOMA_ID[m.bioma(px, pz, h)];
        let e = Pb.lista[0], w = ap.biomas[bi] ?? 0;
        if (Pb.grupo) {
          // Una region, una especie: prob = la del grupo x el mejor bioma de
          // sus especies; la especie se sortea por abundancia x bioma
          // (Colibri.h sortearEspecie; abundancias en cada JSON).
          const pesos = Pb.lista.map(x => (x.aparicion.biomas[bi] ?? 0) * (x.aparicion.abundancia ?? 1) * (this.cabe(x) ? 1 : 0));
          const total = pesos.reduce((s, v) => s + v, 0);
          w = Math.max(...Pb.lista.map(x => x.aparicion.biomas[bi] ?? 0));
          if (total <= 0) continue;
          let r = hash2(rx * 11 + 5, rz * 17 + 3, m.semilla + Pb.sal * 7) * total;
          for (let i = 0; i < pesos.length; i++) { r -= pesos[i]; if (r <= 0 && pesos[i] > 0) { e = Pb.lista[i]; break; } }
        }
        const prob = (ap.prob_manada_por_region ?? ap.prob_por_region ?? 0.5) * w;
        if (hash2(rx * 7 + 3, rz * 13 + 1, m.semilla + 99 + Pb.sal) >= prob) continue;
        if (!this.cabe(e)) continue;
        if (e.locomocion === 'terrestre') this.crearManada(e, px, pz, clave, horaAbs, bi);
        else this.crearAves(e, px, pz, clave, horaAbs);
        this.contar();
        if (!Pb.lista.some(x => this.cabe(x))) break;
      }
    }
  }

  crearManada(e, px, pz, region, horaAbs, bioma) {
    const rng = this.rng, m = this.mundo;
    // Habitat: el pecari solo ocupa ambitos con agua o con suculentas
    // (de ellas saca la mayor parte del agua en zonas aridas, MEDIDO).
    // El ambito queda anclado al aguaje: la manada "sabe" donde esta.
    let suculenta = null, fuente = null, vistos = 0;
    for (let i = 0; i < 260 && !fuente; i++) {
      const x = Math.floor(px + (rng() - 0.5) * 128), z = Math.floor(pz + (rng() - 0.5) * 128);
      if (!m.cargado(x, z)) continue;
      vistos++;
      const id = m.get(x, m.alturaSuperficie(x, z), z);
      if (id === B.AGUA) fuente = { x: x + 0.5, z: z + 0.5 };
      else if (!suculenta && (id === B.NOPAL || id === B.BIZNAGA)) suculenta = { x: x + 0.5, z: z + 0.5 };
    }
    if (!fuente && !suculenta) { if (vistos < 100) this.regiones.delete(region); return; }
    // sin aguaje, el ancla es el nopalera: su agua es la del ambito
    if (!fuente) fuente = suculenta;
    const rango = bioma === 'DESIERTO' ? (e.manada.tamano_desierto || e.manada.tamano) : e.manada.tamano;
    let n = rango[0] + Math.floor(rng() * (rango[1] - rango[0] + 1));
    // Movil 1.2: la manada no pasa del tope de su especie (la de labios
    // blancos es grande y su tope es pequeno). Si no cabe ni la minima, no
    // aparece (MANADA COMPLETA o nada); la region queda decidida hasta que el
    // jugador se aleje (asi no se repite la busqueda de habitat cada 2 s).
    const t = this.topeDe(e);
    n = Math.min(n, t.tope - (this.cuenta[t.clave] || 0), e.aparicion.max_global_movil - (this.cuenta[e.id] || 0));
    if (n < rango[0]) return;
    const man = { id: siguienteId++, miembros: [], casa: { x: px, z: pz }, fuente, region, cx: px, cz: pz, alarma: 0 };
    for (let i = 0; i < n; i++) {
      const x = px + (rng() - 0.5) * 6, z = pz + (rng() - 0.5) * 6;
      // Referencia: el terreno, no la superficie (que bajo un arbol es la copa).
      const s = this.suelo(Math.floor(x), Math.floor(z), this.mundo.alturaTerreno(Math.floor(x), Math.floor(z)) + 1);
      if (s == null || this.mundo.get(Math.floor(x), s, Math.floor(z)) === B.AGUA || esHoja(this.mundo.get(Math.floor(x), s - 1, Math.floor(z)))) continue;
      const a = this.nuevoAgente(e, x, s, z, horaAbs);
      // Estructura de edades: algunas crias y juveniles (escala visual).
      const r = rng();
      a.etapa = r < 0.15 ? 'cria' : r < 0.35 ? 'juvenil' : 'adulto';
      a.escala = a.etapa === 'cria' ? 0.55 : a.etapa === 'juvenil' ? 0.8 : 1;
      a.manada = man; a.region = region;
      man.miembros.push(a);
    }
    if (man.miembros.length) this.manadas.push(man);
    else this.regiones.delete(region);
  }

  crearAves(e, px, pz, region, horaAbs) {
    const m = this.mundo, rng = this.rng;
    // Solo donde hay nectar: busca flores cerca del punto.
    let flores = 0;
    const [n0, n1] = e.aparicion.individuos;
    for (let i = 0; i < 160 && flores < n1; i++) {
      const x = px + Math.floor((rng() - 0.5) * 48), z = pz + Math.floor((rng() - 0.5) * 48);
      if (!m.cargado(x, z)) continue;
      const h = m.alturaSuperficie(x, z);
      if (esFlor(m.get(x, h, z))) flores++;
    }
    if (e.aparicion.requiere_flores && flores === 0) return;
    // Movil 1.2: ahora que mueren de hambre, no aparecen mas aves de las que
    // el parche de flores sostiene: como mucho una por flor hallada en el
    // muestreo (~7 % de las columnas). Antes 3 aves podian nacer junto a una
    // sola flor y morir la primera tarde (visto en ?sim, playa). ESTIMADO-MOVIL.
    const n = Math.min(n0 + Math.floor(rng() * (n1 - n0 + 1)), Math.max(1, flores));
    for (let i = 0; i < n; i++) {
      if (!this.cabe(e)) break;
      const x = px + (rng() - 0.5) * 8, z = pz + (rng() - 0.5) * 8;
      const y = m.alturaSuperficie(Math.floor(x), Math.floor(z)) + 2 + rng() * 2;
      const a = this.nuevoAgente(e, x, y, z, horaAbs);
      a.region = region;
      this.contar();
    }
  }

  nuevoAgente(e, x, y, z, horaAbs) {
    const rng = this.rng, I = e.individuo;
    const a = {
      id: siguienteId++, esp: e, x, y, z, yaw: rng() * Math.PI * 2, vel: 0, vx: 0, vy: 0, vz: 0,
      comp: null, accion: {}, tDecision: rng() * 0.5, tPercep: rng() * 1.5, lodAcum: 0,
      anim: { fasePaso: 0, ampPaso: 0, cabeza: 0, cresta: 0, echado: 0, alas: 0.15, cola: 0 },
      confianza: 0, alarma: 0, lodo: 0, tono: (rng() - 0.5) * 2, escala: 1, etapa: 'adulto',
      tabla: [], E: {}, hambreLetal: 0,
    };
    a.sexo = rng() < (I.sexo?.prob_macho ?? 0.5) ? 'macho' : 'hembra';
    if (e.locomocion === 'terrestre') {
      a.masa = normal(rng, I.masa_kg.media, I.masa_kg.sd, I.masa_kg.min, I.masa_kg.max);
      a.audacia = normal(rng, I.audacia.media, I.audacia.sd, 0, 1);
      a.eficiencia = I.eficiencia_digestiva.timido + (I.eficiencia_digestiva.audaz - I.eficiencia_digestiva.timido) * a.audacia;
      const N = e.necesidades, ini = r => r[0] + rng() * (r[1] - r[0]);
      a.nec = { hambre: ini(N.hambre.inicial), sed: ini(N.sed.inicial), fatiga: ini(N.fatiga.inicial), contacto_social: 0, estres: 0 };
      a.mem = new Memoria(e.memoria.capacidad, e.memoria.olvido_h);
    } else {
      a.masa = normal(rng, I.masa_g.media, I.masa_g.sd, I.masa_g.min, I.masa_g.max) * (a.sexo === 'macho' ? 1 + I.masa_g.bonus_macho : 1);
      a.agresividad = normal(rng, I.agresividad.media, I.agresividad.sd, 0, 1);
      a.eficiencia = I.eficiencia_metabolica.min + rng() * (I.eficiencia_metabolica.max - I.eficiencia_metabolica.min);
      const En = e.energia, ini = r => r[0] + rng() * (r[1] - r[0]);
      a.nec = { azucar: ini(En.azucar_inicial), grasa: ini(En.grasa_inicial), proteina: ini(En.proteina_inicial), fatiga: 0 };
      a.regimen = 'REPOSO_PERCHADO';
      a.torporTipo = 'NORMOTERMIA'; a.salidaTorpor = 0;
      a.mem = new Memoria(8, 30);
      a.flores = [];   // memoria temporal de flores (trapline)
      a.nocheStats = { NORMOTERMIA: 0, TORPOR_SUPERFICIAL: 0, TORPOR_PROFUNDO: 0 };
      a.posada = false;
      // Movil 1.2: tamano por sexo (garganta rubi: la hembra es mayor, x1.04 DERIVADO)
      a.escala = e.cuerpo.escala_sexo?.[a.sexo] ?? 1;
      a.ahuecado = 1;
      a.nido = null;
    }
    a.nacido = horaAbs;
    this.agentes.push(a);
    return a;
  }

  // ============================================================ UTILIDADES
  // Primer suelo solido bajando desde yRef: devuelve la y donde se apoya.
  suelo(x, z, yRef) {
    const m = this.mundo;
    if (!m.cargado(x, z)) return null;
    let y = Math.min(79, Math.floor(yRef + 1.2));
    for (let k = 0; k < 10 && y > 0; k++, y--) if (m.solido(x, y - 1, z) && !m.solido(x, y, z)) return y;
    return null;
  }

  // ============================================================ TICK
  actualizar(dt, ctx) {
    const { horaAbs, jugador } = ctx;
    // centro = alrededor de donde se puebla y se aplica el LOD (el jugador,
    // salvo en la simulacion de prueba, que aparta la amenaza sin mover el centro)
    const centro = ctx.centro || jugador.pos;
    this.horaAbs = horaAbs;
    this.tPoblar -= dt;
    if (this.tPoblar <= 0) { this.tPoblar = 2; this.poblar(centro[0], centro[2], horaAbs); }
    for (const man of this.manadas) {
      let sx = 0, sz = 0, n = 0;
      for (const a of man.miembros) if (!a.muerto) { sx += a.x; sz += a.z; n++; }
      if (n) { man.cx = sx / n; man.cz = sz / n; }
      man.alarma = Math.max(0, man.alarma - dt * 0.25);
    }
    for (const a of this.agentes) {
      const d = Math.hypot(a.x - centro[0], a.z - centro[2]);
      a.distJugador = d;
      if (d > DIST_LOD) {                         // LOD: 2 Hz
        a.lodAcum += dt;
        if (a.lodAcum < 0.5) continue;
        this.tickAgente(a, Math.min(a.lodAcum, 1), ctx, true);
        a.lodAcum = 0;
      } else this.tickAgente(a, dt, ctx, false);
    }
    this.agentes = this.agentes.filter(a => !a.muerto);
    // ⭐ Movil 1.2: nidos y cadaveres (listas cortas: <= 3 y <= 12)
    this.contar();
    this.vidaNidos(dt, ctx);
    if (this.cadaveres.length) this.cadaveres = this.cadaveres.filter(c => c.hasta > horaAbs && Math.hypot(c.x - centro[0], c.z - centro[2]) <= DIST_RETIRO);
  }

  // ============================================================ NIDOS (Movil 1.2)
  // Ciclo de 21_COLIBRI_IA "vida.reproduccion", simplificado para el
  // telefono: la hembra sola construye -> pone -> incuba -> ceba -> volantones.
  //   * Etapas por TIEMPO (dias biologicos / factor_demografico_movil); la
  //     construccion solo avanza con la hembra en el nido.
  //   * "frio": sube con la hembra fuera y baja con ella encima. Con las tasas
  //     del JSON ella pasa ~60 % del tiempo en el nido (MEDIDO: 21_COLIBRI_IA).
  //     Si llega a 1, los huevos o pollos se enfrian: fracaso.
  //   * Fallo diario constante (depredacion) calibrado para que el exito por
  //     intento sea el medido (0.26, Nunez-Rosas et al. 2021).
  //   * Madre en torpor profundo con < 10 C, o madre muerta / retirada: fracasa.
  vidaNidos(dt, ctx) {
    if (!this.nidos.length) return;
    const h = dt / SEG_POR_HORA;
    for (const n of this.nidos) {
      const ma = n.madre, V = n.esp.vida, D = 24 / V.factor_demografico_movil;   // horas de juego por dia del ave
      if (!ma || ma.muerto || ma.retirar) { this.finNido(n, ma && ma.retirar ? null : 'abandono'); continue; }
      n.madreEn = ma.posada && Math.hypot(ma.x - (n.x + 0.5), ma.z - (n.z + 0.5)) < 0.3 && Math.abs(ma.y - (n.y + 0.05)) < 0.3;
      const R = V.incubacion_ritmo;
      n.frio = Math.min(1, Math.max(0, n.frio + (n.madreEn ? -h / R.calentar_h : h / R.enfriar_h)));
      if (n.etapa === 'construccion') {
        if (n.madreEn) n.t += h;
        if (n.t >= V.construccion_dias * D) {
          n.etapa = 'huevos'; n.t = 0; n.huevos = V.huevos; this.estad.puestas++;
          this.eventoCerca(ma, `Una hembra de ${n.esp.nombre.toLowerCase()} puso ${V.huevos} huevos en su nido`);
        }
        continue;
      }
      n.t += h;
      // para comprobar la meta medida (~60 % de las horas de dia en el nido)
      const hd = ctx.horaAbs % 24;
      if (hd > 7 && hd < 18) { this.estad.hDiaNido = (this.estad.hDiaNido || 0) + h; if (n.madreEn) this.estad.hDiaEnNido = (this.estad.hDiaEnNido || 0) + h; }
      if (n.frio >= 1) { this.finNido(n, 'se enfrió sin la madre'); continue; }
      if (n.madreEn && ma.regimen === 'TORPOR_PROFUNDO' && (ma.temp ?? 20) < V.frio_nido_C) { this.finNido(n, 'la madre se quedó fría en torpor'); continue; }
      // supervivencia por hora de juego: exito^(1 / horas de exposicion)
      const expoH = (V.incubacion_dias + (V.pollo_dias[0] + V.pollo_dias[1]) / 2) * D;
      if (this.rng() < 1 - Math.pow(Math.pow(V.exito_por_intento, 1 / expoH), h)) { this.finNido(n, 'depredación'); continue; }
      if (n.etapa === 'huevos' && n.t >= V.incubacion_dias * D) {
        n.etapa = 'pollos'; n.t = 0; n.pollos = n.huevos;
        n.duracion = (V.pollo_dias[0] + this.rng() * (V.pollo_dias[1] - V.pollo_dias[0])) * D;
        this.eventoCerca(ma, `Nacieron ${n.pollos} pollos de ${n.esp.nombre.toLowerCase()}`);
      } else if (n.etapa === 'pollos' && n.t >= n.duracion) {
        // Volantones: salen como juveniles si caben en el tope del telefono;
        // los que no caben se dispersan fuera de la zona (no se crean).
        let salen = 0;
        for (let i = 0; i < n.pollos; i++) {
          if (!this.cabe(n.esp)) break;
          const j = this.nuevoAgente(n.esp, n.x + 0.5 + (this.rng() - 0.5) * 0.6, n.y + 0.4, n.z + 0.5 + (this.rng() - 0.5) * 0.6, ctx.horaAbs);
          j.etapa = 'juvenil'; j.escala *= V.escala_juvenil; j.madre = ma; j.region = ma.region;
          j.nec.grasa = 0.6; j.nec.azucar = 0.7;
          this.contar(); salen++;
        }
        this.estad.volantones += salen;
        this.eventoCerca(ma, salen ? `${salen === 1 ? 'Un pollo' : salen + ' pollos'} de ${n.esp.nombre.toLowerCase()} dejaron el nido` : `Los pollos de ${n.esp.nombre.toLowerCase()} volaron lejos`);
        this.finNido(n, null, true);
      }
    }
    this.nidos = this.nidos.filter(n => !n.fin);
  }

  finNido(n, causa, exito = false) {
    n.fin = true;
    const ma = n.madre;
    if (ma) { ma.nido = null; ma.ultimoNido = this.horaAbs; }
    if (causa) {
      this.estad.fracasos[causa] = (this.estad.fracasos[causa] || 0) + 1;
      if (ma && !ma.muerto) this.eventoCerca(ma, `Fracasó un nido de ${n.esp.nombre.toLowerCase()} (${causa})`);
    }
  }

  eventoCerca(a, texto) { if ((a.distJugador ?? 0) < VIDA_MOVIL.RADIO_EVENTO) this.eventos.push(texto); }

  tickAgente(a, dt, ctx, lejos) {
    const e = a.esp;
    const E = this.sentir(a, ctx);
    a.E = E;
    this.necesidades(a, dt, ctx, E, lejos);
    if (a.muerto) return;

    a.tPercep -= dt;
    if (a.tPercep <= 0) { a.tPercep = 1.2 + this.rng() * 0.8; this.percibir(a, ctx.horaAbs); }

    // DEFENDER (rank 10, 11_PECARI_IA): encara al agresor durante unos
    // segundos; manda sobre todo lo demas. Lo decide golpear().
    if (a.defensa) {
      a.defensa.t -= dt;
      if (a.defensa.t <= 0) { a.defensa = null; a.alarma = 0.6; }
      else {
        const j = ctx.jugador.pos, d = Math.hypot(j[0] - a.x, j[2] - a.z);
        a.comp = { id: 'DEFENDER', accion: 'defender' }; a.tabla = [];
        a.yaw = Math.atan2(-(j[0] - a.x), -(j[2] - a.z));
        if (d > DEF.ALCANCE_EMBESTIDA) { a.actividad = 'correr'; caminarA.call(this, a, j[0], j[2], a.esp.velocidades_bloques_s.trote, dt, true); }
        else { a.vel = 0; a.actividad = 'descansar'; }   // ya lo tiene encima: se planta
        a.anim.cresta = 1;
        this.animar(a, dt, ctx);
        return;
      }
    }

    // Decision: cada intervalo, o ya si un interruptor (HUIR) se dispara.
    a.tDecision -= dt;
    const urg = e.cerebro.urgente(E, a.comp);
    if (!a.comp || urg || a.tDecision <= 0 || a.accion.fin) {
      const r = e.cerebro.elegir(E, a.accion.fin ? null : a.comp);
      a.tabla = r.tabla;
      const nueva = urg || r.comp;
      if (nueva !== a.comp || a.accion.fin) { a.comp = nueva; a.accion = { t: 0 }; }
      a.tDecision = e.cerebro.sel.intervalo_s;
    }
    a.accion.t += dt;
    // Un colibri en torpor no puede hacer nada hasta recalentarse: la salida
    // tiene latencia (5 min superficial, 20-30 min profundo, MEDIDO).
    if (e.locomocion === 'vuelo' && a.regimen.startsWith('TORPOR') && a.comp.accion !== 'torpor') {
      if (a.salidaTorpor <= 0) a.salidaTorpor = e.regimenes_metabolicos.latencia_salida_h[a.regimen] ?? 0.1;
      this.animar(a, dt, ctx);
      return;
    }
    const fn = (e.locomocion === 'vuelo' ? ACCIONES_VUELO : ACCIONES_TIERRA)[a.comp.accion];
    if (fn) fn.call(this, a, dt, ctx, E);
    this.animar(a, dt, ctx);
  }

  // ============================================================ SENTIDOS
  sentir(a, ctx) {
    const e = a.esp, m = this.mundo, S = e.sentidos;
    const hora = ctx.horaAbs % 24;
    const J = ctx.jugador;
    // Amenaza: el jugador es el depredador. Agacharse lo hace menos visible.
    let det = S.deteccion_bloques;
    det *= J.agachado ? S.factor_agachado : J.corriendo ? S.factor_corriendo : J.quieto ? S.factor_quieto : 1;
    if (a.audacia != null) det *= 1.3 - 0.6 * a.audacia;
    det *= 1 - Math.min(0.85, a.confianza);
    const dj = Math.hypot(a.x - J.pos[0], a.y - J.pos[1], a.z - J.pos[2]);
    let amenaza = Math.max(0, 1 - dj / Math.max(0.5, det));
    amenaza = Math.pow(amenaza, 0.7);
    if (a.manada) amenaza = Math.max(amenaza, a.manada.alarma);
    amenaza = Math.max(amenaza, a.alarma);
    a.fuenteAmenaza = [J.pos[0], J.pos[2]];
    if (a.acosadoPor) { amenaza = Math.max(amenaza, 0.8); a.fuenteAmenaza = [a.acosadoPor.x, a.acosadoPor.z]; a.acosadoPor = null; }

    const T = m.temperatura(a.x, a.y, a.z, hora) - (a.enSombra ? 5 : 0);
    a.temp = T;
    const tc = e.temperatura_confort_C;
    const estresT = T > tc.max ? Math.min(1, (T - tc.max) / 8) : T < tc.min ? Math.min(1, (tc.min - T) / 10) : 0;

    const E = { amenaza, siempre: 1, estres_termico: estresT };
    if (e.locomocion === 'terrestre') {
      const r = e.ritmo;
      let dh = Math.abs(hora - r.centro_h); if (dh > 12) dh = 24 - dh;
      E.ritmo = r.minimo + (1 - r.minimo) * Math.exp(-0.5 * (dh / r.ancho_h) ** 2);
      E.hambre = a.nec.hambre; E.sed = a.nec.sed; E.fatiga = a.nec.fatiga;
      E.contacto_social = a.nec.contacto_social;
      E.seguridad = Math.max(0, 1 - amenaza * 0.9 - a.nec.estres * 0.2);
      if (a.manada) {
        const dm = Math.hypot(a.x - a.manada.cx, a.z - a.manada.cz);
        a.distManada = dm;
        E.dist_manada = Math.min(1, dm / (e.manada.radio_ambito_bloques * 0.25));
        const dc = Math.hypot(a.x - a.manada.casa.x, a.z - a.manada.casa.z);
        E.borde_ambito = Math.min(1, (dc / e.manada.radio_ambito_bloques) ** 2);
      } else { E.dist_manada = 0; E.borde_ambito = 0; }
    } else {
      const noche = (hora < 6 || hora >= 19.5) ? 1 : 0;
      E.noche = noche; E.dia = 1 - noche;
      E.atardecer = hora >= 16 && hora < 19.5 ? 1 : 0;
      E.hambre_azucar = 1 - a.nec.azucar;
      E.falta_grasa = 1 - a.nec.grasa;
      E.hambre_proteina = 1 - a.nec.proteina;
      E.saciedad = a.nec.azucar;
      E.agresividad = a.agresividad;
      E.macho = a.sexo === 'macho' ? 1 : 0;
      E.energia_para_pelear = a.nec.azucar * 0.7 + a.nec.grasa * 0.3;
      E.puede_volar = a.regimen === 'TORPOR_PROFUNDO' ? 0 : a.regimen === 'TORPOR_SUPERFICIAL' ? 0.3 : 1;
      E.torpor_indicado = this.adipostato(a, hora, T);
      E.mejor_flor = this.mejorFlor(a, ctx.horaAbs)?.u01 ?? 0;
      // Territorio por flores: otro colibri cerca = intruso; hembra cerca = cortejo.
      // Movil 1.2: el intruso puede ser de OTRA especie de colibri (24_: "persigue
      // a intrusos de su especie y de otras"); el macho no persigue a una
      // hembra con nido ni a una hembra de su especie (21_ "tolerancia").
      let intruso = 0, hembra = 0, macho = 0;
      for (const o of this.agentes) {
        if (o === a || o.esp.locomocion !== 'vuelo' || o.muerto) continue;
        const d = Math.hypot(o.x - a.x, o.y - a.y, o.z - a.z);
        const tolerada = o.nido || (o.esp === e && a.sexo === 'macho' && o.sexo === 'hembra') || o.madre === a || a.madre === o;
        if (d < S.radio_territorio_bloques && a.flores.length && !tolerada) { intruso = 1; a.intruso = o; }
        if (o.esp === e && d < VIDA_MOVIL.RADIO_PAREJA && o.etapa === 'adulto') { if (o.sexo === 'hembra') hembra = 1; else macho = 1; }
      }
      if (!intruso) a.intruso = null;
      E.intruso = intruso; E.hembra_cerca = a.sexo === 'macho' ? hembra : 0;
      // ⭐ Reproduccion (Movil 1.2): solo especies que anidan en Mexico
      // (vida.anida), hembra adulta, con un macho de su especie cerca, sin nido
      // y con hueco en el tope del telefono para sus huevos. La proteina pesa:
      // la hembra la necesita para poner (21_ "caza").
      E.ganas_de_anidar = 0; E.nido_desatendido = 0;
      const V = e.vida;
      if (V?.anida && a.sexo === 'hembra') {
        if (a.nido) {
          // mientras esta encima quiere quedarse hasta templarlo del todo
          // (histeresis: sin ella se iria a la mitad y no llegaria al 60 %)
          E.nido_desatendido = a.nido.madreEn && a.nido.frio > 0.02 ? 1 : a.nido.frio;
        } else if (a.etapa === 'adulto' && macho && ctx.horaAbs - (a.ultimoNido ?? -1e9) >= V.descanso_entre_nidos_h
          && this.nidos.length < VIDA_MOVIL.MAX_NIDOS && this.cabe(e, V.huevos + 1)) {
          E.ganas_de_anidar = a.nec.proteina;
        }
      }
    }
    return E;
  }

  // Regla de ADIPOSTATO (21_COLIBRI_IA MODELO_DE_TORPOR):
  //   coste = tasa_reposo * horas_de_noche_restantes * factor_frio(T)
  //   deficit = coste - grasa ; <=0 normotermia ; < umbral superficial ; >= umbral profundo
  adipostato(a, hora, T) {
    const e = a.esp;
    const noche = hora < 6 || hora >= 19.5;
    if (!noche) { a.torporTipo = 'NORMOTERMIA'; a.desperto = false; return 0; }
    const restantes = hora >= 19.5 ? (24 - hora) + 6 : 6 - hora;
    const ff = e.torpor.factor_frio;
    const frio = Math.min(ff.max, Math.max(1, 1 + (ff.t_ref_C - T) * ff.por_grado));
    // El umbral se escala con la masa (MEDIDO: el torpor profundo cae con la masa)
    const umbral = e.torpor.umbral_profundo * (a.masa / 3.3);
    const deficit = e.energia.tasa_reposo_h * restantes * frio - a.nec.grasa;
    a.deficit = deficit;
    if (deficit <= 0) { a.torporTipo = 'NORMOTERMIA'; return 0; }
    // Hembra criando (huevos o pollos): solo entra en torpor con las reservas
    // muy bajas; la taza la abriga (21_ "hembra_criando", INFERIDO eLife 2021).
    if (a.nido && a.nido.etapa !== 'construccion' && a.regimen !== 'TORPOR_PROFUNDO' && a.nec.grasa >= (e.vida?.reserva_torpor_criando ?? 0)) { a.torporTipo = 'NORMOTERMIA'; return 0; }
    // Histeresis: del torpor profundo no se "sube" al superficial; se sale
    // por recalentamiento cuando ya no hay deficit (con su latencia).
    if (a.regimen === 'TORPOR_PROFUNDO') { a.torporTipo = 'TORPOR_PROFUNDO'; return 1; }
    // El recalentamiento de madrugada es un compromiso: el ave ya despierta
    // no vuelve a entrar salvo emergencia (deficit grande -> profundo).
    if (a.desperto) {
      if (deficit < umbral * 3) { a.torporTipo = 'NORMOTERMIA'; return 0; }
      a.torporTipo = 'TORPOR_PROFUNDO'; return 1;
    }
    if (deficit < umbral) { a.torporTipo = 'TORPOR_SUPERFICIAL'; return 0.7; }
    a.torporTipo = 'TORPOR_PROFUNDO'; return 1;
  }

  // ============================================================ NECESIDADES
  necesidades(a, dt, ctx, E, lejos = false) {
    const e = a.esp, h = dt / SEG_POR_HORA, n = a.nec;
    if (e.locomocion === 'terrestre') {
      const N = e.necesidades;
      const act = a.actividad || 'caminar';
      const kleiber = Math.pow(a.masa / e.individuo.kleiber_masa_ref_kg, 0.75);
      const digest = 0.6 / a.eficiencia;
      const frio = a.temp < N.hambre.frio_bajo_C ? N.hambre.frio_extra : 1;
      n.hambre += N.hambre.tasa_h * N.hambre.mod_actividad[act] * kleiber * digest * frio * h;
      const fT = Math.min(1, Math.max(0, (a.temp - N.sed.t_invierno_C) / (N.sed.t_verano_C - N.sed.t_invierno_C)));
      const tasaSed = N.sed.tasa_h_invierno + (N.sed.tasa_h_verano - N.sed.tasa_h_invierno) * fT;
      n.sed += tasaSed * (act === 'correr' ? 1.6 : 1) * h;
      if (act === 'descansar') n.fatiga *= Math.exp(-N.fatiga.recuperacion_h * h);
      else n.fatiga += N.fatiga.tasa_h * N.hambre.mod_actividad[act] * h;
      if (a.manada && a.distManada > N.contacto_social.radio_bloques) n.contacto_social += N.contacto_social.tasa_h * h;
      else n.contacto_social -= N.contacto_social.baja_h * h;
      n.estres += E.amenaza * 3 * h + (E.dist_manada > 0.6 ? 0.4 * h : 0);
      n.estres -= n.estres * N.estres.baja_h * h;
      for (const k in n) n[k] = Math.min(1, Math.max(0, n[k]));
      // Mortalidad por inanicion o sed sostenidas (12 h de juego al limite)
      if (n.hambre >= 1 || n.sed >= 1) { a.hambreLetal += h; if (a.hambreLetal > 12) this.morir(a, n.sed >= 1 ? 'sed' : 'hambre'); }
      else a.hambreLetal = Math.max(0, a.hambreLetal - h);
      a.alarma = Math.max(0, a.alarma - dt * 0.3);
    } else {
      const En = e.energia, R = e.regimenes_metabolicos;
      // Salida de torpor con latencia y pulso de recalentamiento
      if (a.salidaTorpor > 0) { a.salidaTorpor -= h; if (a.salidaTorpor <= 0) { a.regimen = 'REPOSO_PERCHADO'; a.desperto = true; n.grasa = Math.max(0, n.grasa - e.torpor.pulso_recalentamiento); } }
      // La taza abriga a la hembra que esta en su nido (AISLAMIENTO_NIDO de Colibri.h)
      const abrigo = a.nido && a.nido.madreEn ? (e.vida?.aislamiento_nido ?? 1) : 1;
      const coste = En.tasa_reposo_h * (R[a.regimen] ?? 1) * a.eficiencia * abrigo * h;
      // Cambio de combustible (MEDIDO: del azucar recien ingerido a lipidos
      // endogenos en 20-30 min de ayuno). Comiendo quema azucar; en ayuno,
      // grasa, y el azucar circulante se oxida y baja solo.
      a.tAyuno = (a.tAyuno ?? 1) + h;
      if (a.tAyuno < 0.4 || n.grasa <= 0) {
        if (n.azucar >= coste) n.azucar -= coste; else { n.grasa = Math.max(0, n.grasa - (coste - n.azucar)); n.azucar = 0; }
      } else {
        if (n.grasa >= coste) n.grasa -= coste; else { n.azucar = Math.max(0, n.azucar - (coste - n.grasa)); n.grasa = 0; }
      }
      // Excedente de azucar a grasa con perdida
      if (n.azucar > 1) { n.grasa += (n.azucar - 1) * En.eficiencia_grasa; n.azucar = 1; }
      n.proteina -= En.proteina_tasa_h * h;
      n.fatiga = a.posada ? n.fatiga * Math.exp(-2 * h) : Math.min(1, n.fatiga + 0.2 * h);
      n.grasa = Math.min(1, n.grasa);
      for (const k in n) n[k] = Math.max(0, n[k]);
      if (E.noche) a.nocheStats[a.regimen.startsWith('TORPOR') ? a.regimen : 'NORMOTERMIA'] += h;
      if (n.grasa <= 0 && n.azucar <= 0) { this.morir(a, (a.temp ?? 20) < 8 && E.noche ? 'frío' : 'sin reservas'); return; }
      const V = e.vida;
      if (V) {
        const D = 24 / V.factor_demografico_movil;   // horas de juego por dia del ave
        // El juvenil se independiza (10-14 dias del ave) y crece a adulto
        if (a.etapa === 'juvenil' && ctx.horaAbs - a.nacido >= V.dependencia_dias * D) {
          a.etapa = 'adulto'; a.escala = e.cuerpo.escala_sexo?.[a.sexo] ?? 1; a.madre = null;
        }
        // Mortalidad de FONDO, solo lejos de la vista (como Colibri.h): riesgo
        // diario -ln(s)/365 con la supervivencia anual medida; un dia del ave
        // dura D horas de juego.
        if (lejos && V.supervivencia_anual) {
          const s = V.supervivencia_anual[a.sexo];
          if (s && this.rng() < -Math.log(s) / 365 / D * h) this.morir(a, 'causas naturales');
        }
      }
    }
  }

  morir(a, causa) {
    a.muerto = true;
    if (a.manada) a.manada.miembros = a.manada.miembros.filter(o => o !== a);
    // la muerte de fondo ocurre lejos de la vista: no se avisa
    if (causa !== 'causas naturales') this.eventos.push(`Murió un ${a.esp.nombre.toLowerCase()} (${causa})`);
    this.estad.muertes[causa] = (this.estad.muertes[causa] || 0) + 1;
    (this.registroMuertes ||= []).push({ esp: a.esp.id, causa, hora: this.horaAbs, comp: a.comp?.id, reg: a.regimen, nec: JSON.parse(JSON.stringify(a.nec)), mem: a.mem.lugares.map(l => l.tipo), flores: a.flores?.length, pos: [Math.round(a.x), Math.round(a.y), Math.round(a.z)] });
    this.dejarCadaver(a);
  }

  // ⭐ Movil 1.2 — CADAVER: el cuerpo queda tumbado de lado un tiempo
  // (exponencial de media cadaver.media_h, recortada a [min_h, max_h]; para el
  // colibri 1 dia de juego, 21_COLIBRI_IA "vida.cadaver"). Tope en telefono:
  // VIDA_MOVIL.MAX_CADAVERES (se va el mas viejo).
  dejarCadaver(a) {
    const C = a.esp.cadaver;
    if (!C) return;
    const dur = Math.min(C.max_h, Math.max(C.min_h, -Math.log(1 - this.rng() * 0.999) * C.media_h));
    const cu = a.esp.cuerpo, p0 = cu.partes[0].caja_m;
    const esc = (a.escala ?? 1) * (cu.escala_visual ?? 1) / (cu.metros_por_bloque ?? 0.6);
    let y = a.y;
    const s = this.suelo(Math.floor(a.x), Math.floor(a.z), a.y);
    if (s != null) y = s;
    // de lado: el tronco gira 90 grados y su semiancho pasa a ser la altura
    y += (p0[3] - p0[1]) * esc;
    if (this.cadaveres.length >= VIDA_MOVIL.MAX_CADAVERES) this.cadaveres.shift();
    this.cadaveres.push({
      esp: a.esp, x: a.x, y, z: a.z, yaw: a.yaw, escala: a.escala ?? 1, roll: Math.PI / 2,
      colores: this.colores(a), hasta: this.horaAbs + dur, desde: this.horaAbs,
    });
  }

  // ============================================================ PERCEPCION
  percibir(a, horaAbs) {
    const m = this.mundo, e = a.esp, rng = this.rng;
    const radio = e.locomocion === 'vuelo' ? e.sentidos.radio_flores_bloques : 14;
    a.mem.olvidar(horaAbs);
    for (let i = 0; i < 18; i++) {
      const ang = rng() * Math.PI * 2, r = 1 + Math.sqrt(rng()) * radio;
      const x = Math.floor(a.x + Math.cos(ang) * r), z = Math.floor(a.z + Math.sin(ang) * r);
      if (!m.cargado(x, z)) continue;
      const h = m.alturaSuperficie(x, z);
      let id = m.get(x, h, z);
      const debajo = m.get(x, h - 1, z);
      if (id === B.AGUA) {
        let y = h; while (m.get(x, y + 1, z) === B.AGUA) y++;
        if (e.locomocion === 'vuelo') { a.mem.recordar('agua', x, y, z, horaAbs); continue; }
        // Un terrestre no recuerda el agua, sino la ORILLA desde la que se
        // puede beber: tierra seca junto al agua, a su nivel.
        for (const [ox, oz] of [[1, 0], [-1, 0], [0, 1], [0, -1]]) {
          const lx = x + ox, lz = z + oz;
          if (!m.cargado(lx, lz) || m.get(lx, y, lz) === B.AGUA) continue;
          const s = this.suelo(lx, lz, y + 1);
          if (s != null && s >= y && s <= y + 1 && m.get(lx, s, lz) !== B.AGUA) {
            a.mem.recordar('agua', lx, s, lz, horaAbs, { wx: x, wy: y, wz: z });
            break;
          }
        }
        continue;
      }
      if (e.locomocion === 'terrestre') {
        // comida: plantas sobre el suelo (nopal apilado: la penca de arriba)
        if (id === B.NOPAL) { let y = h; while (m.get(x, y + 1, z) === B.NOPAL) y++; a.mem.recordar('comida', x, y, z, horaAbs, { bloque: B.NOPAL, valor: valorComida(e, B.NOPAL) }); }
        else if (e.dietaPorBloque[id]) a.mem.recordar('comida', x, h, z, horaAbs, { bloque: id, valor: valorComida(e, id) });
        else if (debajo === B.PASTO && rng() < 0.25) a.mem.recordar('comida', x, h - 1, z, horaAbs, { bloque: B.PASTO, valor: valorComida(e, B.PASTO) });
        // sombra: la columna tiene copa de arbol encima del suelo
        if (esHoja(debajo) || esTronco(debajo)) {   // 1.3: las 14 maderas
          const s = this.suelo(x, z, h - 2);
          if (s != null && s < h - 1) a.mem.recordar('sombra', x, s, z, horaAbs);
        }
      } else {
        if (esFlor(id)) this.recordarFlor(a, x, h, z, id, horaAbs);
        if (esHoja(debajo)) a.mem.recordar('percha', x, h, z, horaAbs);
        else if (FORMA[id] === 'maguey') a.mem.recordar('percha', x, h + 1, z, horaAbs);   // 1.3: los 16 agaves
      }
    }
  }

  recordarFlor(a, x, y, z, id, horaAbs) {
    let f = a.flores.find(f => f.x === x && f.y === y && f.z === z);
    if (f) return f;
    const M = a.esp.memoria_flores;
    f = { x, y, z, id, calidad: BLOQUES[id].nectar, ultima: horaAbs - M.periodo_inicial_h, periodo: M.periodo_inicial_h, rend: 1, visitas: 0 };
    if (a.flores.length >= M.capacidad) {
      // se olvida la peor flor (menos rendimiento * calidad)
      let peor = 0;
      for (let i = 1; i < a.flores.length; i++) if (a.flores[i].rend * a.flores[i].calidad < a.flores[peor].rend * a.flores[peor].calidad) peor = i;
      a.flores.splice(peor, 1);
    }
    a.flores.push(f);
    a.flores.forEach((fl, i) => fl.indice = i);
    return f;
  }

  // U(flor) = recarga_estimada * calidad / (1 + coste_vuelo * distancia)
  mejorFlor(a, horaAbs) {
    const M = a.esp.memoria_flores;
    let mejor = null;
    for (const f of a.flores) {
      if (!esFlor(this.mundo.get(f.x, f.y, f.z))) continue;
      const recarga = Math.min(1, (horaAbs - f.ultima) / f.periodo);
      const d = Math.hypot(f.x + 0.5 - a.x, f.y + 0.7 - a.y, f.z + 0.5 - a.z);
      const u = recarga * f.calidad / (1 + M.coste_vuelo_por_bloque * d);
      if (!mejor || u > mejor.u) mejor = { f, u };
    }
    if (mejor) mejor.u01 = Math.min(1, mejor.u * 1.4);
    return mejor;
  }

  // ============================================================ ANIMACION
  animar(a, dt, ctx) {
    const an = a.anim, e = a.esp;
    const k = Math.min(1, dt * 6);
    if (e.locomocion === 'terrestre') {
      const v = a.vel;
      an.fasePaso += v * dt * (a.etapa === 'cria' ? 9 : 6.5);
      an.ampPaso += ((v > 0.05 ? Math.min(0.75, 0.25 + v * 0.09) : 0) - an.ampPaso) * k;
      const comiendo = a.accion.comiendo ? 0.75 + Math.sin(ctx.t * 9 + a.id) * 0.12 : 0;
      an.cabeza += (comiendo - an.cabeza) * k;
      an.cresta += ((a.comp && (a.comp.accion === 'huir' || a.comp.accion === 'defender') ? 1 : a.nec.estres * 0.6) - an.cresta) * k;
      an.echado += ((a.accion.echado ? 1 : 0) - an.echado) * Math.min(1, dt * 2);
    } else {
      const volando = !a.posada;
      an.alas = volando ? Math.sin(ctx.t * 55 + a.id) * 1.15 : 0.12;
      an.cola = a.accion.flotando ? Math.sin(ctx.t * 7) * 0.3 : 0;
      // Movil 1.2 — dormido en torpor: esponjado (x1.12) y con el pico hacia
      // arriba (23_COLIBRI_ANATOMIA, postura TORPOR: cabeceo 30, cabeza 35).
      const torpor = !volando && a.regimen && a.regimen.startsWith('TORPOR');
      a.ahuecado = (a.ahuecado ?? 1) + ((torpor ? 1.12 : 1) - (a.ahuecado ?? 1)) * Math.min(1, dt * 1.5);
      a.pitchCuerpo = a.accion.flotando ? -0.55 : volando ? -0.1 : torpor ? -0.52 : 0;   // 30 grados (MEDIDO, 23_)
    }
  }

  // ============================================================ RENDER / UI
  geometria(ojo, distMax) {
    const g = this.geo; g.reset();
    for (const a of this.agentes) {
      if (a.muerto) continue;
      const d = Math.hypot(a.x - ojo[0], a.z - ojo[2]);
      if (d > distMax) continue;
      g.agente(a.esp, a, a.anim, this.colores(a));
    }
    // ⭐ Movil 1.2 — cadaveres (tumbados de lado) y nidos (taza + huevos o
    // pollos). Mismo draw call que los vivos; solo los cercanos (60 bloques:
    // a mas distancia un nido mide menos de un pixel).
    for (const c of this.cadaveres) {
      if (Math.hypot(c.x - ojo[0], c.z - ojo[2]) > distMax) continue;
      g.agente(c.esp, c, POSE_CADAVER, c.colores);
    }
    for (const n of this.nidos) {
      if (Math.hypot(n.x - ojo[0], n.z - ojo[2]) > Math.min(distMax, 60)) continue;
      const V = n.esp.vida, k = (n.esp.cuerpo.escala_visual ?? 1) / (n.esp.cuerpo.metros_por_bloque ?? 0.6);
      const r = V.nido_m.diametro / 2 * k, alto = V.nido_m.alto * k;
      const cx = n.x + 0.5, cz = n.z + 0.5, y0 = n.y;
      // taza: fondo y cuatro paredes (se ve el hueco con los huevos dentro)
      const col = V.nido_m.color, pared = r * 0.28;
      const prog = n.etapa === 'construccion' ? Math.min(1, 0.35 + n.t / (V.construccion_dias * 24 / V.factor_demografico_movil)) : 1;
      g.caja(cx, y0 + pared * 0.5, cz, r, pared * 0.5, r, col);
      const ha = alto * prog / 2;
      g.caja(cx + r - pared / 2, y0 + ha, cz, pared / 2, ha, r, col);
      g.caja(cx - r + pared / 2, y0 + ha, cz, pared / 2, ha, r, col);
      g.caja(cx, y0 + ha, cz + r - pared / 2, r - pared, ha, pared / 2, col);
      g.caja(cx, y0 + ha, cz - r + pared / 2, r - pared, ha, pared / 2, col);
      const he = V.huevo_m;
      if (n.etapa === 'huevos') {
        for (let i = 0; i < n.huevos; i++) g.caja(cx + (i - (n.huevos - 1) / 2) * he[1] * k * 1.1, y0 + pared + he[1] / 2 * k, cz, he[1] / 2 * k, he[1] / 2 * k, he[0] / 2 * k, [0.95, 0.94, 0.90]);
      } else if (n.etapa === 'pollos') {
        // los pollos crecen y asoman por encima del borde
        const c = Math.min(1, n.t / (n.duracion || 1)), lado = (0.006 + 0.012 * c) * k;
        for (let i = 0; i < n.pollos; i++) g.caja(cx + (i - (n.pollos - 1) / 2) * lado * 2.1, y0 + pared + lado, cz, lado, lado, lado * 1.2, c > 0.6 ? n.esp.cuerpo.plumaje.hembra.dorso : [0.25, 0.23, 0.22]);
      }
    }
    return g.resultado();
  }

  colores(a) {
    const C = a.esp.cuerpo;
    if (C.pelaje) {
      const P = C.pelaje, t = 1 + a.tono * P.variacion_tono;
      const mezcla = (c) => c.map((v, i) => (v * t) * (1 - a.lodo) + P.lodo[i] * a.lodo);
      return { pelaje: mezcla(P.base), pelaje_oscuro: mezcla(P.oscuro) };
    }
    return C.plumaje[a.sexo];
  }

  // Agente bajo la mira (rayo contra su caja).
  apuntado(o, d, max) {
    let mejor = null, mt = max;
    for (const a of this.agentes) {
      if (a.muerto) continue;
      const hb = a.esp.cuerpo.hitbox_bloques, s = (a.esp.cuerpo.escala_visual ?? 1) * (a.escala ?? 1);
      const r = Math.max(hb.ancho, hb.largo) * 0.5 * s, alto = hb.alto * s;
      const y0 = a.esp.locomocion === 'vuelo' ? a.y - alto / 2 : a.y;
      const t = rayoCaja(o, d, a.x - r, y0, a.z - r, a.x + r, y0 + alto, a.z + r);
      if (t != null && t < mt) { mt = t; mejor = a; }
    }
    return mejor ? { agente: mejor, t: mt } : null;
  }

  // El jugador le da de comer (con un bloque de su dieta en la mano).
  // El jugador golpea a un animal. Pecari (como recibirDano en
  // src/fauna/PecariMundo.h): un adulto DEFIENDE si hay una cria de su manada
  // a 8 bloques, si esta acorralado (una salida o ninguna) o si es muy audaz
  // (>= 0.78); si no, huye. Los companeros a 12 bloques lo ven: los adultos
  // acuden si el defiende (EXTRAPOLADO: el mobbing coordinado no esta
  // documentado en esta especie; si la defensa en torno a las crias), las
  // crias siempre huyen. El colibri solo huye.
  golpear(a, desdeX, desdeZ) {
    const esCria = a.etapa === 'cria' || a.etapa === 'juvenil';
    a.confianza = 0;
    if (a.esp.locomocion !== 'terrestre') {
      // Movil 1.2: un colibri en torpor no puede escapar (21_ "en_torpor: no
      // responde al jugador") y un golpe lo mata, dejando cadaver (21_
      // "jugador: un golpe"). Despierto, huye (ESTIMADO-MOVIL: en el
      // telefono un toque para romper bloques no debe matar aves al vuelo).
      if (a.regimen && a.regimen.startsWith('TORPOR')) { this.morir(a, 'golpe'); return false; }
      a.alarma = 1; return false;
    }
    const cria = !!a.manada && a.manada.miembros.some(o => o !== a && (o.etapa === 'cria' || o.etapa === 'juvenil') && Math.hypot(o.x - a.x, o.z - a.z) <= DEF.RADIO_CRIA);
    // Movil 1.2 — defensa en GRUPO (pecari de labios blancos, 15_TAYASSU:
    // "en grupo vocaliza fuerte y ahuyenta a depredadores grandes", MEDIDO
    // en la ficha): si hay bastantes adultos de su manada cerca, encara.
    const Dg = a.esp.defensa;
    let enGrupo = false;
    if (Dg?.en_grupo && a.manada) {
      let n = 0;
      for (const o of a.manada.miembros) if (o !== a && o.etapa === 'adulto' && Math.hypot(o.x - a.x, o.z - a.z) <= DEF.RADIO_ALARMA) n++;
      enGrupo = n >= Dg.adultos_minimos;
    }
    const defiende = !esCria && (cria || this.acorralado(a) || a.audacia >= DEF.AUDACIA_ENCARA || enGrupo);
    if (defiende) a.defensa = { t: DEF.DURACION }; else a.alarma = 1;
    if (a.manada) {
      a.manada.alarma = 1;
      for (const o of a.manada.miembros) {
        if (o === a || o.defensa || Math.hypot(o.x - a.x, o.z - a.z) > DEF.RADIO_ALARMA) continue;
        const oCria = o.etapa === 'cria' || o.etapa === 'juvenil';
        if (defiende && !oCria) o.defensa = { t: DEF.DURACION };
        else o.alarma = 1;
      }
    }
    return defiende;
  }

  // Acorralado: salida libre en una o ninguna de las cuatro direcciones a
  // 2.5 bloques (estaAcorralado del juego de PC).
  acorralado(a) {
    const y = Math.floor(a.y + 0.3);
    let salidas = 0;
    for (const [dx, dz] of [[1, 0], [-1, 0], [0, 1], [0, -1]])
      if (!this.mundo.solido(Math.floor(a.x + dx * 2.5), y, Math.floor(a.z + dz * 2.5))) salidas++;
    return salidas <= 1;
  }

  // Quien embiste al jugador ahora: un pecari defendiendo a su alcance.
  embestida(pos) {
    for (const a of this.agentes)
      if (a.defensa && Math.hypot(a.x - pos[0], a.z - pos[2]) <= DEF.ALCANCE_GOLPE && Math.abs(a.y - pos[1]) <= 2) return a;
    return null;
  }

  alimentar(a, idBloque) {
    const d = a.esp.dietaPorBloque?.[idBloque];
    const ok = a.esp.interaccion_jugador?.alimentar_con?.some(n => B[n] === idBloque);
    if (!d || !ok) return false;
    a.nec.hambre = Math.max(0, a.nec.hambre + (d.hambre || 0));
    a.nec.sed = Math.max(0, a.nec.sed + (d.sed || 0));
    a.confianza = Math.min(1, a.confianza + a.esp.interaccion_jugador.confianza_por_bocado);
    a.alarma = 0; if (a.manada) a.manada.alarma = 0;
    a.accion = { t: 0, comiendo: true, fin: false }; a.tDecision = 3;
    return true;
  }

  resumen() {
    const r = {};
    for (const a of this.agentes) r[a.esp.id] = (r[a.esp.id] || 0) + 1;
    return r;
  }
}

function rayoCaja(o, d, x0, y0, z0, x1, y1, z1) {
  let tmin = 0, tmax = Infinity;
  const lo = [x0, y0, z0], hi = [x1, y1, z1];
  for (let i = 0; i < 3; i++) {
    if (Math.abs(d[i]) < 1e-9) { if (o[i] < lo[i] || o[i] > hi[i]) return null; continue; }
    let t1 = (lo[i] - o[i]) / d[i], t2 = (hi[i] - o[i]) / d[i];
    if (t1 > t2) { const t = t1; t1 = t2; t2 = t; }
    tmin = Math.max(tmin, t1); tmax = Math.min(tmax, t2);
    if (tmin > tmax) return null;
  }
  return tmin;
}

// =============================================================================
// ACCIONES TERRESTRES
// =============================================================================

// Camina hacia (tx, tz). Devuelve la distancia que falta, o -1 si no puede.
function caminarA(a, tx, tz, vel, dt, permisivo = false) {
  const m = this.mundo;
  const dx = tx - a.x, dz = tz - a.z, dist = Math.hypot(dx, dz);
  if (dist < 0.15) { a.vel = 0; return dist; }
  // Deteccion por PROGRESO: si en 8 s no se acerco medio bloque al objetivo,
  // no puede llegar (pared, acantilado, rodeo imposible) y se rinde.
  const clave = Math.round(tx) + ',' + Math.round(tz);
  const pr = a.progreso || (a.progreso = { clave: null, d: Infinity, t: 0 });
  if (pr.clave !== clave) { pr.clave = clave; pr.d = dist; pr.t = 0; }
  else if (dist < pr.d - 0.5) { pr.d = dist; pr.t = 0; }
  else { pr.t += dt; if (pr.t > 8) { pr.t = 0; pr.d = Infinity; a.vel = 0; return -1; } }
  // girar hacia el objetivo (o hacia el desvio si esta bloqueado)
  let deseado = Math.atan2(-dx, -dz);
  if (a.desvio > 0) { deseado += a.desvioAng; a.desvio -= dt; }
  let dy = deseado - a.yaw; while (dy > Math.PI) dy -= 2 * Math.PI; while (dy < -Math.PI) dy += 2 * Math.PI;
  a.yaw += Math.max(-4 * dt, Math.min(4 * dt, dy));
  // separacion de la manada (boids)
  let sx = 0, sz = 0;
  if (a.manada) {
    const ds = a.esp.manada.distancia_separacion;
    for (const o of a.manada.miembros) {
      if (o === a) continue;
      const ox = a.x - o.x, oz = a.z - o.z, dd = Math.hypot(ox, oz);
      if (dd > 0.01 && dd < ds) { sx += ox / dd * (ds - dd); sz += oz / dd * (ds - dd); }
    }
  }
  const v = Math.min(vel, dist / Math.max(dt, 1e-3));
  const fx = -Math.sin(a.yaw), fz = -Math.cos(a.yaw);
  const sep = a.esp.manada?.peso_separacion ?? 0;
  const nx = a.x + (fx * v + sx * sep) * dt, nz = a.z + (fz * v + sz * sep) * dt;
  const bx = Math.floor(nx + fx * 0.45), bz = Math.floor(nz + fz * 0.45);
  const s = this.suelo(bx, bz, a.y);
  const obst = s == null ? null : m.get(bx, s - 1, bz);
  const agua = s != null && m.get(bx, s, bz) === B.AGUA;
  const bloqueado = s == null || s - a.y > 1.05 || (a.y - s > (permisivo ? 5 : 3)) || obst === B.NOPAL || obst === B.BIZNAGA || (agua && !permisivo);
  if (bloqueado) {
    a.bloqueos = (a.bloqueos || 0) + dt;
    a.desvio = 0.9; a.desvioAng = (this.rng() < 0.5 ? 1 : -1) * (0.8 + this.rng() * 0.9);
    a.vel = 0;
    if (a.bloqueos > 3) { a.bloqueos = 0; return -1; }
    return dist;
  }
  a.bloqueos = Math.max(0, (a.bloqueos || 0) - dt * 0.5);
  a.x = nx; a.z = nz; a.vel = v;
  const sAqui = this.suelo(Math.floor(a.x), Math.floor(a.z), a.y);
  if (sAqui != null) {
    if (sAqui > a.y) a.y = Math.min(sAqui, a.y + 8 * dt);     // sube el escalon
    else a.y = Math.max(sAqui, a.y - 9 * dt);                   // baja con "gravedad"
  }
  return dist;
}

function quieto(a) { a.vel = 0; }

function explorarObjetivo(a) {
  const rng = this.rng;
  const c = a.manada ? a.manada.casa : { x: a.x, z: a.z };
  const R = (a.esp.manada?.radio_ambito_bloques ?? 30) * 0.6;
  // los miembros de la manada exploran alrededor del centroide, no cada uno por su lado
  const base = a.manada ? { x: (a.manada.cx * 2 + c.x) / 3, z: (a.manada.cz * 2 + c.z) / 3 } : c;
  return { x: base.x + (rng() - 0.5) * R, z: base.z + (rng() - 0.5) * R };
}

const ACCIONES_TIERRA = {
  huir(a, dt) {
    const V = a.esp.velocidades_bloques_s;
    const [fx, fz] = a.fuenteAmenaza;
    let dx = a.x - fx, dz = a.z - fz; const d = Math.hypot(dx, dz) || 1;
    dx /= d; dz /= d;
    // Alarma contagiosa: la manada entera huye junta (cohesion bajo amenaza, MEDIDO)
    if (a.manada && a.E.amenaza > 0.5) a.manada.alarma = Math.max(a.manada.alarma, 0.75);
    if (a.manada) { dx += (a.manada.cx - a.x) * 0.04; dz += (a.manada.cz - a.z) * 0.04; }
    a.actividad = 'correr'; a.accion.echado = false; a.accion.comiendo = false;
    const r = caminarA.call(this, a, a.x + dx * 6, a.z + dz * 6, V.huida, dt, true);
    if (r < 0) a.desvio = 0.6;
    if (a.E.amenaza < 0.1 && a.accion.t > 2.5) a.accion.fin = true;
  },

  beber(a, dt, ctx) {
    const V = a.esp.velocidades_bloques_s;
    a.accion.echado = false;
    const m = this.mundo;
    let w = a.accion.objetivo;
    const sigueAhi = l => m.get(l.wx, l.wy, l.wz) === B.AGUA;
    if (!w || w.wx === undefined || !sigueAhi(w)) {
      w = a.mem.cercano('agua', a.x, a.z, sigueAhi);
      if (!w) {
        // Sin agua conocida: la comida jugosa ES agua (nopal ~87 %, MEDIDO).
        // Es la clave documentada del pecari en el desierto.
        const jugosa = a.mem.de('comida').some(l => (a.esp.dietaPorBloque[l.bloque]?.sed ?? 0) < -0.1 && m.get(l.x, l.y, l.z) === l.bloque);
        if (jugosa) { a.accion.preferirSed = true; if (a.accion.objetivo?.wx !== undefined) a.accion.objetivo = null; return ACCIONES_TIERRA.forrajear.call(this, a, dt, ctx); }
        a.actividad = 'caminar';
        return buscar.call(this, a, dt);
      }
      a.accion.objetivo = w;
    }
    const d = Math.hypot(w.x + 0.5 - a.x, w.z + 0.5 - a.z);
    if (d > 0.7) {
      a.accion.comiendo = false; a.actividad = d > 12 ? 'correr' : 'caminar';
      const r = irA.call(this, a, w.x + 0.5, w.z + 0.5, d > 12 ? V.trote : V.caminar, dt);
      if (r < 0) { a.mem.vetar(w, ctx.horaAbs + 6); a.accion.objetivo = null; }
      return;
    }
    // En la orilla: mira al agua y bebe
    quieto(a); a.actividad = 'descansar'; a.accion.comiendo = true;
    a.yaw = Math.atan2(-(w.wx - w.x), -(w.wz - w.z));
    a.nec.sed = Math.max(0, a.nec.sed - a.esp.agua.beber_por_h * dt / SEG_POR_HORA);
    w.visto = ctx.horaAbs;
    // Revolcadero: con calor, junto al agua, deja lodo persistente
    const Rv = a.esp.revolcadero;
    if (Rv && a.E.estres_termico > 0.2 && !a.accion.revolcado && this.rng() < Rv.probabilidad * dt) {
      const gx = Math.floor(a.x), gz = Math.floor(a.z), gy = Math.round(a.y) - 1;
      const id = this.mundo.get(gx, gy, gz);
      if (Rv.transforma.some(n => B[n] === id)) { this.mundo.set(gx, gy, gz, B[Rv.en]); a.lodo = 1; a.accion.revolcado = true; this.eventos.push('Un pecarí hizo un revolcadero de lodo'); }
    }
    if (a.nec.sed < 0.04) a.accion.fin = true;
  },

  forrajear(a, dt, ctx) {
    const V = a.esp.velocidades_bloques_s, m = this.mundo;
    a.accion.echado = false;
    let f = a.accion.objetivo;
    const sigue = f && f.bloque !== undefined && m.get(f.x, f.y, f.z) === f.bloque;
    if (!sigue) {
      // elige por preferencia / distancia (con sed, pesa el agua de la planta)
      let mejor = null, mu = -1;
      for (const l of a.mem.de('comida')) {
        if (m.get(l.x, l.y, l.z) !== l.bloque) { a.mem.quitar(l); continue; }
        const di = a.esp.dietaPorBloque[l.bloque];
        const sed = a.accion.preferirSed || a.nec.sed > 0.6 ? -(di?.sed ?? 0) * 4 : 0;
        const u = ((di?.preferencia ?? 0.3) + sed) / (1 + 0.08 * Math.hypot(l.x - a.x, l.z - a.z));
        if (u > mu) { mu = u; mejor = l; }
      }
      f = a.accion.objetivo = mejor;
      a.accion.mordidas = 0;
      if (!f) return hozarAqui.call(this, a, dt, ctx) || buscar.call(this, a, dt);
    }
    const d = Math.hypot(f.x + 0.5 - a.x, f.z + 0.5 - a.z);
    if (d > 1.25) {
      a.accion.comiendo = false; a.actividad = 'caminar';
      const r = irA.call(this, a, f.x + 0.5, f.z + 0.5, d > 6 ? V.caminar : V.pastando * 3, dt);
      if (r < 0) { a.mem.vetar(f, ctx.horaAbs + 6); a.accion.objetivo = null; }
      return;
    }
    quieto(a); a.actividad = 'forrajear'; a.accion.comiendo = true;
    a.accion.tc = (a.accion.tc || 0) + dt;
    if (a.accion.tc < 3.5) return;           // masticar lleva tiempo
    a.accion.tc = 0;
    const di = a.esp.dietaPorBloque[f.bloque];
    a.nec.hambre = Math.max(0, a.nec.hambre + di.hambre);
    a.nec.sed = Math.max(0, a.nec.sed + (di.sed || 0));
    if (di.accion === 'hozar') {
      if (this.rng() < di.prob_transformar) m.set(f.x, f.y, f.z, B[di.transforma]);
      a.mem.quitar(f); a.accion.objetivo = null;
    } else if (di.consume && this.rng() < (di.prob_consumir ?? 1)) {
      m.set(f.x, f.y, f.z, B.AIRE);
      m.programarRebrote(f.x, f.y, f.z, f.bloque, ctx.horaAbs, di.rebrote_h);
      if (f.bloque === B.NOPAL) this.eventos.push('Un pecarí comió nopal (le quita la sed: 87 % agua)');
      a.mem.quitar(f); a.accion.objetivo = null;
    }
    a.accion.mordidas = (a.accion.mordidas || 0) + 1;
    if (a.nec.hambre < 0.08 || a.accion.mordidas >= 4) a.accion.fin = true;
  },

  descansar(a, dt) {
    quieto(a); a.actividad = 'descansar'; a.accion.comiendo = false;
    // primero se junta con la manada si esta lejos
    if (a.manada && a.distManada > 4 && !a.accion.echado) {
      a.actividad = 'caminar';
      caminarA.call(this, a, a.manada.cx, a.manada.cz, a.esp.velocidades_bloques_s.caminar, dt);
      return;
    }
    a.accion.echado = true;
  },

  termorregular(a, dt, ctx) {
    const V = a.esp.velocidades_bloques_s;
    const calor = a.temp > a.esp.temperatura_confort_C.max - 2;
    if (calor) {
      let s = a.accion.objetivo || (a.accion.objetivo = a.mem.cercano('sombra', a.x, a.z));
      if (s) {
        const d = Math.hypot(s.x + 0.5 - a.x, s.z + 0.5 - a.z);
        if (d > 1) { a.actividad = 'caminar'; a.accion.echado = false; a.enSombra = false; if (caminarA.call(this, a, s.x + 0.5, s.z + 0.5, V.caminar, dt) < 0) { a.mem.quitar(s); a.accion.objetivo = null; } return; }
        a.enSombra = true;
      }
    } else if (a.manada) {
      // frio: se apina con la manada
      const d = Math.hypot(a.manada.cx - a.x, a.manada.cz - a.z);
      if (d > 1.5) { a.actividad = 'caminar'; a.accion.echado = false; caminarA.call(this, a, a.manada.cx, a.manada.cz, V.caminar, dt); return; }
    }
    // Encamado: PERMANECEN ENCAMADOS en los extremos (MEDIDO)
    quieto(a); a.actividad = 'descansar'; a.accion.echado = true;
  },

  seguir_manada(a, dt) {
    if (!a.manada) { a.accion.fin = true; return; }
    const V = a.esp.velocidades_bloques_s;
    a.accion.echado = false; a.accion.comiendo = false;
    const d = a.distManada;
    a.actividad = d > 10 ? 'correr' : 'caminar';
    caminarA.call(this, a, a.manada.cx, a.manada.cz, d > 10 ? V.trote : V.caminar, dt);
    if (d < 2.5) a.accion.fin = true;
  },

  acicalar(a, dt) {
    if (!a.manada || a.manada.miembros.length < 2) { a.accion.fin = true; return; }
    let o = a.accion.pareja;
    if (!o || o.muerto) {
      let md = Infinity;
      for (const b of a.manada.miembros) { if (b === a) continue; const d = Math.hypot(b.x - a.x, b.z - a.z); if (d < md) { md = d; o = b; } }
      a.accion.pareja = o;
    }
    if (!o) { a.accion.fin = true; return; }
    const d = Math.hypot(o.x - a.x, o.z - a.z);
    a.accion.echado = false;
    if (d > 1.0) { a.actividad = 'caminar'; caminarA.call(this, a, o.x, o.z, a.esp.velocidades_bloques_s.caminar, dt); return; }
    // Frotamiento mutuo de la glandula dorsal: olor grupal y menos cortisol
    quieto(a); a.actividad = 'descansar';
    a.yaw += Math.sin(a.accion.t * 3) * dt * 0.8;
    a.nec.estres = Math.max(0, a.nec.estres - 0.6 * dt / SEG_POR_HORA * 10);
    a.nec.contacto_social = Math.max(0, a.nec.contacto_social - 0.8 * dt / SEG_POR_HORA * 10);
    if (a.accion.t > 5) a.accion.fin = true;
  },

  marcar(a, dt) {
    // Marcaje olfativo en el limite del ambito: camina hacia el borde y frota
    if (!a.accion.objetivo) {
      const c = a.manada?.casa || { x: a.x, z: a.z };
      const ang = Math.atan2(a.z - c.z, a.x - c.x), R = (a.esp.manada?.radio_ambito_bloques ?? 30) * 0.8;
      a.accion.objetivo = { x: c.x + Math.cos(ang) * R, z: c.z + Math.sin(ang) * R };
    }
    const o = a.accion.objetivo;
    a.accion.echado = false;
    if (Math.hypot(o.x - a.x, o.z - a.z) > 1.5 && a.accion.t < 12) {
      a.actividad = 'caminar';
      if (caminarA.call(this, a, o.x, o.z, a.esp.velocidades_bloques_s.caminar, dt) < 0) a.accion.fin = true;
      return;
    }
    quieto(a); a.actividad = 'descansar';
    a.yaw += Math.sin(a.accion.t * 5) * dt;
    if (a.accion.t > 15) a.accion.fin = true;
  },

  hozar(a, dt, ctx) {
    if (!hozarAqui.call(this, a, dt, ctx)) ACCIONES_TIERRA.explorar.call(this, a, dt);
  },

  explorar(a, dt) {
    const V = a.esp.velocidades_bloques_s;
    a.accion.echado = false; a.accion.comiendo = false; a.actividad = 'caminar';
    if (!a.accion.objetivo) a.accion.objetivo = explorarObjetivo.call(this, a);
    const o = a.accion.objetivo;
    const r = caminarA.call(this, a, o.x, o.z, V.caminar * (0.6 + 0.4 * (a.audacia ?? 0.5)), dt);
    if (r < 0 || r < 0.6) a.accion.fin = true;
  },
};

// Hoza donde esta parado si pisa pasto (generalista: siempre hay algo).
function hozarAqui(a, dt, ctx) {
  const m = this.mundo;
  const gx = Math.floor(a.x), gz = Math.floor(a.z), gy = Math.round(a.y) - 1;
  const suelo = m.get(gx, gy, gz);
  const di = a.esp.dietaPorBloque[B.PASTO];
  if (!di || (suelo !== B.PASTO && suelo !== B.TIERRA)) return false;
  quieto(a); a.actividad = 'forrajear'; a.accion.comiendo = true; a.accion.echado = false;
  a.accion.th = (a.accion.th || 0) + dt;
  if (a.accion.th > 4) {
    a.accion.th = 0;
    a.nec.hambre = Math.max(0, a.nec.hambre + di.hambre * (suelo === B.PASTO ? 1 : 0.5));
    if (suelo === B.PASTO && this.rng() < di.prob_transformar) m.set(gx, gy, gz, B[di.transforma]);
    a.accion.fin = true;
  }
  return true;
}

// Sin nada en la memoria: camina mientras la percepcion encuentra algo.
// Si la busqueda se alarga, la manada DESPLAZA su ambito hogareno (el
// tamano del ambito responde a los recursos: MEDIDO, P=0.036 con la fruta).
function buscar(a, dt) {
  a.accion.echado = false; a.accion.comiendo = false;
  const man = a.manada;
  // Con sed y aguaje conocido, la manada va hacia el (memoria a largo plazo
  // del ambito; MEDIDO: los ambitos se organizan alrededor de aguajes).
  if (man && man.fuente && a.nec.sed > 0.4) {
    const d = Math.hypot(man.fuente.x - a.x, man.fuente.z - a.z);
    man.casa = { x: man.fuente.x, z: man.fuente.z };
    if (d > 3) {
      a.actividad = d > 12 ? 'correr' : 'caminar';
      const V = a.esp.velocidades_bloques_s;
      const r = irA.call(this, a, man.fuente.x, man.fuente.z, d > 12 ? V.trote : V.caminar, dt);
      if (r >= 0) return;
      // no se puede llegar por aqui: rodeo aleatorio y se sigue intentando
      a.yaw += (this.rng() - 0.5) * 2.5;
    }
  }
  if (man) {
    man.tBusqueda = (man.tBusqueda || 0) + dt / man.miembros.length;
    if (man.tBusqueda > 25) {
      man.tBusqueda = 0;
      // Con sed, baja: el agua se junta en lo bajo (y se ve de lejos).
      const m = this.mundo, conSed = a.nec.sed > 0.4;
      let mejor = null, mv = -Infinity;
      for (let i = 0; i < 12; i++) {
        const ang = this.rng() * Math.PI * 2, R = 24 + this.rng() * 24;
        const nx = Math.floor(man.cx + Math.cos(ang) * R), nz = Math.floor(man.cz + Math.sin(ang) * R);
        if (!m.cargado(nx, nz)) continue;
        const h = m.alturaTerreno(nx, nz);
        let v = this.rng();
        if (conSed) {
          v = -h * 0.2;
          if (m.get(nx, m.alturaSuperficie(nx, nz), nz) === B.AGUA) v += 100;
        }
        if (h > NIVEL_MAR && v > mv) { mv = v; mejor = { x: nx + 0.5, z: nz + 0.5 }; }
        else if (h <= NIVEL_MAR && conSed && v > mv) {
          // agua: la casa va a la orilla, no al agua
          mv = v; mejor = { x: man.cx + Math.cos(ang) * (R - 4), z: man.cz + Math.sin(ang) * (R - 4) };
        }
      }
      if (mejor) man.casa = mejor;
    }
  }
  if (!a.accion.busqueda || a.accion.t - (a.accion.tBusq || 0) > 6) {
    a.accion.busqueda = explorarObjetivo.call(this, a); a.accion.tBusq = a.accion.t;
  }
  const r = caminarA.call(this, a, a.accion.busqueda.x, a.accion.busqueda.z, a.esp.velocidades_bloques_s.caminar, dt);
  if (r < 0 || r < 0.6) a.accion.busqueda = null;
  this.percibirRapido(a);
}

Fauna.prototype.percibirRapido = function (a) { if (a.tPercep > 0.4) a.tPercep = 0.4; };

// =============================================================================
// ACCIONES DE VUELO (colibri)
// =============================================================================

function volarA(a, tx, ty, tz, vel, dt) {
  const m = this.mundo;
  a.posada = false;
  const dx = tx - a.x, dy = ty - a.y, dz = tz - a.z, dist = Math.hypot(dx, dy, dz);
  if (dist < 0.08) { a.vx = a.vy = a.vz = 0; return dist; }
  const v = Math.min(vel, dist * 3);
  const k = Math.min(1, dt * 7);   // maniobrabilidad
  a.vx += (dx / dist * v - a.vx) * k; a.vy += (dy / dist * v - a.vy) * k; a.vz += (dz / dist * v - a.vz) * k;
  let nx = a.x + a.vx * dt, ny = a.y + a.vy * dt, nz = a.z + a.vz * dt;
  // Esquiva: si va a entrar en un bloque solido u hojas, sube.
  const id = m.get(Math.floor(nx), Math.floor(ny), Math.floor(nz));
  if (OPACO[id] || SOLIDO[id]) { ny = a.y + 2.5 * dt; nx = a.x + a.vx * dt * 0.3; nz = a.z + a.vz * dt * 0.3; a.vy = 2; }
  const sh = m.alturaSuperficie(Math.floor(nx), Math.floor(nz));
  if (ny < sh + 0.25 && dist > 1.2) ny = Math.max(ny, sh + 0.25);
  a.x = nx; a.y = ny; a.z = nz;
  const hv = Math.hypot(a.vx, a.vz);
  if (hv > 0.3) a.yaw = Math.atan2(-a.vx, -a.vz);
  a.regimen = 'VUELO_DIRECCIONAL';
  return dist;
}

function posarseEn(a, p, dt) {
  const d = volarA.call(this, a, p.x + 0.5, p.y + 0.05, p.z + 0.5, a.esp.velocidades_bloques_s.vuelo, dt);
  if (d < 0.25) { a.x = p.x + 0.5; a.y = p.y + 0.05; a.z = p.z + 0.5; a.posada = true; a.vx = a.vy = a.vz = 0; if (!a.regimen.startsWith('TORPOR')) a.regimen = 'REPOSO_PERCHADO'; return true; }
  return false;
}

const ACCIONES_VUELO = {
  huir(a, dt) {
    if (a.regimen.startsWith('TORPOR')) return;   // en torpor no puede huir: vulnerabilidad maxima
    const [fx, fz] = a.fuenteAmenaza;
    let dx = a.x - fx, dz = a.z - fz; const d = Math.hypot(dx, dz) || 1;
    if (!a.accion.objetivo) a.accion.objetivo = { x: a.x + dx / d * 9, y: a.y + 3, z: a.z + dz / d * 9 };
    const o = a.accion.objetivo;
    volarA.call(this, a, o.x, o.y, o.z, a.esp.velocidades_bloques_s.huida, dt);
    a.regimen = 'PERSECUCION';
    if (a.accion.t > 1.8) a.accion.fin = true;
  },

  nectar(a, dt, ctx) {
    const m = this.mundo, V = a.esp.velocidades_bloques_s;
    if (!a.accion.flor) {
      const mf = this.mejorFlor(a, ctx.horaAbs);
      if (!mf) return ACCIONES_VUELO.explorar.call(this, a, dt, ctx);
      a.accion.flor = mf.f;
    }
    const f = a.accion.flor;
    if (!esFlor(m.get(f.x, f.y, f.z))) { a.flores = a.flores.filter(x => x !== f); a.accion.fin = true; return; }
    const alto = FORMA[f.id] === 'maguey' ? 1.25 : 0.85;
    const px = f.x + 0.5, py = f.y + alto, pz = f.z + 0.5 + 0.28;
    const d = Math.hypot(px - a.x, py - a.y, pz - a.z);
    if (d > 0.2 && !a.accion.flotando) { a.accion.flotando = false; volarA.call(this, a, px, py, pz, d > 3 ? V.vuelo : V.aproximacion_flor, dt); return; }
    // Vuelo estacionario frente a la flor: es como se alimenta (10x el reposo)
    a.accion.flotando = true; a.posada = false;
    a.regimen = 'VUELO_ESTACIONARIO';
    a.x += (px - a.x) * Math.min(1, dt * 8); a.y = py + Math.sin(ctx.t * 6) * 0.03; a.z += (pz - a.z) * Math.min(1, dt * 8);
    a.yaw = 0;   // mira a la flor (-z)
    a.accion.tf = (a.accion.tf || 0) + dt;
    if (a.accion.tf < 1.6) return;
    // Bebe y APRENDE el periodo de recarga de esa flor
    const esperado = Math.min(1, (ctx.horaAbs - f.ultima) / f.periodo);
    const tomado = m.beberNectar(f.x, f.y, f.z, ctx.horaAbs, 1);
    const M = a.esp.memoria_flores;
    if (tomado < esperado * 0.7) f.periodo *= 1 + M.aprendizaje;             // volvio demasiado pronto
    else if (tomado > 0.95 && esperado < 1) f.periodo *= 1 - M.aprendizaje * 0.5; // podia haber vuelto antes
    f.periodo = Math.min(24, Math.max(0.5, f.periodo));
    f.rend = tomado; f.ultima = ctx.horaAbs; f.visitas++;
    a.nec.azucar += tomado * f.calidad * a.esp.energia.ganancia_por_nectar;
    if (tomado > 0.05) a.tAyuno = 0;
    a.accion.fin = true;
  },

  perchar(a, dt, ctx, E) {
    let p = a.accion.percha;
    const nd = a.nido;
    // Movil 1.2: la hembra con nido duerme en su nido (lo abriga de noche);
    // de dia no se queda en el nido "por descansar": eso es INCUBAR, con su
    // ritmo (si no, pasaria ~90 % del dia encima en vez del ~60 % medido).
    if (nd && E?.noche) { if (p !== nd) { p = a.accion.percha = nd; a.posada = a.posada && !!nd.madreEn; } }
    else if (nd && nd.madreEn && a.posada && !p) a.posada = false;
    if (!p) {
      p = a.accion.percha = a.mem.cercano('percha', a.x, a.z, l => !OPACO[this.mundo.get(l.x, l.y, l.z)] && !(nd && l.x === nd.x && l.y === nd.y && l.z === nd.z));
      if (!p) {
        // sin percha conocida: se posa en el suelo cercano mas alto
        const h = this.mundo.alturaSuperficie(Math.floor(a.x), Math.floor(a.z));
        p = a.accion.percha = { x: Math.floor(a.x), y: h, z: Math.floor(a.z) };
      }
    }
    if (!a.posada) { if (!posarseEn.call(this, a, p, dt) && a.accion.t > 10) a.accion.percha = null; return; }
    if (!a.regimen.startsWith('TORPOR') && a.salidaTorpor <= 0) a.regimen = 'REPOSO_PERCHADO';
    // de dia mira alrededor; de noche duerme quieto (Movil 1.2)
    if (!E?.noche) a.yaw += Math.sin(ctx.t * 0.7 + a.id) * dt * 0.6;
  },

  // ⭐ Movil 1.2 — ANIDAR: la hembra elige un sitio en una copa (una percha
  // que recuerda, lejos de otros nidos), vuela alli y empieza la taza.
  // 60_: el pico ancho anida en arbusto o arbol bajo a ~1.1 m; el juego no
  // tiene arbustos, asi que usa la copa conocida mas cercana (INFERIDO).
  anidar(a, dt, ctx) {
    if (a.nido) { a.accion.fin = true; return; }
    let s = a.accion.sitio;
    if (!s) {
      const m = this.mundo;
      s = a.accion.sitio = a.mem.cercano('percha', a.x, a.z, l => esHoja(m.get(l.x, l.y - 1, l.z)) && m.get(l.x, l.y, l.z) === B.AIRE
        && !this.nidos.some(n => Math.hypot(n.x - l.x, n.z - l.z) < 4));
      if (!s) return ACCIONES_VUELO.explorar.call(this, a, dt, ctx);
    }
    if (!posarseEn.call(this, a, s, dt)) { if (a.accion.t > 12) { a.mem.quitar(s); a.accion.fin = true; } return; }
    const V = a.esp.vida;
    const n = { x: s.x, y: s.y, z: s.z, esp: a.esp, madre: a, etapa: 'construccion', t: 0, frio: 0, huevos: 0, pollos: 0, madreEn: true };
    a.nido = n; this.nidos.push(n); this.estad.nidos++;
    this.eventoCerca(a, `Una hembra de ${a.esp.nombre.toLowerCase()} empezó un nido`);
    a.accion.fin = true;
  },

  // ⭐ Movil 1.2 — INCUBAR (y construir y cebar): va a su nido y se queda
  // encima hasta templarlo. Construyendo, la taza avanza; con pollos, los
  // ceba (insectos regurgitados: le cuesta proteina, 60_ "pollos").
  incubar(a, dt, ctx) {
    const n = a.nido;
    if (!n) { a.accion.fin = true; return; }
    const d = Math.hypot(n.x + 0.5 - a.x, n.y + 0.05 - a.y, n.z + 0.5 - a.z);
    if (d > 0.3 || !a.posada) { if (!posarseEn.call(this, a, n, dt) && a.accion.t > 15) a.accion.fin = true; return; }
    if (!a.regimen.startsWith('TORPOR') && a.salidaTorpor <= 0) a.regimen = 'REPOSO_PERCHADO';
    if (n.etapa === 'pollos') a.nec.proteina = Math.max(0, a.nec.proteina - a.esp.vida.ceba_proteina_h * n.pollos * dt / SEG_POR_HORA);
    if (n.frio <= 0.02) a.accion.fin = true;
  },

  torpor(a, dt, ctx) {
    if (!a.posada) return ACCIONES_VUELO.perchar.call(this, a, dt, ctx);
    const tipo = a.torporTipo;
    if (tipo === 'NORMOTERMIA') {
      // salir del torpor: con latencia (no es instantaneo) y pulso de recalentamiento
      if (a.regimen.startsWith('TORPOR') && a.salidaTorpor <= 0) a.salidaTorpor = a.esp.regimenes_metabolicos.latencia_salida_h[a.regimen] ?? 0.1;
      a.accion.fin = true; return;
    }
    if (!a.regimen.startsWith('TORPOR') || (a.regimen !== tipo && a.salidaTorpor <= 0)) a.regimen = tipo;
  },

  insectos(a, dt, ctx) {
    // Salidas cortas en vuelo cazando insectos: la unica fuente de proteina
    if (!a.accion.centro) a.accion.centro = { x: a.x, y: Math.max(a.y, this.mundo.alturaSuperficie(Math.floor(a.x), Math.floor(a.z)) + 2), z: a.z };
    const c = a.accion.centro, t = a.accion.t;
    volarA.call(this, a, c.x + Math.cos(t * 2.3) * 1.6, c.y + Math.sin(t * 3.1) * 0.6, c.z + Math.sin(t * 1.9) * 1.6, 5, dt);
    a.regimen = 'VUELO_DIRECCIONAL';
    if (t > 5) { a.nec.proteina = Math.min(1, a.nec.proteina + a.esp.energia.proteina_por_insectos); a.accion.fin = true; }
  },

  defender(a, dt) {
    const o = a.intruso;
    if (!o || o.muerto) { a.accion.fin = true; return; }
    // RHP = masa * agresividad * energia (* ventaja de residente). Sin energia no compensa pelear.
    // Movil 1.2: x dominancia de la especie (berilo 1.5: domina a los demas, 51_ MEDIDO)
    const rhp = x => x.masa * (0.5 + x.agresividad) * (0.3 + x.nec.azucar) * (x.flores.length ? a.esp.territorio.ventaja_residente : 1) * (x.esp.vida?.dominancia ?? 1);
    if (rhp(a) < rhp(o) * 0.9) { a.accion.fin = true; return; }
    volarA.call(this, a, o.x, o.y, o.z, a.esp.velocidades_bloques_s.persecucion, dt);
    a.regimen = 'PERSECUCION';
    if (Math.hypot(o.x - a.x, o.y - a.y, o.z - a.z) < 1.5) o.acosadoPor = a;
    if (a.accion.t > 4) a.accion.fin = true;
  },

  exhibirse(a, dt) {
    // Exhibicion pendular: arcos en U delante de la hembra
    if (!a.accion.centro) a.accion.centro = { x: a.x, y: a.y, z: a.z };
    const c = a.accion.centro, t = a.accion.t * 2.2;
    volarA.call(this, a, c.x + Math.sin(t) * 2.2, c.y - Math.abs(Math.cos(t)) * 1.5 + 1.2, c.z, 9, dt);
    a.regimen = 'PERSECUCION';
    if (a.accion.t > 5) a.accion.fin = true;
  },

  explorar(a, dt, ctx) {
    const m = this.mundo, rng = this.rng;
    if (!a.accion.objetivo) {
      const x = a.x + (rng() - 0.5) * 30, z = a.z + (rng() - 0.5) * 30;
      const h = m.cargado(Math.floor(x), Math.floor(z)) ? m.alturaSuperficie(Math.floor(x), Math.floor(z)) : a.y;
      a.accion.objetivo = { x, y: h + 1.5 + rng() * 3, z };
    }
    const o = a.accion.objetivo;
    const d = volarA.call(this, a, o.x, o.y, o.z, a.esp.velocidades_bloques_s.vuelo, dt);
    this.percibirRapido(a);
    if (d < 0.5 || a.accion.t > 8) a.accion.fin = true;
  },
};

// Valor de un alimento para la memoria: preferencia + agua que aporta
// (en zonas aridas lo jugoso vale mas: el pecari "recuerda" la nopalera).
function valorComida(e, id) {
  const d = e.dietaPorBloque[id];
  return d ? (d.preferencia ?? 0.3) - (d.sed ?? 0) * 2 : 0;
}

// ============================================================ NAVEGACION
// A* sobre columnas del terreno, solo cuando el camino recto falla (barato:
// casi siempre se camina recto). Respeta lo que el cuerpo puede hacer:
// subir 1 bloque, bajar hasta 3, no meterse al agua ni a los cactus.
function transitable(f, x, z, yRef) {
  const s = f.suelo(x, z, yRef);
  if (s == null || s - yRef > 1.05 || yRef - s > 3) return null;
  const m = f.mundo;
  if (m.get(x, s, z) === B.AGUA) return null;
  const o = m.get(x, s - 1, z);
  if (o === B.NOPAL || o === B.BIZNAGA) return null;
  return s;
}

function buscarRuta(f, x0, y0, z0, tx, tz, maxNodos = 2500) {
  const sx = Math.floor(x0), sz = Math.floor(z0), gx = Math.floor(tx), gz = Math.floor(tz);
  const clave = (x, z) => (x + 32768) * 65536 + (z + 32768);
  const h = (x, z) => { const dx = Math.abs(x - gx), dz = Math.abs(z - gz); return Math.max(dx, dz) + 0.414 * Math.min(dx, dz); };
  const nodos = new Map();
  const abiertos = [];          // monticulo binario por f
  const meter = n => { abiertos.push(n); let i = abiertos.length - 1; while (i > 0) { const p = (i - 1) >> 1; if (abiertos[p].f <= n.f) break; abiertos[i] = abiertos[p]; i = p; } abiertos[i] = n; };
  const sacar = () => {
    const top = abiertos[0], fin = abiertos.pop();
    if (abiertos.length) { let i = 0; const L = abiertos.length; for (;;) { let c = 2 * i + 1; if (c >= L) break; if (c + 1 < L && abiertos[c + 1].f < abiertos[c].f) c++; if (abiertos[c].f >= fin.f) break; abiertos[i] = abiertos[c]; i = c; } abiertos[i] = fin; }
    return top;
  };
  const ini = { x: sx, z: sz, y: Math.round(y0), g: 0, f: h(sx, sz), padre: null, cerrado: false };
  nodos.set(clave(sx, sz), ini); meter(ini);
  let n = 0;
  while (abiertos.length && n++ < maxNodos) {
    const c = sacar();
    if (c.cerrado) continue;
    c.cerrado = true;
    if (Math.abs(c.x - gx) <= 1 && Math.abs(c.z - gz) <= 1) {
      const ruta = [];
      for (let p = c; p; p = p.padre) ruta.push({ x: p.x + 0.5, z: p.z + 0.5 });
      ruta.reverse(); ruta.shift();
      return ruta;
    }
    for (let dx = -1; dx <= 1; dx++) for (let dz = -1; dz <= 1; dz++) {
      if (!dx && !dz) continue;
      const x = c.x + dx, z = c.z + dz;
      const s = transitable(f, x, z, c.y);
      if (s == null) continue;
      // en diagonal, las dos esquinas deben ser pasables (no cortar aristas)
      if (dx && dz && (transitable(f, c.x + dx, c.z, c.y) == null || transitable(f, c.x, c.z + dz, c.y) == null)) continue;
      const k = clave(x, z);
      const g = c.g + (dx && dz ? 1.414 : 1) + (s > c.y ? 0.4 : 0);
      let v = nodos.get(k);
      if (v && (v.cerrado || v.g <= g)) continue;
      v = { x, z, y: s, g, f: g + h(x, z), padre: c, cerrado: false };
      nodos.set(k, v); meter(v);
    }
  }
  return null;
}

// Ir a un punto: recto si se puede, por ruta A* si no. -1 = inalcanzable.
function irA(a, tx, tz, vel, dt) {
  const dest = Math.floor(tx) + ',' + Math.floor(tz);
  if (a.ruta && a.ruta.dest === dest) {
    const w = a.ruta.puntos[0];
    if (!w) { a.ruta = null; return caminarA.call(this, a, tx, tz, vel, dt); }
    const r = caminarA.call(this, a, w.x, w.z, vel, dt);
    if (r < 0) { a.ruta = null; return -1; }
    if (r < 0.45) a.ruta.puntos.shift();
    return Math.hypot(tx - a.x, tz - a.z);
  }
  const r = caminarA.call(this, a, tx, tz, vel, dt);
  if (r >= 0) return r;
  const puntos = buscarRuta(this, a.x, a.y, a.z, tx, tz);
  if (!puntos) return -1;
  a.ruta = { dest, puntos };
  return Math.hypot(tx - a.x, tz - a.z);
}
