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
//
// tex: [arriba, abajo, lados] = capa de jugar/texturas/atlas.png
//      (el orden lo fija tools/generar_atlas_movil.ps1).
// forma: cubo | cruz | agua | nopal | maguey | caja
// dureza: segundos para romperlo a mano. Infinity = no se rompe.
// nectar: calidad de azucar 0-1 si es fuente de nectar (colibri).
// =============================================================================

export const B = {
  AIRE: 0, PASTO: 1, TIERRA: 2, PIEDRA: 3, ARENA: 4, AGUA: 5,
  PINO: 6, HOJAS_PINO: 7, ENCINO: 8, HOJAS_ENCINO: 9, OYAMEL: 10, HOJAS_OYAMEL: 11,
  TABLONES_PINO: 12, TABLONES_ENCINO: 13, TABLONES_OYAMEL: 14,
  PIEDRA_LABRADA: 15, ARCILLA: 16, CALIZA: 17, TIERRA_ARCILLOSA: 18, ARENA_ARCILLOSA: 19,
  GRAVA: 20, NIEVE: 21, PASTO_CORTO: 22, NOPAL: 23, MAGUEY: 24,
  CEMPASUCHIL: 25, DALIA: 26, NOCHEBUENA: 27, COSMOS: 28,
  TECHO_HOJAS: 29, BIZNAGA: 30, CARBON: 31, AGAVE_AZUL: 32, OCOTE: 33, HOJAS_OCOTE: 34,
  LECHO: 35, PALO: 36,
};

const def = [];
function fila(id, o) {
  def[id] = Object.assign({
    id, nombre: '?', tex: [0, 0, 0], forma: 'cubo', solido: true, opaco: true,
    dureza: 1, nativo: null, suelta: id, nectar: 0, sonido: 'piedra',
  }, o);
}

fila(B.AIRE,   { nombre: 'Aire', solido: false, opaco: false, forma: 'nada', dureza: 0, suelta: null });
fila(B.PASTO,  { nombre: 'Bloque de pasto', tex: [0, 2, 1], dureza: 0.6, nativo: 1, suelta: B.TIERRA, sonido: 'pasto' });
fila(B.TIERRA, { nombre: 'Tierra', tex: [2, 2, 2], dureza: 0.5, nativo: 2, sonido: 'tierra' });
fila(B.PIEDRA, { nombre: 'Piedra', tex: [3, 3, 3], dureza: 2.2, nativo: 3, suelta: B.PIEDRA_LABRADA });
fila(B.ARENA,  { nombre: 'Arena', tex: [4, 4, 4], dureza: 0.5, nativo: 10, sonido: 'arena' });
fila(B.AGUA,   { nombre: 'Agua', tex: [5, 5, 5], forma: 'agua', solido: false, opaco: false, dureza: Infinity, nativo: 7, suelta: null });
fila(B.PINO,   { nombre: 'Tronco de pino', tex: [7, 7, 6], dureza: 1.6, nativo: 4, sonido: 'madera' });
fila(B.HOJAS_PINO,   { nombre: 'Hojas de pino', tex: [8, 8, 8], dureza: 0.25, nativo: 12, sonido: 'hojas' });
fila(B.ENCINO, { nombre: 'Tronco de encino', tex: [10, 10, 9], dureza: 2.0, nativo: 5, sonido: 'madera' });
fila(B.HOJAS_ENCINO, { nombre: 'Hojas de encino', tex: [11, 11, 11], dureza: 0.25, nativo: 13, sonido: 'hojas' });
fila(B.OYAMEL, { nombre: 'Tronco de oyamel', tex: [13, 13, 12], dureza: 1.5, nativo: 6, sonido: 'madera' });
fila(B.HOJAS_OYAMEL, { nombre: 'Hojas de oyamel', tex: [14, 14, 14], dureza: 0.25, nativo: 14, sonido: 'hojas' });
fila(B.TABLONES_PINO,   { nombre: 'Tablones de pino', tex: [15, 15, 15], dureza: 1.2, nativo: 17, sonido: 'madera' });
fila(B.TABLONES_ENCINO, { nombre: 'Tablones de encino', tex: [16, 16, 16], dureza: 1.4, nativo: 18, sonido: 'madera' });
fila(B.TABLONES_OYAMEL, { nombre: 'Tablones de oyamel', tex: [17, 17, 17], dureza: 1.1, nativo: 19, sonido: 'madera' });
fila(B.PIEDRA_LABRADA,  { nombre: 'Piedra labrada', tex: [18, 18, 18], dureza: 2.4, nativo: 22 });
fila(B.ARCILLA, { nombre: 'Bloque de arcilla', tex: [19, 19, 19], dureza: 0.7, nativo: 24, sonido: 'tierra' });
fila(B.CALIZA,  { nombre: 'Piedra caliza', tex: [20, 20, 20], dureza: 1.8, nativo: 25 });
fila(B.TIERRA_ARCILLOSA, { nombre: 'Tierra arcillosa (lodo)', tex: [21, 21, 21], dureza: 0.6, nativo: 27, sonido: 'tierra' });
fila(B.ARENA_ARCILLOSA,  { nombre: 'Arena arcillosa', tex: [22, 22, 22], dureza: 0.6, nativo: 28, sonido: 'arena' });
fila(B.GRAVA,  { nombre: 'Grava', tex: [23, 23, 23], dureza: 0.7, nativo: 11, sonido: 'arena' });
fila(B.NIEVE,  { nombre: 'Nieve', tex: [24, 24, 24], dureza: 0.3, nativo: 16, sonido: 'arena' });
fila(B.PASTO_CORTO, { nombre: 'Hierba corta', tex: [25, 25, 25], forma: 'cruz', solido: false, opaco: false, dureza: 0.05, nativo: 15, sonido: 'hojas' });
fila(B.NOPAL,  { nombre: 'Nopal de Castilla', tex: [26, 26, 26], forma: 'nopal', solido: true, opaco: false, dureza: 0.4, nativo: 35, sonido: 'hojas' });
fila(B.MAGUEY, { nombre: 'Maguey pulquero', tex: [27, 27, 27], forma: 'maguey', solido: false, opaco: false, dureza: 0.6, nativo: 224, nectar: 1.0, sonido: 'hojas' });
fila(B.CEMPASUCHIL, { nombre: 'Cempasúchil', tex: [28, 28, 28], forma: 'cruz', solido: false, opaco: false, dureza: 0.05, nativo: 239, nectar: 0.35, sonido: 'hojas' });
fila(B.DALIA,       { nombre: 'Dalia', tex: [29, 29, 29], forma: 'cruz', solido: false, opaco: false, dureza: 0.05, nativo: 242, nectar: 0.6, sonido: 'hojas' });
fila(B.NOCHEBUENA,  { nombre: 'Nochebuena', tex: [30, 30, 30], forma: 'cruz', solido: false, opaco: false, dureza: 0.05, nativo: 240, nectar: 0.8, sonido: 'hojas' });
fila(B.COSMOS,      { nombre: 'Cosmos', tex: [31, 31, 31], forma: 'cruz', solido: false, opaco: false, dureza: 0.05, nativo: 241, nectar: 0.4, sonido: 'hojas' });
fila(B.TECHO_HOJAS, { nombre: 'Techo de hojas', tex: [32, 32, 32], dureza: 0.4, nativo: 191, sonido: 'hojas' });
fila(B.BIZNAGA, { nombre: 'Biznaga', tex: [33, 33, 33], forma: 'caja', solido: true, opaco: false, dureza: 0.4, sonido: 'hojas' });
fila(B.CARBON,  { nombre: 'Mineral de carbón', tex: [34, 34, 34], dureza: 2.6 });
fila(B.AGAVE_AZUL, { nombre: 'Agave tequilana azul', tex: [35, 35, 35], forma: 'maguey', solido: false, opaco: false, dureza: 0.6, nativo: 225, nectar: 0.9, sonido: 'hojas' });
fila(B.OCOTE,      { nombre: 'Tronco de ocote', tex: [38, 38, 37], dureza: 1.7, sonido: 'madera' });
fila(B.HOJAS_OCOTE,{ nombre: 'Acículas de ocote', tex: [36, 36, 36], dureza: 0.25, sonido: 'hojas' });
fila(B.LECHO,      { nombre: 'Lecho de roca', tex: [3, 3, 3], dureza: Infinity, suelta: null });
// Objetos que no se colocan (forma 'objeto'): se fabrican y sirven en recetas.
// Su icono es un dibujo propio (el atlas solo tiene caras de bloque).
fila(B.PALO, { nombre: 'Palo', forma: 'objeto', solido: false, opaco: false, dureza: 0, nativo: 129, sonido: 'madera',
  icono: 'data:image/svg+xml,' + encodeURIComponent('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 16 16" shape-rendering="crispEdges"><path fill="#3b2a17" d="M12 2h2v2h-2zM10 4h2v2h-2zM8 6h2v2H8zM6 8h2v2H6zM4 10h2v2H4zM2 12h2v2H2z"/><path fill="#8a6234" d="M13 2h1v1h-1zM11 4h1v1h-1zM9 6h1v1H9zM7 8h1v1H7zM5 10h1v1H5zM3 12h1v1H3z"/></svg>') });

export const BLOQUES = def;
export const N_BLOQUES = def.length;

// Tablas planas para los bucles calientes (mallado, colision, raycast).
export const OPACO  = new Uint8Array(256);
export const SOLIDO = new Uint8Array(256);
export const FORMA  = new Array(256).fill('nada');
export const APUNTABLE = new Uint8Array(256);   // el rayo se detiene en el
for (const d of def) {
  if (!d) continue;
  OPACO[d.id] = d.opaco ? 1 : 0;
  SOLIDO[d.id] = d.solido ? 1 : 0;
  FORMA[d.id] = d.forma;
  APUNTABLE[d.id] = (d.id !== B.AIRE && d.id !== B.AGUA) ? 1 : 0;
}

export const esHoja = id => id === B.HOJAS_PINO || id === B.HOJAS_ENCINO || id === B.HOJAS_OYAMEL || id === B.HOJAS_OCOTE || id === B.TECHO_HOJAS;
export const esFlor = id => def[id] && def[id].nectar > 0;
export const esPlantaSuelo = id => id === B.PASTO_CORTO || id === B.CEMPASUCHIL || id === B.DALIA || id === B.NOCHEBUENA || id === B.COSMOS;

// Lo que se puede tener en la mano en modo creativo, en orden de paleta.
export const PALETA = [
  B.PASTO, B.TIERRA, B.PIEDRA, B.PIEDRA_LABRADA, B.ARENA, B.GRAVA, B.ARCILLA, B.CALIZA,
  B.TIERRA_ARCILLOSA, B.ARENA_ARCILLOSA, B.NIEVE, B.CARBON,
  B.PINO, B.ENCINO, B.OYAMEL, B.OCOTE, B.TABLONES_PINO, B.TABLONES_ENCINO, B.TABLONES_OYAMEL,
  B.HOJAS_PINO, B.HOJAS_ENCINO, B.HOJAS_OYAMEL, B.HOJAS_OCOTE, B.TECHO_HOJAS,
  B.NOPAL, B.MAGUEY, B.AGAVE_AZUL, B.BIZNAGA, B.PASTO_CORTO,
  B.CEMPASUCHIL, B.DALIA, B.NOCHEBUENA, B.COSMOS,
];
