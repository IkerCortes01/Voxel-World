// =============================================================================
// TABLA DE BLOQUES — version web / movil
// =============================================================================
// Una fila por bloque (es la "tabla BlockInfo[]" que pide docs/PENDIENTES.md
// 1.3 para el motor nativo): anadir un bloque es anadir una fila, no tocar
// siete switches.
//
// Los ids web son compactos (caben en un byte, el chunk pesa la mitad). El
// campo `nativo` es el id de src/BlockType.h del juego de PC: es el puente
// para importar o exportar mundos entre las dos versiones algun dia.
// ⚠️ Los ids web NO se reordenan nunca: un mundo guardado los lleva dentro.
// Lo nuevo va siempre al final.
//
// tex: [arriba, abajo, lados] = capa de la TEXTURE_2D_ARRAY. Desde Movil 1.3
//      se pide por NOMBRE (t('Basalto')): el numero lo pone js/capas.js, que
//      genera tools/generar_atlas_movil13.ps1.
// forma: cubo | cruz | agua | nopal | maguey | caja | cristal | tuna | lava |
//        alga | capa | objeto
// dureza: segundos para romperlo a mano. Infinity = no se rompe.
// herr:  la herramienta que lo rompe mas rapido (pico | hacha | pala).
// nectar: calidad de azucar 0-1 si es fuente de nectar (colibri).
// =============================================================================

import { CAPA } from './capas.js';

const t = n => { const c = CAPA[n]; if (c == null) throw new Error('Falta la textura "' + n + '" en el atlas'); return c; };

export const B = {
  AIRE: 0, PASTO: 1, TIERRA: 2, PIEDRA: 3, ARENA: 4, AGUA: 5,
  PINO: 6, HOJAS_PINO: 7, ENCINO: 8, HOJAS_ENCINO: 9, OYAMEL: 10, HOJAS_OYAMEL: 11,
  TABLONES_PINO: 12, TABLONES_ENCINO: 13, TABLONES_OYAMEL: 14,
  PIEDRA_LABRADA: 15, ARCILLA: 16, CALIZA: 17, TIERRA_ARCILLOSA: 18, ARENA_ARCILLOSA: 19,
  GRAVA: 20, NIEVE: 21, PASTO_CORTO: 22, NOPAL: 23, MAGUEY: 24,
  CEMPASUCHIL: 25, DALIA: 26, NOCHEBUENA: 27, COSMOS: 28,
  TECHO_HOJAS: 29, BIZNAGA: 30, CARBON: 31, AGAVE_AZUL: 32, OCOTE: 33, HOJAS_OCOTE: 34,
  LECHO: 35, PALO: 36,
  // ⭐ Movil 1.3 (lo demas se numera abajo, siempre detras)
  TABLONES_OCOTE: 37,
};

const def = [];
function fila(id, o) {
  def[id] = Object.assign({
    id, nombre: '?', tex: [0, 0, 0], forma: 'cubo', solido: true, opaco: true,
    dureza: 1, nativo: null, suelta: id, nectar: 0, sonido: 'piedra', herr: null,
  }, o);
}
let siguiente = 38;
function nuevo(clave, o) { const id = siguiente++; B[clave] = id; fila(id, o); return id; }
const tx = (a, b = a, c = a) => [t(a), t(b), t(c)];

fila(B.AIRE,   { nombre: 'Aire', solido: false, opaco: false, forma: 'nada', dureza: 0, suelta: null });
fila(B.PASTO,  { nombre: 'Bloque de pasto', tex: [0, 2, 1], dureza: 0.6, nativo: 1, suelta: B.TIERRA, sonido: 'pasto', herr: 'pala' });
fila(B.TIERRA, { nombre: 'Tierra', tex: [2, 2, 2], dureza: 0.5, nativo: 2, sonido: 'tierra', herr: 'pala' });
fila(B.PIEDRA, { nombre: 'Piedra', tex: [3, 3, 3], dureza: 2.2, nativo: 3, suelta: B.PIEDRA_LABRADA, herr: 'pico' });
fila(B.ARENA,  { nombre: 'Arena', tex: [4, 4, 4], dureza: 0.5, nativo: 10, sonido: 'arena', herr: 'pala' });
fila(B.AGUA,   { nombre: 'Agua', tex: [5, 5, 5], forma: 'agua', solido: false, opaco: false, dureza: Infinity, nativo: 7, suelta: null, nivel: 8 });
fila(B.PINO,   { nombre: 'Tronco de pino', tex: [7, 7, 6], dureza: 1.6, nativo: 4, sonido: 'madera', herr: 'hacha' });
fila(B.HOJAS_PINO,   { nombre: 'Hojas de pino', tex: [8, 8, 8], dureza: 0.25, nativo: 12, sonido: 'hojas' });
fila(B.ENCINO, { nombre: 'Tronco de encino', tex: [10, 10, 9], dureza: 2.0, nativo: 5, sonido: 'madera', herr: 'hacha' });
fila(B.HOJAS_ENCINO, { nombre: 'Hojas de encino', tex: [11, 11, 11], dureza: 0.25, nativo: 13, sonido: 'hojas' });
fila(B.OYAMEL, { nombre: 'Tronco de oyamel', tex: [13, 13, 12], dureza: 1.5, nativo: 6, sonido: 'madera', herr: 'hacha' });
fila(B.HOJAS_OYAMEL, { nombre: 'Hojas de oyamel', tex: [14, 14, 14], dureza: 0.25, nativo: 14, sonido: 'hojas' });
fila(B.TABLONES_PINO,   { nombre: 'Tablones de pino', tex: [15, 15, 15], dureza: 1.2, nativo: 17, sonido: 'madera', herr: 'hacha' });
fila(B.TABLONES_ENCINO, { nombre: 'Tablones de encino', tex: [16, 16, 16], dureza: 1.4, nativo: 18, sonido: 'madera', herr: 'hacha' });
fila(B.TABLONES_OYAMEL, { nombre: 'Tablones de oyamel', tex: [17, 17, 17], dureza: 1.1, nativo: 19, sonido: 'madera', herr: 'hacha' });
fila(B.PIEDRA_LABRADA,  { nombre: 'Piedra labrada', tex: [18, 18, 18], dureza: 2.4, nativo: 22, herr: 'pico' });
fila(B.ARCILLA, { nombre: 'Bloque de arcilla', tex: [19, 19, 19], dureza: 0.7, nativo: 24, sonido: 'tierra', herr: 'pala' });
fila(B.CALIZA,  { nombre: 'Piedra caliza', tex: [20, 20, 20], dureza: 1.8, nativo: 25, herr: 'pico' });
fila(B.TIERRA_ARCILLOSA, { nombre: 'Tierra arcillosa (lodo)', tex: [21, 21, 21], dureza: 0.6, nativo: 27, sonido: 'tierra', herr: 'pala' });
fila(B.ARENA_ARCILLOSA,  { nombre: 'Arena arcillosa', tex: [22, 22, 22], dureza: 0.6, nativo: 28, sonido: 'arena', herr: 'pala' });
fila(B.GRAVA,  { nombre: 'Grava', tex: [23, 23, 23], dureza: 0.7, nativo: 11, sonido: 'arena', herr: 'pala' });
fila(B.NIEVE,  { nombre: 'Nieve', tex: [24, 24, 24], dureza: 0.3, nativo: 16, sonido: 'arena', herr: 'pala' });
fila(B.PASTO_CORTO, { nombre: 'Hierba corta', tex: [25, 25, 25], forma: 'cruz', solido: false, opaco: false, dureza: 0.05, nativo: 15, sonido: 'hojas' });
fila(B.NOPAL,  { nombre: 'Nopal de Castilla', tex: [26, 26, 26], forma: 'nopal', solido: true, opaco: false, dureza: 0.4, nativo: 35, sonido: 'hojas' });
fila(B.MAGUEY, { nombre: 'Maguey pulquero', tex: [27, 27, 27], forma: 'maguey', solido: false, opaco: false, dureza: 0.6, nativo: 224, nectar: 1.0, sonido: 'hojas' });
fila(B.CEMPASUCHIL, { nombre: 'Cempasúchil', tex: [28, 28, 28], forma: 'cruz', solido: false, opaco: false, dureza: 0.05, nativo: 239, nectar: 0.35, sonido: 'hojas' });
fila(B.DALIA,       { nombre: 'Dalia', tex: [29, 29, 29], forma: 'cruz', solido: false, opaco: false, dureza: 0.05, nativo: 242, nectar: 0.6, sonido: 'hojas' });
fila(B.NOCHEBUENA,  { nombre: 'Nochebuena', tex: [30, 30, 30], forma: 'cruz', solido: false, opaco: false, dureza: 0.05, nativo: 240, nectar: 0.8, sonido: 'hojas' });
fila(B.COSMOS,      { nombre: 'Cosmos', tex: [31, 31, 31], forma: 'cruz', solido: false, opaco: false, dureza: 0.05, nativo: 241, nectar: 0.4, sonido: 'hojas' });
fila(B.TECHO_HOJAS, { nombre: 'Techo de hojas', tex: [32, 32, 32], dureza: 0.4, nativo: 289, sonido: 'hojas' });
fila(B.BIZNAGA, { nombre: 'Biznaga', tex: [33, 33, 33], forma: 'caja', solido: true, opaco: false, dureza: 0.4, sonido: 'hojas' });
fila(B.CARBON,  { nombre: 'Mineral de carbón', tex: [34, 34, 34], dureza: 2.6, herr: 'pico' });
fila(B.AGAVE_AZUL, { nombre: 'Agave tequilana azul', tex: [35, 35, 35], forma: 'maguey', solido: false, opaco: false, dureza: 0.6, nativo: 225, nectar: 0.9, sonido: 'hojas' });
fila(B.OCOTE,      { nombre: 'Tronco de ocote', tex: [38, 38, 37], dureza: 1.7, nativo: 275, sonido: 'madera', herr: 'hacha' });
// ⭐ 1.3: el ocote (Pinus montezumae) lleva su acicula del PC (antes la del pino de las alturas)
fila(B.HOJAS_OCOTE,{ nombre: 'Acículas de ocote', tex: tx('Hojas de ocote'), dureza: 0.25, nativo: 277, sonido: 'hojas' });
fila(B.LECHO,      { nombre: 'Lecho de roca', tex: [3, 3, 3], dureza: Infinity, suelta: null, nativo: 238 });
// Objetos que no se colocan (forma 'objeto'): se fabrican y sirven en recetas.
fila(B.PALO, { nombre: 'Palo', forma: 'objeto', tex: tx('Palo'), solido: false, opaco: false, dureza: 0, nativo: 227, sonido: 'madera' });
fila(B.TABLONES_OCOTE, { nombre: 'Tablones de ocote', tex: tx('Tablones de ocote'), dureza: 1.3, nativo: 278, sonido: 'madera', herr: 'hacha' });

// =============================================================================
// ⭐ Movil 1.3 — LOS ARBOLES DEL PC (src/BlockType.h, texturas de main.cpp)
// =============================================================================
// Tres bloques por especie: tronco (corte arriba y abajo, corteza a los lados,
// como en el PC), hojas y tablones. `copa` dice como se dibuja el arbol en
// mundo.js (arbol()); `donde` en que bioma crece (mundo.js decorar2).
export const ARBOLES = [
  { k: 'OCOTE_CHINO',   nombre: 'ocote chino',            cient: 'Pinus leiophylla',        nat: [281, 283, null], hojas: 'Hojas de ocote chino',   copa: 'pino',    dureza: 1.6 },
  { k: 'PATULA',        nombre: 'pino patula',            cient: 'Pinus patula',            nat: [297, 299, 300], hojas: 'Hojas de pseudostrobus', copa: 'pino',    dureza: 1.5 },
  { k: 'PINONERO',      nombre: 'pino piñonero',          cient: 'Pinus cembroides',        nat: [301, 303, 304], hojas: 'Hojas de pinonero',      copa: 'redonda', dureza: 1.6 },
  { k: 'ALTURAS',       nombre: 'pino de las alturas',    cient: 'Pinus hartwegii',         nat: [305, 307, 308], hojas: 'Hojas de pino de las alturas', copa: 'pino', dureza: 1.7 },
  { k: 'PSEUDOSTROBUS', nombre: 'pino pseudostrobus',     cient: 'Pinus pseudostrobus',     nat: [309, 311, 312], hojas: 'Hojas de pseudostrobus', copa: 'pino',    dureza: 1.6 },
  { k: 'MEZQUITE',      nombre: 'mezquite',               cient: 'Prosopis laevigata',      nat: [378, 380, 382], hojas: 'Hojas de mezquite',      copa: 'parasol', dureza: 2.2 },
  { k: 'DALBERGIA',     nombre: 'granadillo',             cient: 'Dalbergia granadillo',    nat: [383, 385, 386], hojas: 'Hojas de dalbergia',     copa: 'redonda', dureza: 2.4 },
  { k: 'CAMPECHE',      nombre: 'palo de Campeche',       cient: 'Haematoxylum campechianum', nat: [387, 389, 390], hojas: 'Hojas de campeche',    copa: 'redonda', dureza: 2.3 },
  { k: 'PARKINSONIA',   nombre: 'palo verde',             cient: 'Parkinsonia aculeata',    nat: [399, 401, 402], hojas: 'Hojas de parkinsonia',   copa: 'parasol', dureza: 1.4 },
  { k: 'GUAYACAN',      nombre: 'guayacán',               cient: 'Guaiacum coulteri',       nat: [403, 405, 406], hojas: 'Hojas de guayacan',      copa: 'redonda', dureza: 2.6 },
];
const tronc = { OCOTE_CHINO: 'ocote chino', PATULA: 'patula', PINONERO: 'pinonero', ALTURAS: 'alturas', PSEUDOSTROBUS: 'pseudostrobus', MEZQUITE: 'mezquite', DALBERGIA: 'dalbergia', CAMPECHE: 'campeche', PARKINSONIA: 'parkinsonia', GUAYACAN: 'guayacan' };
for (const a of ARBOLES) {
  const n = tronc[a.k];
  a.tronco = nuevo('TRONCO_' + a.k, { nombre: 'Tronco de ' + a.nombre, tex: tx('Tronco de ' + n + ' dentro', 'Tronco de ' + n + ' dentro', 'Tronco de ' + n), dureza: a.dureza, nativo: a.nat[0], sonido: 'madera', herr: 'hacha', cient: a.cient });
  a.hoja = nuevo('HOJAS_' + a.k, { nombre: 'Hojas de ' + a.nombre, tex: tx(a.hojas), dureza: 0.25, nativo: a.nat[1], sonido: 'hojas' });
  a.tablon = nuevo('TABLONES_' + a.k, { nombre: 'Tablones de ' + a.nombre, tex: tx('Tablones de ' + n), dureza: Math.max(1, a.dureza - 0.4), nativo: a.nat[2], sonido: 'madera', herr: 'hacha' });
}

// =============================================================================
// ⭐ ROCAS, LAVA Y CONSTRUCCION
// =============================================================================
nuevo('BASALTO',  { nombre: 'Basalto', tex: tx('Basalto'), dureza: 2.8, nativo: 407, herr: 'pico' });
// La lava no es solida: se cae dentro. Quema (Barras.h: 25 de vida por segundo)
// y alumbra (luz propia en el shader, banda 3).
nuevo('LAVA',     { nombre: 'Lava', tex: tx('Lava'), forma: 'lava', solido: false, opaco: false, dureza: Infinity, nativo: 23, suelta: null, luz: 1 });
nuevo('OBSIDIANA',{ nombre: 'Pedazo de obsidiana', tex: tx('Obsidiana'), forma: 'cruz', solido: false, opaco: false, dureza: 0.6, nativo: 341, alto: 0.5, herr: 'pico' });
nuevo('GRANIZO',  { nombre: 'Granizo', tex: tx('Granizo'), forma: 'capa', solido: false, opaco: false, dureza: 0.15, nativo: 426, sonido: 'arena', herr: 'pala', alto: 0.19 });
nuevo('VIDRIO',   { nombre: 'Vidrio', tex: tx('Vidrio'), opaco: false, dureza: 0.4, nativo: 234, suelta: null });
nuevo('CORAL',    { nombre: 'Bloque de coral', tex: tx('Coral'), dureza: 1.0, sonido: 'piedra', herr: 'pico' });
nuevo('HORNO',    { nombre: 'Horno de barro', tex: tx('Horno arriba', 'Horno abajo', 'Horno frente'), dureza: 2.0, nativo: 239, sonido: 'piedra', herr: 'pico', taller: 'horno' });
nuevo('HORNO_ENCENDIDO', { nombre: 'Horno de barro (encendido)', tex: tx('Horno arriba', 'Horno abajo', 'Horno encendido'), dureza: 2.0, nativo: 240, sonido: 'piedra', herr: 'pico', taller: 'horno', luz: 0.8 });
nuevo('MESA_REFINERIA', { nombre: 'Mesa de refinería', tex: tx('Mesa arriba', 'Mesa abajo', 'Mesa lado'), dureza: 1.5, nativo: 330, sonido: 'madera', herr: 'hacha', taller: 'mesa' });

// =============================================================================
// ⭐ FRUTOS Y PLANTAS DEL AGUA
// =============================================================================
// La tuna crece encima de una penca (forma 'tuna': un bulto, no un cubo).
nuevo('TUNA_VERDE',    { nombre: 'Tuna verde', tex: tx('Tuna verde'), forma: 'tuna', solido: false, opaco: false, dureza: 0.1, nativo: 40, sonido: 'hojas' });
nuevo('TUNA_AMARILLA', { nombre: 'Tuna amarilla', tex: tx('Tuna amarilla'), forma: 'tuna', solido: false, opaco: false, dureza: 0.1, nativo: 41, sonido: 'hojas' });
nuevo('TUNA_ROJA',     { nombre: 'Tuna roja', tex: tx('Tuna roja'), forma: 'tuna', solido: false, opaco: false, dureza: 0.1, nativo: 42, sonido: 'hojas' });
// El alga vive DENTRO del agua: para nadar y para la fisica cuenta como agua.
nuevo('ALGAS',         { nombre: 'Algas', tex: tx('Algas'), forma: 'alga', solido: false, opaco: false, dureza: 0.05, sonido: 'hojas', nivel: 8 });

// =============================================================================
// ⭐ LOS AGAVES DEL PC (todas las especies con su penca)
// =============================================================================
// roseta: [hojas, largo, elevacion exterior (grados), interior, ancho base, curva de la punta]
// Las proporciones son de la planta real (adulta, a escala del bloque): el
// salmiana y el americana enormes y arqueados, el espadin y el sisal rigidos,
// el potatorum chico y de hoja ancha, el karwinskii en columna. INFERIDO.
export const AGAVES = [
  { k: 'AGAVE_ABISAII',      nombre: 'Agave abisaii',            tex: 'Agave abisaii',      nat: 287, roseta: [14, 1.0, 40, 66, 0.12, 0.2], donde: 'DESIERTO' },
  { k: 'AGAVE_AKTITES',      nombre: 'Agave aktites',            tex: 'Agave aktites',      nat: null, roseta: [12, 0.9, 45, 70, 0.10, 0.1], donde: 'DESIERTO' },
  { k: 'AGAVE_ALBOMARGINATA',nombre: 'Agave albomarginata',      tex: 'Agave albomarginata',nat: 328, roseta: [14, 0.8, 42, 68, 0.10, 0.1], donde: 'MATORRAL' },
  { k: 'AGAVE_AMERICANA',    nombre: 'Agave americana',          tex: 'Agave americana',    nat: 350, roseta: [12, 1.45, 30, 62, 0.16, 0.45], donde: 'PLANICIE' },
  { k: 'AGAVE_CIRIAL',       nombre: 'Maguey cirial',            tex: 'Agave cirial',       nat: 335, roseta: [12, 1.1, 38, 66, 0.12, 0.25], donde: 'MATORRAL' },
  { k: 'AGAVE_CUISHE',       nombre: 'Maguey cuishe',            tex: 'Agave cuishe',       nat: 334, roseta: [14, 1.05, 44, 70, 0.11, 0.15], donde: 'MATORRAL' },
  { k: 'AGAVE_FOURCROYDES',  nombre: 'Henequén',                 tex: 'Agave fourcroydes',  nat: 349, roseta: [18, 1.2, 55, 76, 0.08, 0.0], donde: 'SELVA_SECA' },
  { k: 'AGAVE_KARWINSKII',   nombre: 'Maguey karwinskii',        tex: 'Agave karwinskii',   nat: 332, roseta: [16, 0.75, 35, 60, 0.08, 0.1], tallo: 0.9, donde: 'MATORRAL' },
  { k: 'AGAVE_MADRECUIXE',   nombre: 'Maguey madrecuixe',        tex: 'Agave madrecuixe',   nat: 333, roseta: [14, 0.95, 40, 66, 0.10, 0.15], tallo: 0.5, donde: 'MATORRAL' },
  { k: 'AGAVE_POTATORUM',    nombre: 'Maguey papalomé',          tex: 'Agave potatorum',    nat: 331, roseta: [12, 0.6, 40, 62, 0.16, 0.1], donde: 'MATORRAL' },
  { k: 'AGAVE_TOBAZICHE',    nombre: 'Maguey tobaziche',         tex: 'Agave tobaziche',    nat: 375, roseta: [12, 1.1, 36, 64, 0.13, 0.3], donde: 'MATORRAL' },
  { k: 'MAGUEY_SALMIANA',    nombre: 'Maguey salmiana',          tex: 'Maguey salmiana',    nat: 329, roseta: [12, 1.6, 32, 64, 0.17, 0.4], donde: 'PLANICIE' },
  { k: 'MAGUEY_ESPADIN',     nombre: 'Maguey espadín',           tex: 'Maguey espadin',     nat: 326, roseta: [16, 1.05, 50, 72, 0.09, 0.05], donde: 'MATORRAL' },
  { k: 'MAGUEY_SISAL',       nombre: 'Sisal',                    tex: 'Maguey sisal',       nat: 336, roseta: [18, 1.25, 52, 74, 0.08, 0.0], donde: 'SELVA_SECA' },
];
for (const a of AGAVES) a.id = nuevo(a.k, { nombre: a.nombre, tex: tx(a.tex), forma: 'maguey', solido: false, opaco: false, dureza: 0.6, nativo: a.nat, nectar: 0.85, sonido: 'hojas', roseta: a.roseta, tallo: a.tallo || 0 });

// =============================================================================
// ⭐ LOS MINERALES DEL PC (src/Minerales.h): CRISTALES PEGADOS A LA ROCA
// =============================================================================
// Ocupan la casilla de AIRE junto a la roca y estan agarrados a ella (suelo,
// techo o pared: lo decide el mallado mirando que vecino es roca). Cuanto dan
// (1-10) sale de un hash de la posicion con el mismo reparto que el PC
// (18,17,15,12,10,8,7,6,4,3 de cada 100); el tamano dibujado sale de ahi.
// `abund`: [p, a, b, c, d, cuenca, humedo, sierra, arido] = la funcion
// abundancia() de Minerales.h (trapecio de hondura y factores de terreno).
export const MINERALES = [
  { k: 'CRISTAL_CARBON',     nombre: 'Cristal de carbón',      tex: 'Cristal carbon',     modelo: 0, abund: [1.00, 3, 8, 40, 70, 1.6, 1.4, 0.35, 0.8] },
  { k: 'CRISTAL_HEMATITA',   nombre: 'Cristal de hematita',    tex: 'Cristal hematita',   modelo: 1, abund: [0.70, 2, 10, 45, 80, 1, 1, 1.3, 1.6] },
  { k: 'CRISTAL_MAGNETITA',  nombre: 'Cristal de magnetita',   tex: 'Cristal magnetita',  modelo: 2, abund: [0.45, 25, 45, 1000, 1000, 0.5, 1, 1.8, 1] },
  { k: 'CRISTAL_GOETHITA',   nombre: 'Cristal de goethita',    tex: 'Cristal goethita',   modelo: 3, abund: [0.60, 0, 2, 18, 30, 1, 1.5, 1.2, 0.7] },
  { k: 'CRISTAL_LIMONITA',   nombre: 'Costra de limonita',     tex: 'Cristal limonita',   modelo: 4, abund: [0.65, 0, 0, 8, 16, 1, 2.0, 1, 0.5] },
  { k: 'CRISTAL_PIRITA',     nombre: 'Cristal de pirita',      tex: 'Cristal pirita',     modelo: 5, abund: [0.50, 12, 25, 1000, 1000, 1.1, 1, 1.4, 1] },
  { k: 'CRISTAL_COBRE',      nombre: 'Mineral de cobre',       tex: 'Cristal cobre',      modelo: 0, abund: [0.45, 5, 15, 50, 85, 1, 1, 1.5, 1.3] },
  { k: 'CRISTAL_ZINC',       nombre: 'Mineral de zinc',        tex: 'Cristal zinc',       modelo: 4, abund: [0.35, 15, 30, 90, 140, 1, 1, 1.5, 1] },
  { k: 'CRISTAL_SMITHSONITA',nombre: 'Cristal de smithsonita', tex: 'Cristal smithsonita',modelo: 4, abund: [0.30, 2, 6, 25, 40, 1, 1, 1.2, 1.5] },
  { k: 'CRISTAL_HIERRO',     nombre: 'Mineral de hierro',      tex: 'Cristal hierro',     modelo: 1, abund: [0.50, 5, 15, 60, 110, 1, 1, 1, 1] },
  { k: 'CRISTAL_ESCANDIO',   nombre: 'Mineral de escandio',    tex: 'Cristal escandio',   modelo: 3, abund: [0.07, 40, 60, 1000, 1000, 0.5, 1, 2.0, 1] },
  { k: 'CRISTAL_TITANIO',    nombre: 'Mineral de titanio',     tex: 'Cristal titanio',    modelo: 1, abund: [0.20, 20, 40, 1000, 1000, 1, 1, 1.6, 1] },
  { k: 'CRISTAL_VANADIO',    nombre: 'Mineral de vanadio',     tex: 'Cristal vanadio',    modelo: 3, abund: [0.12, 3, 8, 30, 50, 1, 0.4, 1, 2.2] },
  { k: 'CRISTAL_CROMO',      nombre: 'Mineral de cromo',       tex: 'Cristal cromo',      modelo: 2, abund: [0.14, 50, 70, 1000, 1000, 1, 1, 1.8, 1] },
  { k: 'CRISTAL_MANGANESO',  nombre: 'Mineral de manganeso',   tex: 'Cristal manganeso',  modelo: 0, abund: [0.28, 3, 10, 40, 70, 1.4, 1.3, 1, 1] },
  { k: 'CRISTAL_COBALTO',    nombre: 'Mineral de cobalto',     tex: 'Cristal cobalto',    modelo: 5, abund: [0.11, 35, 55, 1000, 1000, 1, 1, 1.6, 1] },
  { k: 'CRISTAL_NIQUEL',     nombre: 'Mineral de níquel',      tex: 'Cristal niquel',     modelo: 5, abund: [0.13, 45, 65, 1000, 1000, 1, 1, 1.7, 1] },
];
for (let i = 0; i < MINERALES.length; i++) {
  const m = MINERALES[i];
  m.id = nuevo(m.k, { nombre: m.nombre, tex: tx(m.tex), forma: 'cristal', solido: false, opaco: false, dureza: 1.2, sonido: 'piedra', herr: 'pico', mineral: i, modelo: m.modelo });
}

// =============================================================================
// ⭐ EL AGUA QUE CORRE: SIETE NIVELES (1 = una lamina, 7 = casi llena)
// =============================================================================
// El agua de siempre (B.AGUA) es la fuente, nivel 8. Al quitar un bloque junto
// al agua, esta se derrama por niveles (mundo.js: agua que fluye, a 5 pasos
// por segundo y con tope de celdas por paso: barato en el telefono).
for (let n = 1; n <= 7; n++) nuevo('AGUA_' + n, { nombre: 'Agua', tex: [5, 5, 5], forma: 'agua', solido: false, opaco: false, dureza: Infinity, nativo: 7, suelta: null, nivel: n });

// =============================================================================
// ⭐ OBJETOS (no se colocan): herramientas, lingotes y materiales del PC
// =============================================================================
// herramienta: { tipo, rapidez } — rompe `rapidez` veces mas rapido lo de su
// tipo (Minerales.h: sin pico, 6 veces mas lento; aqui la mano es la base de
// siempre y la herramienta acelera). ESTIMADO-MOVIL.
const obj = (clave, nombre, tex, nat, extra = {}) => nuevo(clave, Object.assign({ nombre, forma: 'objeto', tex: tx(tex), solido: false, opaco: false, dureza: 0, nativo: nat, sonido: 'madera' }, extra));
obj('HACHA_PIEDRA', 'Hacha de piedra', 'Hacha de piedra', 237, { herramienta: { tipo: 'hacha', rapidez: 2.0 } });
obj('PICO_PIEDRA', 'Pico de piedra', 'Pico de piedra', 242, { herramienta: { tipo: 'pico', rapidez: 2.0 } });
obj('PALA_PIEDRA', 'Pala de piedra', 'Pala de piedra', 343, { herramienta: { tipo: 'pala', rapidez: 2.0 } });
obj('MARTILLO_PIEDRA', 'Martillo de piedra', 'Martillo de piedra', 241, { herramienta: { tipo: 'pico', rapidez: 1.6 } });
obj('LANZA_PIEDRA', 'Lanza de piedra', 'Lanza de piedra', 344);
obj('HACHA_COBRE', 'Hacha de cobre', 'Hacha de cobre', 391, { herramienta: { tipo: 'hacha', rapidez: 3.0 } });
obj('PICO_COBRE', 'Pico de cobre', 'Pico de cobre', 392, { herramienta: { tipo: 'pico', rapidez: 3.0 } });
obj('PICO_HIERRO', 'Pico de hierro', 'Pico de hierro', 414, { herramienta: { tipo: 'pico', rapidez: 4.5 } });
obj('PEDERNAL', 'Pedernal', 'Pedernal', 68, { sonido: 'piedra' });
obj('PEDERNAL_AFILADO', 'Pedernal afilado', 'Pedernal afilado', 243, { sonido: 'piedra' });
obj('OBSIDIANA_AFILADA', 'Obsidiana afilada', 'Obsidiana afilada', 342, { sonido: 'piedra' });
obj('DAGA_OBSIDIANA', 'Daga de obsidiana', 'Daga de obsidiana', 345, { sonido: 'piedra' });
obj('LINGOTE_HIERRO', 'Lingote de hierro', 'Lingote de hierro', 369, { sonido: 'piedra' });
obj('LINGOTE_COBRE', 'Lingote de cobre', 'Lingote de cobre', 366, { sonido: 'piedra' });
obj('LINGOTE_ZINC', 'Lingote de zinc', 'Lingote de zinc', 367, { sonido: 'piedra' });
obj('LINGOTE_LATON', 'Lingote de latón', 'Lingote de laton', 368, { sonido: 'piedra' });
obj('LINGOTE_ACERO', 'Lingote de acero', 'Lingote de acero', 370, { sonido: 'piedra' });
obj('CARBON_VEGETAL', 'Carbón', 'Carbon', 229, { sonido: 'piedra' });
obj('LADRILLO_BARRO', 'Ladrillo de barro', 'Ladrillo de barro', 374, { sonido: 'tierra' });
obj('LADRILLO_COCIDO', 'Ladrillo cocido', 'Ladrillo cocido', 233, { sonido: 'piedra' });
obj('HOJA', 'Hoja', 'Hoja de arbol', 425, { sonido: 'hojas' });
obj('PINA_PINO', 'Piña de pino', 'Pina de pino', 348);
obj('HILO_IXTLE', 'Hilo de ixtle', 'Hilo de ixtle', 236, { sonido: 'hojas' });
obj('CAL', 'Cal', 'Cal', 371, { sonido: 'arena' });
obj('CENIZA', 'Ceniza', 'Ceniza', 372, { sonido: 'arena' });
obj('MORTERO', 'Mortero', 'Mortero', 373, { sonido: 'tierra' });
obj('PEDAZO_PIEDRA', 'Pedazo de piedra', 'Pedazo de piedra', 66, { sonido: 'piedra' });

export const BLOQUES = def;
export const N_BLOQUES = def.length;
if (N_BLOQUES > 256) throw new Error('Mas de 256 bloques: el chunk guarda un byte por celda');

// Tablas planas para los bucles calientes (mallado, colision, raycast).
export const OPACO  = new Uint8Array(256);
export const SOLIDO = new Uint8Array(256);
export const FORMA  = new Array(256).fill('nada');
export const APUNTABLE = new Uint8Array(256);   // el rayo se detiene en el
export const AGUA   = new Uint8Array(256);       // cuenta como agua (fisica, nado, peces)
export const NIVEL  = new Uint8Array(256);       // nivel del agua 1-8 (0 = no es agua)
export const HOJA   = new Uint8Array(256);       // follaje de arbol
for (const d of def) {
  if (!d) continue;
  OPACO[d.id] = d.opaco ? 1 : 0;
  SOLIDO[d.id] = d.solido ? 1 : 0;
  FORMA[d.id] = d.forma;
  AGUA[d.id] = d.nivel ? 1 : 0;
  NIVEL[d.id] = d.nivel || 0;
  APUNTABLE[d.id] = (d.id !== B.AIRE && !(d.forma === 'agua') && d.forma !== 'lava') ? 1 : 0;
}
for (const id of [B.HOJAS_PINO, B.HOJAS_ENCINO, B.HOJAS_OYAMEL, B.HOJAS_OCOTE, ...ARBOLES.map(a => a.hoja)]) HOJA[id] = 1;

export const esAgua = id => AGUA[id] === 1;
export const esHoja = id => HOJA[id] === 1 || id === B.TECHO_HOJAS;
const TRONCO = new Uint8Array(256);
for (const id of [B.PINO, B.ENCINO, B.OYAMEL, B.OCOTE, ...ARBOLES.map(a => a.tronco)]) TRONCO[id] = 1;
export const esTronco = id => TRONCO[id] === 1;
export const esFlor = id => def[id] && def[id].nectar > 0;
export const esPlantaSuelo = id => id === B.PASTO_CORTO || id === B.CEMPASUCHIL || id === B.DALIA || id === B.NOCHEBUENA || id === B.COSMOS;
export const esMineral = id => def[id] && def[id].mineral != null;
export const esObjeto = id => def[id] && def[id].forma === 'objeto';

// Lo que se puede tener en la mano en modo creativo, en orden de paleta.
export const PALETA = [
  B.PASTO, B.TIERRA, B.PIEDRA, B.PIEDRA_LABRADA, B.ARENA, B.GRAVA, B.ARCILLA, B.CALIZA,
  B.TIERRA_ARCILLOSA, B.ARENA_ARCILLOSA, B.NIEVE, B.GRANIZO, B.BASALTO, B.CORAL, B.VIDRIO,
  B.PINO, B.ENCINO, B.OYAMEL, B.OCOTE, ...ARBOLES.map(a => a.tronco),
  B.TABLONES_PINO, B.TABLONES_ENCINO, B.TABLONES_OYAMEL, B.TABLONES_OCOTE, ...ARBOLES.map(a => a.tablon),
  B.HOJAS_PINO, B.HOJAS_ENCINO, B.HOJAS_OYAMEL, B.HOJAS_OCOTE, ...ARBOLES.map(a => a.hoja), B.TECHO_HOJAS,
  B.NOPAL, B.TUNA_VERDE, B.TUNA_AMARILLA, B.TUNA_ROJA, B.BIZNAGA, B.MAGUEY, B.AGAVE_AZUL, ...AGAVES.map(a => a.id),
  B.PASTO_CORTO, B.CEMPASUCHIL, B.DALIA, B.NOCHEBUENA, B.COSMOS, B.ALGAS,
  ...MINERALES.map(m => m.id), B.OBSIDIANA, B.CARBON,
  B.HORNO, B.HORNO_ENCENDIDO, B.MESA_REFINERIA,
  B.PALO, B.HACHA_PIEDRA, B.PICO_PIEDRA, B.PALA_PIEDRA, B.MARTILLO_PIEDRA, B.LANZA_PIEDRA, B.HACHA_COBRE, B.PICO_COBRE, B.PICO_HIERRO,
  B.PEDERNAL, B.PEDERNAL_AFILADO, B.OBSIDIANA_AFILADA, B.DAGA_OBSIDIANA,
  B.LINGOTE_HIERRO, B.LINGOTE_COBRE, B.LINGOTE_ZINC, B.LINGOTE_LATON, B.LINGOTE_ACERO, B.CARBON_VEGETAL,
  B.LADRILLO_BARRO, B.LADRILLO_COCIDO, B.HOJA, B.PINA_PINO, B.HILO_IXTLE, B.CAL, B.CENIZA, B.MORTERO, B.PEDAZO_PIEDRA,
];
