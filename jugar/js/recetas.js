// =============================================================================
// RECETARIO — crafteo para pantalla tactil
// =============================================================================
// En el juego de PC se craftea en una rejilla 3x3 (CraftingSystem en
// src/main.cpp). En el telefono arrastrar piezas a casillas pequenas es
// torpe, asi que aqui las mismas recetas se muestran como LISTA: se ve que
// pide cada una, cuantas puedes hacer, y un toque fabrica.
//
// Solo estan las recetas del juego de PC cuyos ingredientes existen en esta
// version (mismas cantidades). Un ingrediente puede ser un GRUPO: "cualquier
// hoja" vale como en la receta nativa del techo, que acepta las cuatro hojas.
// Pendientes (sus materiales aun no estan aqui): hilo de ixtle, hachas,
// picos, palas, martillos, horno de barro, refineria, vidrio, tablones de
// ocote.
// =============================================================================

import { B } from './bloques.js';

const HOJAS = [B.HOJAS_PINO, B.HOJAS_ENCINO, B.HOJAS_OYAMEL, B.HOJAS_OCOTE];

// pide: [{ ids: [bloques que valen], n: cuantos }]
export const RECETAS = [
  { id: 'tablones_pino',   da: B.TABLONES_PINO,   n: 6, pide: [{ ids: [B.PINO], n: 1 }],   nota: 'Un tronco da seis tablones.' },
  { id: 'tablones_encino', da: B.TABLONES_ENCINO, n: 6, pide: [{ ids: [B.ENCINO], n: 1 }], nota: 'Un tronco da seis tablones.' },
  { id: 'tablones_oyamel', da: B.TABLONES_OYAMEL, n: 6, pide: [{ ids: [B.OYAMEL], n: 1 }], nota: 'Un tronco da seis tablones.' },
  { id: 'palos_pino',   da: B.PALO, n: 8, pide: [{ ids: [B.TABLONES_PINO], n: 2 }],   nota: 'Dos tablones, uno sobre otro, dan ocho palos.' },
  { id: 'palos_encino', da: B.PALO, n: 8, pide: [{ ids: [B.TABLONES_ENCINO], n: 2 }], nota: 'Dos tablones, uno sobre otro, dan ocho palos.' },
  { id: 'palos_oyamel', da: B.PALO, n: 8, pide: [{ ids: [B.TABLONES_OYAMEL], n: 2 }], nota: 'Dos tablones, uno sobre otro, dan ocho palos.' },
  { id: 'techo_hojas', da: B.TECHO_HOJAS, n: 8, pide: [{ ids: HOJAS, n: 2, grupo: 'hojas (cualquiera)' }, { ids: [B.PALO], n: 2 }],
    nota: 'Las ramas hacen la retícula y el follaje se teje encima: una enramada.' },
  { id: 'pasto', da: B.PASTO, n: 1, pide: [{ ids: [B.TIERRA], n: 4 }], nota: 'Cuatro de tierra dan un bloque de pasto.' },
];

// Cuantas de cada ingrediente hay (un grupo suma todos sus bloques).
const tiene = (inv, ing) => ing.ids.reduce((s, id) => s + (inv[id] || 0), 0);

// Cuantas veces se puede hacer la receta con lo que hay.
export function puedeFabricar(inv, r) {
  let veces = Infinity;
  for (const ing of r.pide) veces = Math.min(veces, Math.floor(tiene(inv, ing) / ing.n));
  return veces === Infinity ? 0 : veces;
}

// Gasta los ingredientes (de un grupo, primero lo que mas abunda) y suma el
// producto. Devuelve false si no alcanza.
export function fabricar(inv, r) {
  if (puedeFabricar(inv, r) < 1) return false;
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
