// =============================================================================
// RECETARIO — crafteo y HORNO DE BARRO para pantalla tactil
// =============================================================================
// En el juego de PC se craftea en una rejilla 3x3 (CraftingSystem en
// src/main.cpp) y el horno tiene dos casillas de ingrediente y una de
// combustible (src/Horno.h). En el telefono arrastrar piezas a casillas
// pequenas es torpe, asi que aqui las mismas recetas se muestran como LISTA:
// se ve que pide cada una, cuantas puedes hacer, y un toque fabrica.
//
// ⭐ Movil 1.3 — las recetas del PC con los materiales que ya hay aqui:
//   · Tablones de las 14 maderas, palos de cualquier tablon (MEDIDO: 1 -> 6,
//     2 -> 8). Techo de hojas con cualquier hoja (MEDIDO).
//   · Herramientas de piedra, pedernal, obsidiana, cobre y hierro con las
//     MISMAS piezas que su patron 3x3 del PC (MEDIDO, main.cpp
//     CraftingRecipe: el hacha de piedra es pedazo de piedra + hilo de ixtle +
//     palo, el pico dos pedazos + hilo + dos palos...).
//   · Hilo de ixtle: 3 pedazos de piedra + 1 hoja de agave -> 4 (MEDIDO; en el
//     PC la hoja es de lechuguilla, que aqui no hay: vale la de cualquier
//     agave, INFERIDO).
//   · Horno de barro: 7 ladrillos de barro + 1 pedazo de piedra + 1 tablon
//     (MEDIDO). Mesa de refineria: hacha + pedernal + pico + 2 tablones +
//     martillo + 3 pedazos de piedra (MEDIDO).
//   · EL HORNO (Horno.h): sus recetas solo salen con un horno a 4 bloques o
//     menos (ESTIMADO-MOVIL) y gastan combustible. Cada combustible da un
//     CALOR (bajo, medio, alto) y arde unos segundos (MEDIDO: carbon y
//     tablones ALTO 80 s, tronco MEDIO 30 s, piña MEDIO 6 s, palo BAJO 5 s,
//     hojas BAJO 3 s...). Cada receta pide un calor y unos segundos de fuego
//     (MEDIDO): fundir metal pide calor ALTO, cocer barro MEDIO. El fuego
//     que sobra se queda en el horno para la siguiente (como en el PC).
//     En el telefono la coccion es al instante (no hay que esperar los
//     segundos: ESTIMADO-MOVIL, una lista no tiene barra de progreso).
// =============================================================================

import { B, ARBOLES, AGAVES, BLOQUES } from './bloques.js';

// Grupos (un ingrediente puede ser "cualquier X", como en las recetas del PC)
const TRONCOS = [B.PINO, B.ENCINO, B.OYAMEL, B.OCOTE, ...ARBOLES.map(a => a.tronco)];
const TABLONES = [B.TABLONES_PINO, B.TABLONES_ENCINO, B.TABLONES_OYAMEL, B.TABLONES_OCOTE, ...ARBOLES.map(a => a.tablon)];
const HOJAS = [B.HOJAS_PINO, B.HOJAS_ENCINO, B.HOJAS_OYAMEL, B.HOJAS_OCOTE, ...ARBOLES.map(a => a.hoja), B.HOJA];
const HOJAS_AGAVE = [B.MAGUEY, B.AGAVE_AZUL, ...AGAVES.map(a => B[a.k])].filter(id => id != null);
const PIEDRA_BLOQUE = [B.PIEDRA_LABRADA, B.PIEDRA];
const HACHAS = [B.HACHA_PIEDRA, B.HACHA_COBRE], PICOS = [B.PICO_PIEDRA, B.PICO_COBRE, B.PICO_HIERRO];

export const CALOR = { BAJO: 1, MEDIO: 2, ALTO: 3 };
export const NOMBRE_CALOR = ['', 'bajo', 'medio', 'alto'];

// Combustibles (Horno.h combustibleDe): [ids, calor, segundos]
const COMBUSTIBLES = [
  [[B.CARBON_VEGETAL], CALOR.ALTO, 80],
  [TABLONES, CALOR.ALTO, 80],
  [TRONCOS, CALOR.MEDIO, 30],
  [[B.PINA_PINO], CALOR.MEDIO, 6],
  [[B.PALO], CALOR.BAJO, 5],
  [[B.TECHO_HOJAS], CALOR.BAJO, 4],
  [HOJAS, CALOR.BAJO, 3],
  [[B.PASTO_CORTO, B.HILO_IXTLE], CALOR.BAJO, 2],
];
export function combustibleDe(id) {
  for (const [ids, calor, seg] of COMBUSTIBLES) if (ids.includes(id)) return { calor, seg };
  return null;
}

const un = (id, n = 1) => ({ ids: [id], n });
const de = (ids, n, grupo) => ({ ids, n, grupo });

// pide: [{ ids: [bloques que valen], n: cuantos, grupo? }]
// horno: { calor, seg } -> solo con un horno cerca y gasta fuego
const R = [];
// ---- MADERA ----
// (los id de receta de 1.2 se conservan: las pruebas y lo guardado los nombran)
const MADERAS = [['pino', B.PINO, B.TABLONES_PINO], ['encino', B.ENCINO, B.TABLONES_ENCINO], ['oyamel', B.OYAMEL, B.TABLONES_OYAMEL], ['ocote', B.OCOTE, B.TABLONES_OCOTE], ...ARBOLES.map(a => [a.k.toLowerCase(), a.tronco, a.tablon])];
for (const [k, t, p] of MADERAS) R.push({ id: 'tablones_' + k, da: p, n: 6, pide: [un(t)], nota: 'Un tronco da seis tablones.' });
R.push({ id: 'palos_pino', da: B.PALO, n: 8, pide: [de(TABLONES, 2, 'tablones (cualquiera)')], nota: 'Dos tablones, uno sobre otro, dan ocho palos.' });
R.push({ id: 'techo_hojas', da: B.TECHO_HOJAS, n: 8, pide: [de(HOJAS, 2, 'hojas (cualquiera)'), un(B.PALO, 2)], nota: 'Las ramas hacen la retícula y el follaje se teje encima: una enramada.' });
R.push({ id: 'pasto', da: B.PASTO, n: 1, pide: [un(B.TIERRA, 4)], nota: 'Cuatro de tierra dan un bloque de pasto.' });
// ---- PIEDRA ----
R.push({ id: 'pedazos_piedra', da: B.PEDAZO_PIEDRA, n: 2, pide: [de(PIEDRA_BLOQUE, 1, 'piedra')], nota: 'A mano, golpeando una piedra contra otra, salen dos pedazos.' });
R.push({ id: 'pedazos_martillo', da: B.PEDAZO_PIEDRA, n: 5, pide: [de(PIEDRA_BLOQUE, 1, 'piedra')], usa: [B.MARTILLO_PIEDRA], nota: 'Con el martillo de piedra (no se gasta) salen cinco.' });
R.push({ id: 'piedra_labrada', da: B.PIEDRA_LABRADA, n: 1, pide: [un(B.PEDAZO_PIEDRA, 4)], nota: 'Cuatro pedazos se acomodan en un bloque.' });
R.push({ id: 'pedernal_afilado', da: B.PEDERNAL_AFILADO, n: 1, pide: [un(B.PEDERNAL)], usa: [B.MARTILLO_PIEDRA], nota: 'El martillo talla el pedernal.' });
R.push({ id: 'obsidiana_afilada', da: B.OBSIDIANA_AFILADA, n: 1, pide: [un(B.OBSIDIANA)], usa: [B.MARTILLO_PIEDRA], nota: 'El martillo saca filo a la obsidiana del volcán.' });
R.push({ id: 'hilo_ixtle', da: B.HILO_IXTLE, n: 4, pide: [un(B.PEDAZO_PIEDRA, 3), de(HOJAS_AGAVE, 1, 'agave (cualquiera)')], nota: 'La penca se machaca contra la piedra hasta dejar la fibra.' });
R.push({ id: 'vidrio', da: B.VIDRIO, n: 4, pide: [un(B.ARENA, 4)], horno: { calor: CALOR.ALTO, seg: 10 }, nota: 'La arena se funde en vidrio.' });
// ---- HERRAMIENTAS (patrones 3x3 del PC) ----
R.push({ id: 'hacha_piedra', da: B.HACHA_PIEDRA, n: 1, pide: [un(B.PEDAZO_PIEDRA), un(B.HILO_IXTLE), un(B.PALO)], nota: 'Rompe la madera el doble de rápido.' });
R.push({ id: 'pico_piedra', da: B.PICO_PIEDRA, n: 1, pide: [un(B.PEDAZO_PIEDRA, 2), un(B.HILO_IXTLE), un(B.PALO, 2)], nota: 'Rompe la piedra y los minerales el doble de rápido.' });
R.push({ id: 'pala_piedra', da: B.PALA_PIEDRA, n: 1, pide: [un(B.PEDAZO_PIEDRA), un(B.HILO_IXTLE), un(B.PALO)], nota: 'Para tierra, arena y grava.' });
R.push({ id: 'martillo_piedra', da: B.MARTILLO_PIEDRA, n: 1, pide: [un(B.PEDAZO_PIEDRA), un(B.HILO_IXTLE), un(B.PALO)], nota: 'Talla pedernal y obsidiana; saca cinco pedazos de una piedra.' });
R.push({ id: 'lanza_piedra', da: B.LANZA_PIEDRA, n: 1, pide: [un(B.PEDAZO_PIEDRA), un(B.HILO_IXTLE), un(B.PALO)], nota: 'Punta de piedra en un palo.' });
R.push({ id: 'daga_obsidiana', da: B.DAGA_OBSIDIANA, n: 1, pide: [un(B.OBSIDIANA_AFILADA), un(B.HILO_IXTLE), un(B.PALO)], nota: 'La hoja más afilada que hay.' });
R.push({ id: 'hacha_cobre', da: B.HACHA_COBRE, n: 1, pide: [un(B.LINGOTE_COBRE), un(B.HILO_IXTLE), un(B.PALO)], nota: 'Tres veces más rápida que la mano.' });
R.push({ id: 'pico_cobre', da: B.PICO_COBRE, n: 1, pide: [un(B.LINGOTE_COBRE, 2), un(B.HILO_IXTLE), un(B.PALO, 2)], nota: 'Tres veces más rápido que la mano.' });
R.push({ id: 'pico_hierro', da: B.PICO_HIERRO, n: 1, pide: [un(B.LINGOTE_HIERRO, 2), un(B.HILO_IXTLE), un(B.PALO, 2)], nota: 'El mejor pico.' });
// ---- TALLERES ----
R.push({ id: 'ladrillo_adobe', da: B.LADRILLO_BARRO, n: 2, pide: [de([B.ARCILLA, B.TIERRA_ARCILLOSA], 1, 'arcilla o lodo')], nota: 'Se moldea y se seca al sol (adobe).' });
R.push({ id: 'horno', da: B.HORNO, n: 1, pide: [un(B.LADRILLO_BARRO, 7), un(B.PEDAZO_PIEDRA), de(TABLONES, 1, 'tablón (cualquiera)')], nota: 'Ponlo en el suelo: sus recetas salen con él a 4 bloques o menos.' });
R.push({ id: 'mesa_refineria', da: B.MESA_REFINERIA, n: 1, pide: [de(HACHAS, 1, 'hacha'), un(B.PEDERNAL), de(PICOS, 1, 'pico'), de(TABLONES, 2, 'tablones (cualquiera)'), un(B.MARTILLO_PIEDRA), un(B.PEDAZO_PIEDRA, 3)], nota: 'El banco del artesano.' });

// ---- HORNO (Horno.h: dos ingredientes, calor y segundos MEDIDOS) ----
const H = (id, a, b, da, n, calor, seg, nota) => R.push({ id, da, n, pide: a === b ? [{ ...a, n: a.n * 2 }] : [a, b], horno: { calor, seg }, nota });
const C = CALOR;
const cr = k => B['CRISTAL_' + k];
const carbon = un(B.CARBON_VEGETAL);
const cris = [['COBRE', B.LINGOTE_COBRE, 12, 10], ['ZINC', B.LINGOTE_ZINC, 10, 8], ['SMITHSONITA', B.LINGOTE_ZINC, 10, 8],
  ['HEMATITA', B.LINGOTE_HIERRO, 16, 14], ['GOETHITA', B.LINGOTE_HIERRO, 16, 14], ['LIMONITA', B.LINGOTE_HIERRO, 16, 14],
  ['MAGNETITA', B.LINGOTE_HIERRO, 16, 14], ['HIERRO', B.LINGOTE_HIERRO, 16, 14]];
for (const [k, lingote, sPar, sCarbon] of cris) {
  if (cr(k) == null) continue;
  const m = un(cr(k));
  H('fundir_' + k + '_par', m, m, lingote, 1, C.ALTO, sPar, 'Dos piezas del mismo mineral, a fuego alto.');
  H('fundir_' + k + '_carbon', m, carbon, lingote, 1, C.ALTO, sCarbon, 'El carbón ayuda a reducir el mineral.');
}
if (cr('COBRE') != null && cr('ZINC') != null) H('laton', un(cr('COBRE')), un(cr('ZINC')), B.LINGOTE_LATON, 1, C.ALTO, 14, 'Cobre y zinc juntos dan latón.');
H('laton_lingotes', un(B.LINGOTE_COBRE), un(B.LINGOTE_ZINC), B.LINGOTE_LATON, 2, C.ALTO, 12, 'Dos lingotes, dos de latón.');
H('acero', un(B.LINGOTE_HIERRO), carbon, B.LINGOTE_ACERO, 1, C.ALTO, 18, 'Hierro con carbón: acero.');
H('piedra_pedazos', un(B.PEDAZO_PIEDRA), un(B.PEDAZO_PIEDRA), B.PIEDRA_LABRADA, 1, C.MEDIO, 8, 'Dos pedazos se cuecen en un bloque.');
H('piedra_lisa', un(B.PIEDRA_LABRADA), un(B.PIEDRA_LABRADA), B.PIEDRA, 2, C.ALTO, 10, 'La piedra labrada se alisa.');
H('cal', un(B.CALIZA), un(B.CALIZA), B.CAL, 4, C.ALTO, 12, 'La caliza quemada da cal.');
H('pedernal_horno', un(B.PEDERNAL), un(B.PEDERNAL), B.PEDERNAL_AFILADO, 1, C.MEDIO, 8, 'El fuego hace saltar lascas del pedernal.');
H('mortero_arena', un(B.CAL), un(B.ARENA), B.MORTERO, 2, C.BAJO, 5, 'Cal y arena: mortero.');
H('mortero_ceniza', un(B.CAL), un(B.CENIZA), B.MORTERO, 2, C.BAJO, 5, 'Cal y ceniza: mortero.');
H('ladrillo_arcilla', un(B.ARCILLA), un(B.ARCILLA), B.LADRILLO_BARRO, 4, C.MEDIO, 10, 'La arcilla cocida da ladrillo.');
H('ladrillo_arena', un(B.ARCILLA), un(B.ARENA), B.LADRILLO_BARRO, 3, C.MEDIO, 10, 'Arcilla con arena.');
H('ladrillo_cocido', un(B.LADRILLO_BARRO), un(B.LADRILLO_BARRO), B.LADRILLO_COCIDO, 2, C.MEDIO, 8, 'El adobe se cuece y se vuelve ladrillo rojo (INFERIDO).');
H('arcilla_lodo', un(B.TIERRA_ARCILLOSA), un(B.TIERRA_ARCILLOSA), B.ARCILLA, 1, C.BAJO, 6, 'El lodo seco da arcilla.');
H('arcilla_arena', un(B.ARENA_ARCILLOSA), un(B.ARENA_ARCILLOSA), B.ARCILLA, 1, C.BAJO, 6, 'La arena arcillosa da arcilla.');
H('tierra_pasto', un(B.PASTO), un(B.PASTO), B.TIERRA, 2, C.BAJO, 5, 'El pasto quemado deja la tierra.');
R.push({ id: 'carbon_troncos', da: B.CARBON_VEGETAL, n: 2, pide: [de(TRONCOS, 2, 'troncos (cualquiera)')], horno: { calor: C.MEDIO, seg: 10 }, nota: 'La leña se hace carbón.' });
R.push({ id: 'carbon_tablones', da: B.CARBON_VEGETAL, n: 1, pide: [de(TABLONES, 2, 'tablones (cualquiera)')], horno: { calor: C.MEDIO, seg: 8 }, nota: 'Los tablones se hacen carbón.' });
R.push({ id: 'ceniza_hojas', da: B.CENIZA, n: 1, pide: [de(HOJAS, 2, 'hojas (cualquiera)')], horno: { calor: C.BAJO, seg: 3 }, nota: 'Lo menudo se hace ceniza.' });
R.push({ id: 'ceniza_palos', da: B.CENIZA, n: 1, pide: [un(B.PALO, 2)], horno: { calor: C.BAJO, seg: 3 }, nota: 'Dos palos, ceniza.' });

// Una receta con un id que no existe en esta version se cae sola (no rompe)
export const RECETAS = R.filter(r => r.da != null && r.pide.every(i => i.ids.length && i.ids.every(id => id != null && BLOQUES[id])));

// Cuantas de cada ingrediente hay (un grupo suma todos sus bloques).
const tiene = (inv, ing) => ing.ids.reduce((s, id) => s + (inv[id] || 0), 0);

// ctx (opcional): { horno: bool (hay uno cerca), fuego: { seg, calor } }
// Devuelve cuantas veces se puede hacer; 0 si falta algo.
export function puedeFabricar(inv, r, ctx = null) {
  let veces = Infinity;
  for (const ing of r.pide) veces = Math.min(veces, Math.floor(tiene(inv, ing) / ing.n));
  if (r.usa && !r.usa.some(id => inv[id] > 0)) return 0;
  if (r.horno) {
    if (!ctx || !ctx.horno) return 0;
    if (!(ctx.fuego && ctx.fuego.calor >= r.horno.calor && ctx.fuego.seg >= r.horno.seg) && !combustibleQueSirve(inv, r)) return 0;
  }
  return veces === Infinity ? 0 : veces;
}

// Por que no sale (para la lista): '' si sale.
export function faltaPara(inv, r, ctx = null) {
  if (r.usa && !r.usa.some(id => inv[id] > 0)) return 'Necesitas ' + BLOQUES[r.usa[0]].nombre.toLowerCase();
  if (r.horno && !(ctx && ctx.horno)) return 'Necesitas un horno de barro cerca';
  if (r.horno && !(ctx.fuego && ctx.fuego.calor >= r.horno.calor && ctx.fuego.seg >= r.horno.seg) && !combustibleQueSirve(inv, r))
    return `Falta combustible de calor ${NOMBRE_CALOR[r.horno.calor]}`;
  return '';
}

// El combustible mas barato que da el calor pedido y no es ingrediente que
// haga falta (no se quema el tronco que se va a hacer carbon).
function combustibleQueSirve(inv, r) {
  let mejor = null;
  for (const [ids, calor, seg] of COMBUSTIBLES) {
    if (calor < r.horno.calor) continue;
    for (const id of ids) {
      if (!(inv[id] > 0)) continue;
      const enReceta = r.pide.reduce((s, ing) => s + (ing.ids.includes(id) ? ing.n : 0), 0);
      if (inv[id] - enReceta < 1) continue;
      if (!mejor || calor < mejor.calor || (calor === mejor.calor && seg < mejor.seg)) mejor = { id, calor, seg };
    }
  }
  return mejor;
}

// Gasta los ingredientes (de un grupo, primero lo que mas abunda), el fuego
// si es receta de horno, y suma el producto. Devuelve false si no alcanza.
export function fabricar(inv, r, ctx = null) {
  if (puedeFabricar(inv, r, ctx) < 1) return false;
  if (r.horno) {
    const f = ctx.fuego;
    // Se echa combustible hasta tener el calor y los segundos que pide
    while (!(f.calor >= r.horno.calor && f.seg >= r.horno.seg)) {
      const c = combustibleQueSirve(inv, r);
      if (!c) return false;
      inv[c.id] -= 1;
      if (c.calor !== f.calor) { f.calor = c.calor; f.seg = 0; }   // otro calor: empieza de nuevo
      f.seg += c.seg;
    }
    f.seg -= r.horno.seg;
    if (f.seg <= 0) { f.seg = 0; f.calor = 0; }
  }
  for (const ing of r.pide) {
    let falta = ing.n;
    const orden = [...ing.ids].sort((a, b) => (inv[b] || 0) - (inv[a] || 0));
    for (const id of orden) {
      const usa = Math.min(falta, inv[id] || 0);
      inv[id] = (inv[id] || 0) - usa; falta -= usa;
      if (!falta) break;
    }
  }
  inv[r.da] = (inv[r.da] || 0) + r.n;
  return true;
}
