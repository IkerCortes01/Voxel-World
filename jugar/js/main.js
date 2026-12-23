// =============================================================================
// VOXEL WORLD — version web / movil
// =============================================================================
// Orquesta: menu, mundos guardados (localStorage), carga de chunks con
// presupuesto de tiempo por frame, ciclo dia/noche (1 dia = 24 min reales,
// como el motor nativo), interaccion con bloques y fauna, HUD tactil.
// =============================================================================

import { Mundo, CX, CZ, H, NOMBRE_BIOMA, AGUA_HZ, BIOMA } from './mundo.js';
import { mallar, cantidadCristal } from './malla.js';
import { Render } from './render.js';
import { Jugador, lanzarRayo, FISICA } from './jugador.js';
import { Controles } from './controles.js';
import { B, BLOQUES, PALETA, SOLIDO, FORMA, OPACO, AGUA } from './bloques.js';
import { semillaANumero } from './ruido.js';
import { Fauna, DEF } from './fauna/fauna.js';
import { contornoBloque } from './fauna/cuerpo.js';
import { Audio } from './audio.js';
import { Barras, CAUSAS, BARRAS, aireDelLugar } from './barras.js';
import { RECETAS, puedeFabricar, fabricar, faltaPara, NOMBRE_CALOR } from './recetas.js';
import { HOJAS, TILE, COLUMNAS } from './capas.js';
import { Clima, Precipitacion, ambiente } from './clima.js';

// ⭐ Movil 1.2 (2026-12-22): colibries con vida (duermen, mueren, anidan), garganta rubi y berilo,
// pecari de labios blancos, colores de los atlas del PC y follaje que no se ve como cubos.
const VERSION = '1.3.0-movil';
const $ = id => document.getElementById(id);
const params = new URLSearchParams(location.search);
const PRUEBA = params.has('prueba');

// ------------------------------------------------------------------ errores
function mostrarError(msg) {
  const e = $('error');
  e.hidden = false;
  e.textContent = 'Error: ' + msg;
  document.title = 'ERROR ' + msg;
}
addEventListener('error', ev => mostrarError(ev.message + (ev.filename ? ' (' + ev.filename.split('/').pop() + ':' + ev.lineno + ')' : '')));
addEventListener('unhandledrejection', ev => mostrarError(ev.reason?.message || String(ev.reason)));

// ------------------------------------------------------------------ opciones
const esTactil = matchMedia('(pointer: coarse)').matches || 'ontouchstart' in window || new URLSearchParams(location.search).has('tactil');
document.body.classList.toggle('tactil', esTactil);
const OP_DEF = { distancia: esTactil ? 4 : 6, calidad: esTactil ? 0.75 : 1, sensibilidad: 1, invertirY: false, autoSalto: true, fov: 72, fps: false, vibrar: true, volumen: 0.6 };
const leer = (k, d) => { try { const v = JSON.parse(localStorage.getItem(k)); return v ?? d; } catch { return d; } };
const escribir = (k, v) => { try { localStorage.setItem(k, JSON.stringify(v)); return true; } catch { return false; } };
const op = Object.assign({}, OP_DEF, leer('vwm.opciones', {}));
if (PRUEBA) { op.distancia = +(params.get('dist') || 3); }

// ------------------------------------------------------------------ almacen
const Almacen = {
  lista: () => leer('vwm.mundos', []),
  guardarLista: l => escribir('vwm.mundos', l),
  cargar: id => leer('vwm.mundo.' + id, null),
  guardar: (id, d) => escribir('vwm.mundo.' + id, d),
  borrar(id) { localStorage.removeItem('vwm.mundo.' + id); this.guardarLista(this.lista().filter(m => m.id !== id)); },
};

// ------------------------------------------------------------------ estado
const lienzo = $('lienzo');
let render = null;
const audio = new Audio();
const ctrl = new Controles(lienzo, $('capa-tactil'), op);
let J = null;                     // partida en curso
let atlasListo = null;

async function iniciarRender() {
  if (render) return render;
  render = new Render(lienzo);
  render.escala = op.calidad;
  atlasListo = render.cargarAtlas(HOJAS, TILE, COLUMNAS);
  await atlasListo;
  return render;
}

// Desplazamientos de chunk ordenados por distancia (espiral)
function desplazamientos(R) {
  const o = [];
  for (let dz = -R; dz <= R; dz++) for (let dx = -R; dx <= R; dx++) if (dx * dx + dz * dz <= R * R + R) o.push([dx, dz, dx * dx + dz * dz]);
  return o.sort((a, b) => a[2] - b[2]);
}

// ==================================================================== PARTIDA
async function empezar(meta) {
  $('menu').hidden = true;
  $('cargando').hidden = false;
  $('carga-texto').textContent = 'Preparando el motor…';
  await iniciarRender();
  const guardado = Almacen.cargar(meta.id);
  // ⭐ 1.3: los mundos de antes (sin meta.gen) se siguen generando con gen 1, identicos.
  const mundo = new Mundo(meta.semillaNum, guardado?.mods || {}, meta.gen ?? 1);
  if (guardado?.rebrotes) mundo.rebrotes = guardado.rebrotes;
  if (guardado?.nectar) mundo.nectar = new Map(guardado.nectar);

  let pos;
  if (guardado?.jugador) pos = guardado.jugador.pos;
  else { const s = mundo.puntoSeguro(meta.inicio?.[0] ?? 0, meta.inicio?.[1] ?? 0); pos = [s.x, s.y, s.z]; }
  const jugador = new Jugador(pos[0], pos[1], pos[2]);
  if (guardado?.jugador) { jugador.yaw = guardado.jugador.yaw; jugador.pitch = guardado.jugador.pitch; jugador.volando = !!guardado.jugador.volando; }

  $('carga-texto').textContent = 'Despertando a la fauna…';
  // PEDIDO (Movil 1.2): las especies nuevas son JSON nuevos; el motor es el mismo.
  const fauna = await Fauna.cargar(mundo, ['ia/pecari.json', 'ia/pecari_labios.json', 'ia/colibri.json', 'ia/colibri_garganta_rubi.json', 'ia/colibri_berilo.json']);

  J = {
    meta, mundo, jugador, fauna,
    creativo: meta.modo === 'creativo',
    horaAbs: guardado?.horaAbs ?? 8,
    inv: guardado?.inv || {},
    hotbar: guardado?.hotbar || (meta.modo === 'creativo' ? [B.PASTO, B.PIEDRA_LABRADA, B.TABLONES_PINO, B.PINO, B.HOJAS_ENCINO, B.NOPAL, B.MAGUEY, B.NOCHEBUENA, B.CEMPASUCHIL] : [0, 0, 0, 0, 0, 0, 0, 0, 0]),
    sel: guardado?.sel || 0,
    barras: new Barras(guardado?.barras),     // vida, resistencia y energia (Barras.h)
    spawn: guardado?.spawn || null,           // donde se despierta al desmayarse
    rompiendo: null, pausado: false, observado: null,
    tGuardado: 0, tHud: 0, tRebrote: 0, tDescarga: 0, t: 0, fps: 60, pasoAnt: 0,
    offsets: desplazamientos(op.distancia), offsetsGen: desplazamientos(op.distancia + 1),
  };
  mundo.alCambiar = null;

  // Carga inicial: chunks alrededor antes de soltar al jugador
  const total = J.offsetsGen.length;
  let hechos = 0;
  const pcx = Math.floor(pos[0] / CX), pcz = Math.floor(pos[2] / CZ);
  for (const [dx, dz] of J.offsetsGen) {
    if (!mundo.chunk(pcx + dx, pcz + dz)) mundo.generar(pcx + dx, pcz + dz);
    hechos++;
    if (hechos % 6 === 0) { $('carga-barra').value = 100 * hechos / total * 0.7; $('carga-texto').textContent = `Generando el mundo… ${Math.round(100 * hechos / total)} %`; await new Promise(r => setTimeout(r, 0)); }
  }
  for (const [dx, dz] of J.offsets) {
    const c = mundo.chunk(pcx + dx, pcz + dz);
    if (c && c.sucio) { render.subir(c, mallar(mundo, c)); c.sucio = false; }
  }
  $('carga-barra').value = 100;
  if (!guardado?.jugador) {
    // de pie sobre el suelo real (puede haber un arbol encima del terreno)
    let y = H - 1;
    const bx = Math.floor(pos[0]), bz = Math.floor(pos[2]);
    while (y > 0 && !SOLIDO[mundo.get(bx, y - 1, bz)]) y--;
    jugador.pos[1] = y + 0.01;
  }
  if (!J.spawn) J.spawn = [...jugador.pos];
  $('cargando').hidden = true;
  $('hud').hidden = false;
  document.body.classList.add('jugando');
  document.body.classList.toggle('creativo', J.creativo);
  ctrl.activo = true;
  pintarHotbar();
  aviso(J.creativo ? 'Modo creativo: bloques infinitos y vuelo' : 'Supervivencia: rompe bloques para juntarlos');
  meta.jugado = Date.now();
  const l = Almacen.lista().map(m => m.id === meta.id ? meta : m); Almacen.guardarLista(l);
  if (PRUEBA) window.VW = { J, render, mundo, fauna, simular };
}

function guardar(silencioso) {
  if (!J) return;
  const p = J.jugador;
  const ok = Almacen.guardar(J.meta.id, {
    v: 1, version: VERSION,
    mods: J.mundo.mods, rebrotes: J.mundo.rebrotes, nectar: [...J.mundo.nectar.entries()].slice(-400),
    jugador: { pos: p.pos, yaw: p.yaw, pitch: p.pitch, volando: p.volando },
    horaAbs: J.horaAbs, inv: J.inv, hotbar: J.hotbar, sel: J.sel, barras: J.barras.guardar(), spawn: J.spawn,
  });
  if (!silencioso) aviso(ok ? 'Mundo guardado' : 'No hay espacio para guardar en este navegador');
}

function salirAlMenu() {
  guardar(true);
  ctrl.activo = false; ctrl.soltarTodo();
  if (document.pointerLockElement) document.exitPointerLock();
  for (const c of J.mundo.chunks.values()) render.liberar(c);
  J = null;
  $('hud').hidden = true; $('pausa').hidden = true; $('inventario').hidden = true; $('panel-animal').hidden = true;
  document.body.classList.remove('jugando');
  mostrarMenu();
}

// ==================================================================== BUCLE
let tPrev = performance.now(), acumFps = 0, cuadrosFps = 0;
function cuadro(t) {
  requestAnimationFrame(cuadro);
  const dt = Math.min(0.1, (t - tPrev) / 1000); tPrev = t;
  if (!J) return;
  acumFps += dt; cuadrosFps++;
  if (acumFps >= 0.5) { J.fps = Math.round(cuadrosFps / acumFps); acumFps = 0; cuadrosFps = 0; }
  if (J.pausado) return;
  J.t += dt;
  const jug = J.jugador, mundo = J.mundo;

  // Mirada
  const [dy, dp] = ctrl.tomarMirada();
  jug.yaw += dy; jug.pitch = Math.max(-1.55, Math.min(1.55, jug.pitch + dp));
  const ent = ctrl.leer();
  ent.agotado = J.barras.agotado;
  for (const ev of ctrl.tomarEventos()) manejarEvento(ev);
  if (!mundo.cargado(Math.floor(jug.pos[0]), Math.floor(jug.pos[2]))) { /* esperar al chunk */ }
  else jug.actualizar(dt, mundo, ent, J.creativo);
  actualizarBarras(dt);

  // Pasos
  if (Math.floor(jug.pasoFase / 1.7) !== J.pasoAnt) {
    J.pasoAnt = Math.floor(jug.pasoFase / 1.7);
    const id = mundo.get(Math.floor(jug.pos[0]), Math.floor(jug.pos[1] - 0.05), Math.floor(jug.pos[2]));
    if (BLOQUES[id]) audio.golpe(BLOQUES[id].sonido, 0.45);
  }

  // Tiempo y fauna
  J.horaAbs += dt / 60;
  const hv = Math.hypot(jug.vel[0], jug.vel[2]);
  const alarmaAntes = J.fauna.manadas.some(m => m.alarma > 0.5 && Math.hypot(m.cx - jug.pos[0], m.cz - jug.pos[2]) < 30);
  if (J.ver) { for (const a of J.fauna.agentes) { J.fauna.animar(a, dt, { horaAbs: J.horaAbs, t: J.t }); } } else J.fauna.actualizar(dt, { horaAbs: J.horaAbs, t: J.t, jugador: { pos: jug.pos, agachado: jug.agachado, corriendo: jug.corriendo, quieto: hv < 0.3 } });
  const alarmaDespues = J.fauna.manadas.some(m => m.alarma > 0.5 && Math.hypot(m.cx - jug.pos[0], m.cz - jug.pos[2]) < 30);
  if (alarmaDespues && !alarmaAntes) audio.ladrido();
  if (Math.random() < dt * 0.8) for (const a of J.fauna.agentes) if (a.esp.locomocion === 'vuelo' && !a.posada && a.distJugador < 6) { audio.zumbido(a.distJugador); break; }
  for (const e of J.fauna.eventos.splice(0)) aviso(e);
  J.tRebrote -= dt; if (J.tRebrote <= 0) { J.tRebrote = 1; mundo.procesarRebrotes(J.horaAbs); }
  // ⭐ 1.3: el agua que corre, a AGUA_HZ pasos por segundo
  J.tAgua = (J.tAgua || 0) - dt; if (J.tAgua <= 0) { J.tAgua = 1 / AGUA_HZ; mundo.procesarAgua(); }

  streaming();
  const escena = interaccion(dt, ent);

  // Render
  const ojo = jug.ojo;
  // ⭐ Movil 1.3: el clima del PC (clima.js) y lo que cae del cielo
  if (!J.clima) {
    J.clima = new Clima(mundo.semilla);
    if (params.get('clima')) J.clima.forzar(params.get('clima'));
    J.gotas = new Precipitacion(esTactil ? 600 : 1200);   // ESTIMADO-MOVIL: tope de gotas
    J.manoGolpe = 0; J.manoCant = -1;
  }
  J.clima.actualizar(dt, mundo, jug.pos, J.horaAbs);
  const A = ambiente(J.horaAbs % 24, jug.ojoEnAgua, J.clima, J.horaAbs / 24, J.horaAbs * 60);
  J.gotas.generar(A.precip, ojo, jug.yaw, jug.pitch, J.t, Math.min(1, A.sol), mundo);
  // La mano: lo que hay en la casilla elegida; golpea al picar y al gastar uno (colocar)
  const enMano = J.hotbar[J.sel], cant = J.creativo ? 1 : (J.inv[enMano] || 0);
  if (cant < J.manoCant && enMano === J.manoId) J.manoGolpe = 1;
  J.manoCant = cant; J.manoId = enMano;
  J.manoGolpe = Math.max(0, J.manoGolpe - dt * 4);
  const picando = J.rompiendo ? (J.t * 3.5) % 1 : 0;
  render.dibujar({
    ojo, yaw: jug.yaw, pitch: jug.pitch, fov: (op.fov + (jug.corriendo ? 6 : 0)) * Math.PI / 180,
    chunks: mundo.chunks.values(), distancia: op.distancia, ambiente: A, t: J.t,
    fauna: J.fauna.geometria(ojo, op.distancia * 16), seleccion: escena.seleccion,
    gotas: J.gotas,
    mano: { id: enMano && cant > 0 ? enMano : 0, balanceo: ((jug.enAgua ? jug.nadoFase : jug.pasoFase) / 3.4) % 1, /* en el agua, la brazada */ golpe: Math.max(picando, J.manoGolpe > 0 ? 1 - J.manoGolpe : 0) },
  });

  J.tGuardado += dt; if (J.tGuardado > 30) { J.tGuardado = 0; guardar(true); }
  J.tHud -= dt; if (J.tHud <= 0) { J.tHud = 0.25; hud(escena); }
  pintarBarras();
}
requestAnimationFrame(cuadro);

// Generar y mallar con presupuesto de tiempo: el frame no se traba al explorar.
function streaming() {
  const mundo = J.mundo, p = J.jugador.pos;
  const pcx = Math.floor(p[0] / CX), pcz = Math.floor(p[2] / CZ);
  const t0 = performance.now();
  const presupuesto = esTactil ? 5 : 8;
  for (const [dx, dz] of J.offsetsGen) {
    if (performance.now() - t0 > presupuesto * 0.5) break;
    if (!mundo.chunk(pcx + dx, pcz + dz)) mundo.generar(pcx + dx, pcz + dz);
  }
  for (const [dx, dz] of J.offsets) {
    if (performance.now() - t0 > presupuesto) break;
    const c = mundo.chunk(pcx + dx, pcz + dz);
    if (!c || !c.sucio) continue;
    if (!mundo.chunk(c.cx + 1, c.cz) || !mundo.chunk(c.cx - 1, c.cz) || !mundo.chunk(c.cx, c.cz + 1) || !mundo.chunk(c.cx, c.cz - 1)) continue;
    render.subir(c, mallar(mundo, c)); c.sucio = false;
  }
  J.tDescarga -= 1 / 60;
  if (J.tDescarga <= 0) {
    J.tDescarga = 1;
    const R = op.distancia + 2;
    for (const [k, c] of mundo.chunks) {
      if (Math.abs(c.cx - pcx) > R || Math.abs(c.cz - pcz) > R) { render.liberar(c); mundo.chunks.delete(k); }
    }
  }
}

// Bloque y animal apuntados, romper y colocar.
function interaccion(dt, ent) {
  const jug = J.jugador, mundo = J.mundo;
  const ojo = jug.ojo, dir = jug.direccion();
  const rayo = lanzarRayo(mundo, ojo, dir, FISICA.alcance);
  const animal = J.fauna.apuntado(ojo, dir, rayo ? rayo.t : FISICA.alcance + 1);
  J.rayo = rayo; J.animal = animal;
  let seleccion = null;
  if (animal) {
    if (ent.romper && !J.golpeAnimal) {
      // Golpear no caza (no hay caza en esta version): asusta, o el pecari se
      // defiende si tiene crias cerca, esta acorralado o es muy audaz.
      const a = animal.agente;
      if (J.fauna.golpear(a, J.jugador.pos[0], J.jugador.pos[2])) { aviso(`¡El ${a.esp.nombre.toLowerCase()} se defiende!`); audio.ladrido(); }
      J.golpeAnimal = true;
    }
  } else if (rayo) {
    seleccion = contornoBloque(rayo.x, rayo.y, rayo.z);
    const d = BLOQUES[rayo.id];
    if (ent.romper && d.dureza !== Infinity) {
      const r = J.rompiendo;
      if (!r || r.x !== rayo.x || r.y !== rayo.y || r.z !== rayo.z) J.rompiendo = { x: rayo.x, y: rayo.y, z: rayo.z, p: 0, tGolpe: 0 };
      const R = J.rompiendo;
      // ⭐ 1.3: la herramienta de su tipo en la mano rompe 'rapidez' veces mas rapido
      const enMano = BLOQUES[J.hotbar[J.sel]]?.herramienta;
      const rapidez = enMano && d.herr === enMano.tipo && (J.creativo || J.inv[J.hotbar[J.sel]] > 0) ? enMano.rapidez : 1;
      R.p += dt / (J.creativo ? 0.12 : Math.max(0.05, d.dureza / rapidez));
      R.tGolpe -= dt;
      if (R.tGolpe <= 0) { R.tGolpe = 0.25; audio.golpe(d.sonido, 0.6); }
      if (R.p >= 1) { romper(rayo.x, rayo.y, rayo.z); J.rompiendo = null; }
    } else J.rompiendo = null;
  } else J.rompiendo = null;
  if (!ent.romper) J.golpeAnimal = false;
  return { seleccion };
}

// ================================================================ BARRAS
function actualizarBarras(dt) {
  const jug = J.jugador, b = J.barras;
  const caidas = jug.aterrizajes.splice(0), saltos = jug.saltos; jug.saltos = 0;
  if (!J.creativo) {
    for (const d of caidas) b.aterrizar(d);
    for (let i = 0; i < saltos; i++) b.saltar();
    // Un pecari que se defiende y te alcanza embiste: 6 + 6 x escala, cada
    // 1.2 s (las mismas cifras que el juego de PC)
    J.entreGolpes = (J.entreGolpes || 0) - dt;
    if (J.entreGolpes <= 0) {
      const a = J.fauna.embestida(jug.pos);
      if (a) { b.danar(6 + 6 * a.escala, 'ANIMAL'); J.entreGolpes = DEF.ENTRE_GOLPES; audio.golpe('madera', 0.9); }
    }
  }
  // ⭐ Movil 1.3: lo que el motor le da a Barras.h — el aire del lugar (altura y
  // roca encima), el fuego cerca y la temperatura. Se miden 4 veces por
  // segundo (no cambian de un cuadro a otro), no cada cuadro.
  const S = J.sentir ||= { t: 0, aireLugar: 100, fuego: 0, temp: null };
  S.t -= dt;
  if (S.t <= 0) {
    S.t = 0.25;
    S.aireLugar = aireDelLugar(jug.pos[1], jug.rocaEncima(J.mundo));
    S.fuego = fuegoCerca(J.mundo, jug.ojo);
    const p = jug.pos;
    S.temp = J.mundo.temperatura ? J.mundo.temperatura(Math.floor(p[0]), Math.floor(p[1]), Math.floor(p[2]), J.horaAbs % 24) : null;
  }
  b.avanzar(dt, {
    rapidez: Math.hypot(jug.vel[0], jug.vel[2]), corriendo: jug.corriendo, sigilo: jug.agachado,
    enSuelo: jug.enSuelo, nadando: jug.enAgua, bajoAgua: jug.ojoEnAgua,
    golpeando: !!J.rompiendo, volando: jug.volando, creativo: J.creativo,
    enLava: jug.enLava, fuego: S.fuego, temperatura: S.temp, dias: dt / 1440,
    profundidad: jug.profCabeza, aireLugar: S.aireLugar,
  });
  if (b.golpe === 1 && op.vibrar && navigator.vibrate) navigator.vibrate(60);
  if (b.sinVida) desmayo();
}

// Lo cerca que hay lava o un horno encendido (0..1; > 0.6 quema, Barras.h).
// ESTIMADO-MOVIL: 1 - distancia/3 al centro del bloque mas cercano (pegado a
// el, a ~1 bloque, da 0.67). 5x5x5 casillas: 125 lecturas, 4 veces por segundo.
function fuegoCerca(m, o) {
  const x0 = Math.floor(o[0]), y0 = Math.floor(o[1] - 1), z0 = Math.floor(o[2]);
  let d2 = Infinity;
  for (let dy = -2; dy <= 2; dy++) for (let dz = -2; dz <= 2; dz++) for (let dx = -2; dx <= 2; dx++) {
    const id = m.get(x0 + dx, y0 + dy, z0 + dz);
    if (id !== B.LAVA && id !== B.HORNO_ENCENDIDO) continue;
    const ex = x0 + dx + 0.5 - o[0], ey = y0 + dy + 0.5 - (o[1] - 0.8), ez = z0 + dz + 0.5 - o[2];
    d2 = Math.min(d2, ex * ex + ey * ey + ez * ez);
  }
  return d2 === Infinity ? 0 : Math.max(0, 1 - Math.sqrt(d2) / 3);
}

// A cero de vida se desmaya y despierta en su punto de partida, con lo que
// llevaba (como el juego de PC: el motor lo devuelve a donde empezo).
function desmayo() {
  const jug = J.jugador, b = J.barras;
  const causa = CAUSAS[b.ultimaCausa] || 'el cansancio';
  const [x, y, z] = J.spawn;
  jug.pos[0] = x; jug.pos[1] = y; jug.pos[2] = z;
  jug.vel = [0, 0, 0]; jug.distCaida = 0; jug.aterrizajes.length = 0;
  b.reponer();
  aviso(`Te desmayaste (${causa}). Despiertas donde empezaste.`);
}

function pintarBarras() {
  const b = J.barras, ocultas = J.creativo;
  $('barras').hidden = ocultas;
  if (ocultas) return;
  // ⭐ Movil 1.3: las cuatro barras siempre a la vista (el aire es una
  // estadistica: 100 en tierra); la energia mide su maximo (80..150).
  // Solo se escribe al DOM lo que cambio (cada escritura de estilo cuesta).
  const P = J.pintado ||= {};
  const poner = (id, k, v) => { if (P[id + k] !== v) { P[id + k] = v; $(id).style.setProperty(k, v); } };
  const max = b.energiaMax;
  poner('barra-vida', '--v', (b.vida / BARRAS.MAXIMO).toFixed(3));
  poner('barra-resistencia', '--v', (b.resistencia / BARRAS.RESISTENCIA_MAX).toFixed(3));
  poner('barra-energia', '--v', (b.energia / max).toFixed(3));
  poner('barra-energia', '--max', (max / BARRAS.ENERGIA_TOPE).toFixed(3));
  poner('barra-aire', '--v', (b.aire / BARRAS.AIRE_MAX).toFixed(3));
  $('barra-energia').classList.toggle('agotado', b.agotado);
  const jug = J.jugador;
  $('barra-aire').classList.toggle('fino', !jug.ojoEnAgua && b.aire < BARRAS.AIRE_MAX - 0.5);
  $('barra-aire').classList.toggle('ahogo', b.aire <= 0);
  const txt = (id, s) => { if (P[id] !== s) { P[id] = s; $(id).querySelector('span').textContent = s; } };
  txt('barra-resistencia', `Resistencia ${Math.floor(b.resistencia)}`);
  txt('barra-energia', `Energía ${Math.floor(b.energia)}/${Math.round(max)}`);
  txt('barra-aire', `Aire ${Math.ceil(b.aire)}`);
  const estado = jug.enAgua ? (jug.ojoEnAgua ? 'Buceando' : jug.nadando ? 'Nadando' : 'Flotando') : '';
  if (P.nado !== estado) { P.nado = estado; $('estado-nado').hidden = !estado; $('estado-nado').textContent = estado; }
  $('golpe').style.opacity = (b.golpe * 0.6 + (b.vida < 25 ? 0.25 : 0)).toFixed(2);
}

function romper(x, y, z) {
  const m = J.mundo;
  const id = m.get(x, y, z);
  const d = BLOQUES[id];
  m.set(x, y, z, B.AIRE);
  audio.golpe(d.sonido, 1);
  // ⭐ 1.3: un cristal da de 1 a 10 piezas (el mismo reparto que el PC)
  const n = d.forma === 'cristal' ? cantidadCristal(x, y, z) : 1;
  for (let k = 0; k < n; k++) recoger(d.suelta);
  // ⭐ 1.3: la grava a veces suelta un pedernal (INFERIDO: 1 de cada 7; asi se empiezan las herramientas)
  if (id === B.GRAVA && Math.random() < 0.15) recoger(B.PEDERNAL);
  // Lo que se sostenia encima (plantas, nopal apilado) cae con el
  let yy = y + 1;
  while (yy < H) {
    const a = m.get(x, yy, z), f = FORMA[a];
    if (!(f === 'cruz' || f === 'maguey' || f === 'nopal' || f === 'caja' || f === 'tuna' || f === 'capa')) break;
    m.set(x, yy, z, B.AIRE); recoger(BLOQUES[a].suelta); yy++;
  }
}

function recoger(id) {
  if (J.creativo || id == null) return;
  J.inv[id] = (J.inv[id] || 0) + 1;
  if (!J.hotbar.includes(id)) { const libre = J.hotbar.findIndex(h => !h || !J.inv[h]); if (libre >= 0) J.hotbar[libre] = id; }
  pintarHotbar();
}

function colocar() {
  const m = J.mundo, jug = J.jugador;
  const id = J.hotbar[J.sel];
  // Dar de comer a un animal con un bloque de su dieta en la mano
  if (J.animal) {
    if (id && (J.creativo || J.inv[id] > 0) && J.fauna.alimentar(J.animal.agente, id)) {
      gastar(id); aviso(`${J.animal.agente.esp.nombre} comió de tu mano`);
    } else if (!id) aviso('Lleva nopal, biznaga o maguey en la mano para darle de comer');
    return;
  }
  const r = J.rayo;
  if (!r || !id) return;
  if (!J.creativo && !(J.inv[id] > 0)) return;
  if (FORMA[id] === 'objeto') { aviso(`${BLOQUES[id].nombre}: no se coloca, sirve para fabricar (🎒 → Fabricar)`); return; }
  let x = r.x, y = r.y, z = r.z;
  const reemplazable = r.id === B.PASTO_CORTO;
  if (!reemplazable) { x += r.n[0]; y += r.n[1]; z += r.n[2]; }
  if (y < 1 || y >= H) return;
  const actual = m.get(x, y, z);
  if (actual !== B.AIRE && !AGUA[actual] && actual !== B.PASTO_CORTO) return;
  const f = FORMA[id];
  if (f === 'cruz' || f === 'maguey' || f === 'caja') {
    const abajo = m.get(x, y - 1, z);
    if (!SOLIDO[abajo] || FORMA[abajo] !== 'cubo') { aviso('Las plantas necesitan suelo debajo'); return; }
  }
  if (f === 'nopal' && !SOLIDO[m.get(x, y - 1, z)]) return;
  if (f === 'tuna' && m.get(x, y - 1, z) !== B.NOPAL) { aviso('La tuna va encima de una penca de nopal'); return; }
  if (f === 'capa' && !SOLIDO[m.get(x, y - 1, z)]) return;
  if (f === 'alga' && actual !== B.AGUA) { aviso('Las algas van dentro del agua'); return; }
  if (f === 'cristal' && ![[0, -1, 0], [0, 1, 0], [-1, 0, 0], [1, 0, 0], [0, 0, -1], [0, 0, 1]].some(([a, b2, c2]) => OPACO[m.get(x + a, y + b2, z + c2)])) { aviso('El cristal necesita roca a un lado'); return; }
  if (SOLIDO[id] && jug.ocupa(x, y, z)) return;
  if (SOLIDO[id] && J.fauna.agentes.some(a => a.esp.locomocion === 'terrestre' && Math.floor(a.x) === x && Math.floor(a.z) === z && Math.abs(a.y - y) < 1)) return;
  m.set(x, y, z, id);
  audio.golpe(BLOQUES[id].sonido, 0.9);
  gastar(id);
}

function gastar(id) {
  if (J.creativo) return;
  J.inv[id] = Math.max(0, (J.inv[id] || 0) - 1);
  pintarHotbar();
}

function manejarEvento(ev) {
  audio.despertar();
  if (ev === 'colocar') colocar();
  else if (ev === 'inventario') abrirInventario();
  else if (ev === 'pausa') pausar(true);
  else if (ev === 'volar') { if (J.creativo) { J.jugador.volando = !J.jugador.volando; J.jugador.vel[1] = 0; $('b-volar').classList.toggle('activo', J.jugador.volando); } }
  else if (ev === 'observar') observar();
  else if (ev && ev.slot != null) { J.sel = ev.slot; pintarHotbar(); }
  else if (ev && ev.rueda) { J.sel = (J.sel + ev.rueda + 9) % 9; pintarHotbar(); }
}

// ==================================================================== AMBIENTE
// ⭐ Movil 1.3: ambiente() se fue a clima.js (cielo, luz, niebla, nubes, luna y
// clima del PC). Sin clima da exactamente lo de antes.

// ==================================================================== HUD
const fmtHora = h => { const hh = Math.floor(h), mm = Math.floor((h - hh) * 60); return String(hh).padStart(2, '0') + ':' + String(mm).padStart(2, '0'); };
function hud(escena) {
  const jug = J.jugador, m = J.mundo;
  const x = Math.floor(jug.pos[0]), y = Math.floor(jug.pos[1]), z = Math.floor(jug.pos[2]);
  const bi = NOMBRE_BIOMA[m.bioma(x, z)];
  const temp = m.temperatura(x, y, z, J.horaAbs % 24);
  const dia = Math.floor(J.horaAbs / 24) + 1;
  let t = `Día ${dia} · ${fmtHora(J.horaAbs % 24)} · ${bi} · ${temp.toFixed(0)} °C` + (J.clima ? ` · ${J.clima.estado.nombre}` : '');
  if (op.fps) {
    const r = J.fauna.resumen();
    // Movil 1.2: varias especies por tipo; se cuentan juntas (y nidos)
    let pec = 0, col = 0;
    for (const id in r) { if (J.fauna.esp[id].locomocion === 'vuelo') col += r[id]; else pec += r[id]; }
    t += `\n${J.fps} FPS · ${render.vistaChunks} chunks · ${Math.round(render.trisDibujados / 1000)}k tri · XYZ ${x} ${y} ${z} · pecaríes ${pec} · colibríes ${col} · nidos ${J.fauna.nidos.length}`;
  }
  $('info').textContent = t;
  // Etiqueta bajo la mira
  const et = $('etiqueta');
  if (J.animal) {
    const a = J.animal.agente;
    et.textContent = `${a.esp.nombre} · ${nombreConducta(a)}  (toca 👁 para observar)`;
    et.hidden = false;
  } else if (J.rayo) { et.textContent = BLOQUES[J.rayo.id].nombre; et.hidden = false; }
  else et.hidden = true;
  $('b-observar').classList.toggle('disponible', !!J.animal);
  $('progreso-romper').style.setProperty('--p', J.rompiendo ? Math.min(1, J.rompiendo.p) : 0);
  if (J.observado) pintarPanelAnimal();
}

const CONDUCTA = {
  HUIR: 'huyendo', BEBER_URGENTE: 'buscando agua con urgencia', BEBER: 'bebiendo', TERMORREGULAR: 'protegiéndose del calor o el frío',
  FORRAJEAR: 'forrajeando', DESCANSAR: 'descansando', DORMIR_NOCHE: 'durmiendo', SEGUIR_MANADA: 'siguiendo a la manada',
  ACICALAR: 'acicalándose con la manada', MARCAR_TERRITORIO: 'marcando territorio', HOZAR: 'hozando', EXPLORAR: 'explorando',
  ENTRAR_EN_TORPOR: 'en torpor', ALIMENTARSE_URGENTE: 'buscando néctar con urgencia', PERCHAR_NOCHE: 'durmiendo en su percha',
  FORRAJEAR_NECTAR: 'libando néctar', LLENAR_RESERVAS_ATARDECER: 'llenando reservas antes de la noche', CAZAR_INSECTOS: 'cazando insectos',
  PERCHAR: 'perchado', DEFENDER_TERRITORIO: 'defendiendo sus flores', EXHIBIRSE: 'exhibiéndose',
  ANIDAR: 'buscando dónde hacer su nido', DEFENDER: 'defendiéndose',
};
const ETAPA_NIDO = { construccion: 'construyendo su nido', huevos: 'incubando sus huevos', pollos: 'cebando a sus pollos' };
const nombreConducta = a => {
  if (a.regimen && a.regimen.startsWith('TORPOR')) return a.regimen === 'TORPOR_PROFUNDO' ? 'dormido en torpor profundo' : 'en torpor superficial';
  if (a.comp?.id === 'INCUBAR' && a.nido) return ETAPA_NIDO[a.nido.etapa];
  if (a.comp?.id === 'PERCHAR_NOCHE' && a.nido) return 'durmiendo sobre su nido';
  return a.comp ? (CONDUCTA[a.comp.id] || a.comp.id) : '…';
};

function aviso(texto) {
  const c = $('avisos');
  const d = document.createElement('div');
  d.className = 'aviso'; d.textContent = texto;
  c.appendChild(d);
  while (c.children.length > 3) c.firstChild.remove();
  setTimeout(() => d.classList.add('fuera'), 2600);
  setTimeout(() => d.remove(), 3200);
}

// Icono de un bloque: su celda del atlas como fondo CSS
// ⭐ Movil 1.3: varias hojas de atlas (js/capas.js); se busca en cual cae la capa.
function icono(id) {
  const d = BLOQUES[id];
  if (d.icono) return `background-image:url('${d.icono}');background-size:contain;background-position:center;background-repeat:no-repeat`;
  let capa = d.forma === 'cubo' ? d.tex[2] : d.tex[0];
  let h = 0;
  while (h < HOJAS.length - 1 && capa >= HOJAS[h].capas) { capa -= HOJAS[h].capas; h++; }
  const filas = Math.ceil(HOJAS[h].capas / COLUMNAS), cols = COLUMNAS;
  const col = capa % cols, fila = Math.floor(capa / cols);
  return `background-image:url('${HOJAS[h].url}');background-size:${cols * 100}% ${filas * 100}%;background-position:${cols > 1 ? col * 100 / (cols - 1) : 0}% ${filas > 1 ? fila * 100 / (filas - 1) : 0}%`;
}

function pintarHotbar() {
  const hb = $('hotbar');
  hb.innerHTML = '';
  J.hotbar.forEach((id, i) => {
    const s = document.createElement('button');
    s.className = 'casilla' + (i === J.sel ? ' sel' : '');
    s.type = 'button';
    const cant = J.creativo ? 0 : (J.inv[id] || 0);
    if (id && (J.creativo || cant > 0)) {
      s.innerHTML = `<span class="ico" style="${icono(id)}"></span>${J.creativo ? '' : `<small>${cant}</small>`}`;
      s.title = BLOQUES[id].nombre;
    }
    s.addEventListener('pointerdown', ev => { ev.stopPropagation(); ev.preventDefault(); J.sel = i; pintarHotbar(); audio.despertar(); });
    hb.appendChild(s);
  });
  const id = J.hotbar[J.sel];
  $('en-mano').textContent = id && (J.creativo || J.inv[id] > 0) ? BLOQUES[id].nombre : '';
}

function abrirInventario() {
  if (!J) return;
  ctrl.soltarTodo();
  if (document.pointerLockElement) document.exitPointerLock();
  pintarRejilla();
  pintarRecetas();
  // En creativo todo es infinito: no hay nada que fabricar
  $('pestana-fabricar').hidden = J.creativo;
  if (J.creativo) elegirPestana('bloques');
  $('inv-titulo').textContent = J.creativo ? 'Bloques (creativo)' : 'Inventario';
  $('inventario').hidden = false;
  J.pausado = true; ctrl.activo = false;
}

function elegirPestana(p) {
  for (const b of document.querySelectorAll('.pestana')) b.classList.toggle('activa', b.dataset.pestana === p);
  $('inv-bloques').hidden = p !== 'bloques';
  $('inv-fabricar').hidden = p !== 'fabricar';
}
for (const b of document.querySelectorAll('.pestana')) b.addEventListener('click', () => elegirPestana(b.dataset.pestana));

function pintarRecetas() {
  const cont = $('recetas');
  cont.innerHTML = '';
  // ⭐ 1.3: el horno de barro cuenta si esta a 4 bloques o menos (ESTIMADO-MOVIL)
  const ctx = { horno: hornoCerca(), fuego: J.fuegoHorno ||= { seg: 0, calor: 0 } };
  if (ctx.horno && ctx.fuego.seg > 0) { const p = document.createElement('p'); p.className = 'vacio'; p.textContent = `🔥 Horno: quedan ${Math.round(ctx.fuego.seg)} s de fuego ${NOMBRE_CALOR[ctx.fuego.calor]}`; cont.appendChild(p); }
  // primero las que se pueden hacer; luego aquellas de las que ya tienes algo; al final el resto
  const algo = r => r.pide.some(ing => ing.ids.some(id => J.inv[id] > 0));
  const lista = RECETAS.map(r => ({ r, veces: puedeFabricar(J.inv, r, ctx), algo: algo(r) })).sort((a, b) => ((b.veces > 0) * 2 + b.algo) - ((a.veces > 0) * 2 + a.algo));
  for (const { r, veces } of lista) {
    const d = document.createElement('div');
    d.className = 'receta' + (veces ? '' : ' no');
    const pide = r.pide.map(ing => {
      const hay = ing.ids.reduce((s, id) => s + (J.inv[id] || 0), 0);
      const nombre = ing.grupo || BLOQUES[ing.ids[0]].nombre;
      return `<span class="${hay < ing.n ? 'falta' : ''}"><i class="ico" style="${icono(ing.ids[0])}"></i>${ing.n} ${nombre} (${hay})</span>`;
    }).join('');
    d.innerHTML = `<span class="ico" style="${icono(r.da)}"></span>
      <div><strong>${r.n} × ${BLOQUES[r.da].nombre}</strong>${r.horno ? ' <small>🔥 horno, calor ' + NOMBRE_CALOR[r.horno.calor] + '</small>' : ''}<div class="pide">${pide}</div><small>${veces ? r.nota : (faltaPara(J.inv, r, ctx) || r.nota)}</small></div>
      <button type="button" ${veces ? '' : 'disabled'}>Hacer${veces > 1 ? ` <small>×${veces}</small>` : ''}</button>`;
    d.querySelector('button').addEventListener('click', () => {
      if (!fabricar(J.inv, r, ctx)) return;
      audio.golpe(BLOQUES[r.da].sonido, 0.8);
      if (!J.hotbar.includes(r.da)) { const libre = J.hotbar.findIndex(h => !h || !J.inv[h]); if (libre >= 0) J.hotbar[libre] = r.da; }
      pintarHotbar(); pintarRejilla(); pintarRecetas();
    });
    cont.appendChild(d);
  }
}

// ¿Hay un horno de barro a 4 bloques o menos? (9x9x9 = 729 lecturas, solo al abrir la lista)
function hornoCerca() {
  const p = J.jugador.pos, m = J.mundo;
  for (let dy = -4; dy <= 4; dy++) for (let dz = -4; dz <= 4; dz++) for (let dx = -4; dx <= 4; dx++) {
    const id = m.get(Math.floor(p[0]) + dx, Math.floor(p[1]) + dy, Math.floor(p[2]) + dz);
    if (id === B.HORNO || id === B.HORNO_ENCENDIDO) return true;
  }
  return false;
}

function pintarRejilla() {
  const g = $('inv-rejilla');
  g.innerHTML = '';
  const ids = J.creativo ? PALETA : Object.keys(J.inv).map(Number).filter(i => J.inv[i] > 0);
  if (!ids.length) g.innerHTML = '<p class="vacio">Todavía no tienes nada. Mantén el dedo sobre un bloque para romperlo y juntarlo.</p>';
  for (const id of ids) {
    const b = document.createElement('button');
    b.type = 'button'; b.className = 'casilla';
    b.innerHTML = `<span class="ico" style="${icono(id)}"></span>${J.creativo ? '' : `<small>${J.inv[id]}</small>`}<em>${BLOQUES[id].nombre}</em>`;
    b.addEventListener('click', () => { J.hotbar[J.sel] = id; pintarHotbar(); cerrarInventario(); });
    g.appendChild(b);
  }
}
function cerrarInventario() { $('inventario').hidden = true; if (J) { J.pausado = false; ctrl.activo = true; } }

function pausar(si) {
  if (!J) return;
  J.pausado = si; ctrl.activo = !si;
  ctrl.soltarTodo();
  $('pausa').hidden = !si;
  if (si) { guardar(true); if (document.pointerLockElement) document.exitPointerLock(); }
}

// ------------------------------------------------------------- observacion
function observar() {
  if (J.observado || !J.animal) { J.observado = null; $('panel-animal').hidden = true; return; }
  J.observado = J.animal.agente;
  $('panel-animal').hidden = false;
  pintarPanelAnimal();
}
const barra = (n, v, nota = '') => `<div class="barra"><span>${n}</span><i style="--v:${Math.max(0, Math.min(1, v)).toFixed(3)}"></i><b>${(v * 100).toFixed(0)}%</b>${nota ? `<em>${nota}</em>` : ''}</div>`;
function pintarPanelAnimal() {
  const a = J.observado;
  if (!a || a.muerto || a.retirar) { J.observado = null; $('panel-animal').hidden = true; return; }
  const e = a.esp;
  let h = `<h3>${e.nombre} <small>${e.cientifico}</small></h3>`;
  const masa = e.locomocion === 'vuelo' ? a.masa.toFixed(2) + ' g' : a.masa.toFixed(1) + ' kg';
  h += `<p>${a.sexo === 'macho' ? 'Macho' : 'Hembra'} · ${a.etapa} · ${masa}`;
  if (a.audacia != null) h += ` · audacia ${a.audacia.toFixed(2)}`;
  if (a.agresividad != null) h += ` · agresividad ${a.agresividad.toFixed(2)}`;
  h += ` · confía en ti ${(a.confianza * 100).toFixed(0)}%</p>`;
  h += `<p class="haciendo">Ahora: <strong>${nombreConducta(a)}</strong> · siente ${a.temp?.toFixed(1)} °C · amenaza ${(a.E.amenaza || 0).toFixed(2)}</p>`;
  const n = a.nec;
  if (e.locomocion === 'terrestre') {
    h += barra('Hambre', n.hambre) + barra('Sed', n.sed, 'el nopal también la quita') + barra('Fatiga', n.fatiga) + barra('Falta de manada', n.contacto_social) + barra('Estrés (cortisol)', n.estres);
    h += `<p class="tenue">Manada de ${a.manada ? a.manada.miembros.length : 1} · recuerda ${a.mem.lugares.length} lugares (agua ${a.mem.de('agua').length}, comida ${a.mem.de('comida').length}, sombra ${a.mem.de('sombra').length})</p>`;
  } else {
    h += barra('Azúcar (néctar)', n.azucar, 'minutos') + barra('Grasa', n.grasa, 'horas: decide el torpor') + barra('Proteína', n.proteina, 'días: insectos');
    const ns = a.nocheStats, tot = ns.NORMOTERMIA + ns.TORPOR_SUPERFICIAL + ns.TORPOR_PROFUNDO;
    h += `<p class="tenue">Régimen: ${a.regimen.replace(/_/g, ' ').toLowerCase()} · adipostato: ${a.torporTipo.replace(/_/g, ' ').toLowerCase()}`;
    if (tot > 0.5) h += ` · noches: ${(100 * ns.TORPOR_PROFUNDO / tot).toFixed(0)}% profundo, ${(100 * ns.TORPOR_SUPERFICIAL / tot).toFixed(0)}% superficial (meta medida ~49% / 5%)`;
    h += '</p>';
    // Movil 1.2: su nido
    const nd = a.nido;
    if (nd) {
      const V = e.vida, D = 24 / V.factor_demografico_movil;
      const total = nd.etapa === 'construccion' ? V.construccion_dias * D : nd.etapa === 'huevos' ? V.incubacion_dias * D : nd.duracion;
      const que = nd.etapa === 'construccion' ? 'construyendo' : nd.etapa === 'huevos' ? `${nd.huevos} huevos` : `${nd.pollos} pollos`;
      h += barra('Nido: ' + que, nd.t / total, `${Math.max(0, total - nd.t).toFixed(1)} h para la siguiente etapa`) + barra('Nido sin abrigo', nd.frio, 'a 100 % se enfría y se pierde');
    } else if (e.vida?.anida && a.sexo === 'hembra' && a.etapa === 'adulto') h += '<p class="tenue">Sin nido: anida si hay un macho de su especie cerca y le sobra proteína.</p>';
    else if (e.vida && !e.vida.anida) h += '<p class="tenue">En México pasa el invierno: no anida aquí.</p>';
    const fl = a.flores.slice().sort((p, q) => q.visitas - p.visitas).slice(0, 4);
    h += `<p class="tenue">Recuerda ${a.flores.length} flores` + (fl.length ? ': ' + fl.map(f => `${BLOQUES[f.id].nombre} (recarga aprendida ${f.periodo.toFixed(1)} h, ${f.visitas} visitas)`).join(' · ') : '') + '</p>';
  }
  const top = (a.tabla || []).slice().sort((p, q) => q.c.rank - p.c.rank || q.s - p.s).filter(t => t.s > 0.02).slice(0, 6);
  h += '<table><tr><th>Comportamiento</th><th>rank</th><th>peso</th></tr>' + top.map(t => `<tr${t.c === a.comp ? ' class="actual"' : ''}><td>${t.c.id}</td><td>${t.c.rank}</td><td>${t.s.toFixed(2)}</td></tr>`).join('') + '</table>';
  h += '<p class="tenue">Utility AI de AI simulator/: gana el rank más alto con peso ≥ 0.2.</p>';
  $('panel-animal-cuerpo').innerHTML = h;
}

// ==================================================================== MENU
function mostrarMenu() {
  $('menu').hidden = false;
  const l = Almacen.lista().sort((a, b) => (b.jugado || 0) - (a.jugado || 0));
  const c = $('lista-mundos');
  c.innerHTML = l.length ? '' : '<p class="tenue">Aún no tienes mundos. Crea uno nuevo.</p>';
  for (const m of l) {
    const d = document.createElement('div');
    d.className = 'mundo';
    d.innerHTML = `<div><strong></strong><small>${m.modo === 'creativo' ? 'Creativo' : 'Supervivencia'} · semilla ${m.semilla}</small></div>
      <button type="button" class="boton chico jugar"><span>Jugar</span></button>
      <button type="button" class="plano borrar" title="Borrar mundo">Borrar</button>`;
    d.querySelector('strong').textContent = m.nombre;
    d.querySelector('.jugar').addEventListener('click', () => { audio.despertar(); pantallaCompleta(); empezar(m); });
    d.querySelector('.borrar').addEventListener('click', () => { if (confirm(`¿Borrar "${m.nombre}"? No se puede deshacer.`)) { Almacen.borrar(m.id); mostrarMenu(); } });
    c.appendChild(d);
  }
}

function pantallaCompleta() {
  if (!esTactil) return;
  const el = document.documentElement;
  const p = el.requestFullscreen ? el.requestFullscreen({ navigationUI: 'hide' }) : null;
  if (p && p.then) p.then(() => screen.orientation?.lock?.('landscape').catch(() => {})).catch(() => {});
}

$('nuevo-mundo').addEventListener('submit', ev => {
  ev.preventDefault();
  const f = ev.target;
  const nombre = (f.nombre.value.trim() || 'Mi mundo').slice(0, 32);
  const semilla = f.semilla.value.trim() || String(Math.floor(Math.random() * 1e9));
  const meta = { id: Date.now().toString(36) + Math.random().toString(36).slice(2, 6), nombre, semilla, semillaNum: semillaANumero(semilla), modo: f.modo.value, creado: Date.now(), gen: 2 };
  Almacen.guardarLista([...Almacen.lista(), meta]);
  audio.despertar(); pantallaCompleta();
  empezar(meta);
});

// Opciones
function abrirOpciones() {
  const f = $('form-opciones');
  f.distancia.value = op.distancia; f.calidad.value = op.calidad; f.sensibilidad.value = op.sensibilidad;
  f.fov.value = op.fov; f.volumen.value = op.volumen;
  f.invertirY.checked = op.invertirY; f.autoSalto.checked = op.autoSalto; f.fps.checked = op.fps; f.vibrar.checked = op.vibrar;
  $('opciones').hidden = false;
}
$('form-opciones').addEventListener('submit', ev => {
  ev.preventDefault();
  const f = ev.target;
  op.distancia = +f.distancia.value; op.calidad = +f.calidad.value; op.sensibilidad = +f.sensibilidad.value;
  op.fov = +f.fov.value; op.volumen = +f.volumen.value;
  op.invertirY = f.invertirY.checked; op.autoSalto = f.autoSalto.checked; op.fps = f.fps.checked; op.vibrar = f.vibrar.checked;
  escribir('vwm.opciones', op);
  audio.volumen = op.volumen;
  if (render) render.escala = op.calidad;
  if (J) { J.offsets = desplazamientos(op.distancia); J.offsetsGen = desplazamientos(op.distancia + 1); }
  $('opciones').hidden = true;
});
// Valor visible junto a cada deslizador
const FORMATO = { distancia: v => v + ' chunks', calidad: v => Math.round(v * 100) + ' %', sensibilidad: v => (+v).toFixed(1), fov: v => v + '°', volumen: v => Math.round(v * 100) + ' %' };
function pintarValores() { const f = $('form-opciones'); for (const k in FORMATO) $('val-' + k).textContent = FORMATO[k](f[k].value); }
$('form-opciones').addEventListener('input', pintarValores);
$('abrir-opciones').addEventListener('click', () => { abrirOpciones(); pintarValores(); });
$('pausa-opciones').addEventListener('click', () => { abrirOpciones(); pintarValores(); });
$('cerrar-opciones').addEventListener('click', () => $('opciones').hidden = true);
$('pausa-seguir').addEventListener('click', () => pausar(false));
$('pausa-guardar').addEventListener('click', () => guardar(false));
$('pausa-salir').addEventListener('click', salirAlMenu);
$('inv-cerrar').addEventListener('click', cerrarInventario);
$('panel-animal-cerrar').addEventListener('click', () => { if (J) J.observado = null; $('panel-animal').hidden = true; });
$('ayuda-abrir').addEventListener('click', () => $('ayuda').hidden = false);
$('ayuda-cerrar').addEventListener('click', () => $('ayuda').hidden = true);
audio.volumen = op.volumen;

// Guardar al salir o al mandar la app al fondo (en Android es lo normal)
document.addEventListener('visibilitychange', () => { if (document.hidden && J) { guardar(true); if (!J.pausado) pausar(true); } });
addEventListener('pagehide', () => guardar(true));
document.addEventListener('pointerlockchange', () => { if (J && !document.pointerLockElement && !esTactil && !J.pausado && $('inventario').hidden) pausar(true); });

// Instalar como app (Android / Chrome)
let promptInstalar = null;
addEventListener('beforeinstallprompt', ev => { ev.preventDefault(); promptInstalar = ev; $('instalar').hidden = false; });
$('instalar').addEventListener('click', async () => { if (!promptInstalar) return; promptInstalar.prompt(); await promptInstalar.userChoice; promptInstalar = null; $('instalar').hidden = true; });
addEventListener('appinstalled', () => { $('instalar').hidden = true; aviso('Voxel World instalado en tu teléfono'); });
// PEDIDO: en la pagina, la parte del telefono solo tiene el boton «Instalar», que trae aqui con ?instalar=1.
// El navegador solo deja instalar tras un toque: si ofrece instalar, el boton queda a la vista; si no,
// se explica como hacerlo desde su menu.
if (new URLSearchParams(location.search).get('instalar') === '1') {
  setTimeout(() => {
    if (promptInstalar) { $('instalar').hidden = false; $('instalar').focus(); aviso('Toca «Instalar en el teléfono» para tener Voxel World como app'); }
    else if (/iphone|ipad|ipod/i.test(navigator.userAgent)) aviso('En iPhone: toca Compartir y «Añadir a pantalla de inicio»');
    else if (!matchMedia('(display-mode: standalone)').matches) aviso('Abre el menú ⋮ del navegador y toca «Instalar app» o «Añadir a pantalla de inicio»');
  }, 1500);
}
if (/iphone|ipad|ipod/i.test(navigator.userAgent) && !navigator.standalone) $('nota-ios').hidden = false;
if ('serviceWorker' in navigator && location.protocol !== 'file:' && !PRUEBA) navigator.serviceWorker.register('sw.js').catch(() => {});

$('version').textContent = VERSION;

// ==================================================================== PRUEBA
// ?prueba=1 crea un mundo de prueba sin menu (lo usa la verificacion automatica).
// ?sim=N simula N segundos de fauna sin dibujar y deja el resumen en #prueba.
// ⭐ Movil 1.3 — una piscina de prueba junto al jugador: 12 x 3 de agua y
// 14 de hondo, con la superficie a la altura del suelo y el cielo abierto
// encima. La usan ?superv=1 (nado y aire) y ?agua=1 (captura bajo el agua).
function crearPiscina() {
  const m = J.mundo, j = J.jugador;
  const x0 = Math.floor(j.pos[0]) + 6, z0 = Math.floor(j.pos[2]) - 1;
  const sup = Math.min(H - 8, Math.max(20, m.alturaTerreno(x0 + 6, z0 + 1)));
  const fondo = sup - 14;
  for (let x = x0 - 1; x <= x0 + 12; x++) for (let z = z0 - 1; z <= z0 + 3; z++) for (let y = fondo; y < H; y++) {
    const dentro = x >= x0 && x < x0 + 12 && z >= z0 && z < z0 + 3 && y > fondo;
    m.set(x, y, z, y > sup ? B.AIRE : dentro ? B.AGUA : B.PIEDRA, false);
  }
  return { x0, z0, sup, fondo };
}

function pruebaNadoYAire() {
  const r = {}, j = J.jugador, b = J.barras, P = crearPiscina();
  const paso = (seg, ent) => { for (let i = 0; i < seg * 60; i++) { j.actualizar(1 / 60, J.mundo, Object.assign({ mx: 0, mz: 0 }, ent, { agotado: b.agotado }), false); actualizarBarras(1 / 60); } };
  const meter = (y, yaw = -Math.PI / 2, pitch = 0) => {
    b.reponer(); j.pos = [P.x0 + 1.5, y, P.z0 + 1.5]; j.vel = [0, 0, 0]; j.yaw = yaw; j.pitch = pitch;
    j.enAgua = false; j.distCaida = 0; j.aterrizajes.length = 0; j.acum = 0;
  };
  const n2 = v => +v.toFixed(2);
  // Flotar quieto: queda con la cabeza fuera, en la linea de flotacion; recarga 4/s x (max/100)
  // (sube despacio, ~0.22 b/s como el PC: se le pone casi en la superficie)
  meter(P.sup - 0.6);
  paso(8, {});
  b.energia = 40;
  const e0 = b.energia; paso(5, {});
  r.flota = { enAgua: j.enAgua, cabezaFuera: !j.ojoEnAgua, inmersion: n2(j.inmersion), recargaPorSeg: n2((b.energia - e0) / 5), esperado: n2(BARRAS.RECARGA_FLOTANDO * b.energiaMax / 100), aire: n2(b.aire) };
  // Chapotear (sin doble toque) y nadar (con): velocidad y gasto
  meter(P.sup - 1); paso(3, {});
  paso(1.5, { mz: 1 }); const chap = Math.hypot(j.vel[0], j.vel[2]);
  meter(P.sup - 1); paso(3, {});
  paso(1.5, { mz: 1, correr: true }); const nad = Math.hypot(j.vel[0], j.vel[2]);
  const e1 = b.energia; paso(1, { mz: 1, correr: true });
  r.nado = { chapotea: n2(chap), nada: n2(nad), nadando: j.nadando, gastoPorSeg: n2(e1 - b.energia), esperado: n2(BARRAS.GASTO_NADAR * b.gasto) };
  // El doble toque de verdad, por los controles (W, soltar, W): enciende; soltar apaga
  {
    const t = ctrl.teclas; ctrl.dt.antes = false; ctrl.dt.ultimo = -1000; ctrl.dt.activo = false;
    t.add('KeyW'); ctrl.leer(); t.delete('KeyW'); ctrl.leer(); t.add('KeyW');
    const e = ctrl.leer(); t.delete('KeyW'); const e2 = ctrl.leer();
    t.add('KeyW'); const e3 = ctrl.leer(); t.delete('KeyW'); ctrl.leer();
    r.dobleToque = { enciende: e.correr, sueltaApaga: !e2.correr, unSoloToqueNo: !e3.correr };
  }
  // Bucear: nadando, mirar abajo hunde; mirar arriba sube a la superficie
  meter(P.sup - 1); paso(3, {});
  const y0 = j.pos[1];
  paso(1.2, { mz: 1, correr: true }, j.pitch = -0.7); const yAbajo = j.pos[1];
  j.pitch = 0.7; j.pos[0] = P.x0 + 1.5; paso(1.5, { mz: 1, correr: true }); const yArriba = j.pos[1];
  j.pitch = -0.7; paso(0.01, {});
  meter(P.sup - 1, -Math.PI / 2, -0.7); paso(3, {}); paso(1, { mz: 1 }); const ySinNadar = j.pos[1];
  r.buceo = { bajaMirandoAbajo: n2(y0 - yAbajo), subeMirandoArriba: n2(yArriba - yAbajo), chapoteandoNoSeHunde: n2(y0 - ySinNadar) };
  // Aire a 12 bloques: hundirse (agachado) al fondo y medir lo que baja en 4 s
  meter(P.sup - 2); paso(4, { bajar: true });
  const prof = j.profCabeza, a0 = b.aire; paso(4, { bajar: true });
  const prof2 = j.profCabeza, media = (prof + prof2) / 2;    // sigue hundiendose: se espera con la media
  r.aireHondo = { profundidad: n2(prof), alFinal: n2(prof2), bajaPorSeg: n2((a0 - b.aire) / 4), esperado: n2(Math.min(3, 1 + media / 12) * 5) };
  // Aire a 1 bloque (unidad, misma regla) y en la cumbre (y = 74, la mas alta)
  const u = new Barras(); u.empezar(0);
  for (let i = 0; i < 40; i++) u.avanzar(0.1, { rapidez: 0, bajoAgua: true, profundidad: 1 });
  r.aire1Bloque4s = n2(u.aire);                                   // 100 - 4 x 5 x 13/12 = 78.3
  const cumbre = aireDelLugar(74, 0), cueva = aireDelLugar(40, 20);
  const w = new Barras(); w.empezar(0);
  for (let i = 0; i < 200; i++) w.avanzar(0.1, { rapidez: 0, enSuelo: true, aireLugar: cumbre });
  r.aireAltura = { lugarCumbre74: n2(cumbre), tras20s: n2(w.aire), lugarCueva20Roca: n2(cueva), llano40: aireDelLugar(40, 0) };
  // Resistencia: 20 saltos seguidos (< 4 s entre uno y otro) dan +3; el maximo de energia sube
  const s = new Barras(); s.empezar(0);
  for (let i = 0; i < 20; i++) { s.saltar(); s.avanzar(0.5, { rapidez: 0, enSuelo: true }); }
  r.resistencia = { tras20Saltos: n2(s.resistencia), energiaMax: n2(s.energiaMax), mundoViejo: n2(new Barras({ vida: 90, resistencia: 100, energia: 100, aire: 12 }).resistencia), aireViejo: new Barras({ aire: 12 }).aire };
  // Lava: 25 por segundo
  const l = new Barras(); l.empezar(0); l.avanzar(0.25, { rapidez: 0, enLava: true }); l.avanzar(0.25, { rapidez: 0, enLava: true }); l.avanzar(0.25, { rapidez: 0, enLava: true }); l.avanzar(0.25, { rapidez: 0, enLava: true });
  r.lava1s = n2(l.vida);
  // Correr: 7/s con resistencia 0 (y menos entrenado)
  const c = new Barras(); c.empezar(0); c.avanzar(1, { rapidez: 5.6, corriendo: true, enSuelo: true });
  const c2 = new Barras(); c2.empezar(100); c2.avanzar(1, { rapidez: 5.6, corriendo: true, enSuelo: true });
  r.correr = { gasto0: n2(80 - c.energia), gasto100: n2(150 - c2.energia) };
  b.reponer();
  return r;
}

function simular(seg, paso = 0.1) {
  const jug = J.jugador;
  for (let s = 0; s < seg; s += paso) {
    J.horaAbs += paso / 60;
    J.fauna.actualizar(paso, { horaAbs: J.horaAbs, t: s, centro: jug.pos, jugador: { pos: [jug.pos[0] + 500, jug.pos[1], jug.pos[2] + 500], agachado: false, corriendo: false, quieto: true } });
    J.mundo.procesarRebrotes(J.horaAbs);
  }
}
if (PRUEBA) {
  (async () => {
    const semilla = params.get('semilla') || 'prueba';
    const meta = { id: 'prueba', nombre: 'Prueba', semilla, semillaNum: semillaANumero(semilla), modo: params.get('modo') || 'creativo', creado: Date.now(), gen: +(params.get('gen') || 2) };
    localStorage.removeItem('vwm.mundo.prueba');
    // ⭐ 1.3: &ir=<BIOMA> (VOLCAN, MATORRAL, SELVA_SECA, DESIERTO...) empieza en el primero que encuentre en espiral
    if (params.get('ir')) {
      const mm = new Mundo(meta.semillaNum, {}, meta.gen), quiere = BIOMA[params.get('ir')];
      if (quiere === BIOMA.VOLCAN) busca0: for (let r = 0; r < 6; r++) for (let gx = -r; gx <= r; gx++) for (let gz = -r; gz <= r; gz++) { const v = mm.centroVolcan(gx, gz); if (v && mm.alturaBase(v.vx, v.vz) > 30) { meta.inicio = [v.vx + 30, v.vz]; break busca0; } }
      if (!meta.inicio) busca: for (let r = 0; r < 4000; r += 32) for (let k = 0; k < Math.max(1, r / 16); k++) {
        const a = k / Math.max(1, r / 16) * Math.PI * 2, x = Math.round(Math.cos(a) * r), z = Math.round(Math.sin(a) * r);
        const h = mm.alturaTerreno(x, z);
        if (mm.bioma(x, z, h) === quiere && (quiere !== BIOMA.VOLCAN || (mm.volcan(x, z)?.d ?? 0) > 22)) { meta.inicio = [x, z]; break busca; }
      }
    }
    await empezar(meta);
    if (params.get('hora')) J.horaAbs = +params.get('hora');
    if (params.get('pitch')) J.jugador.pitch = +params.get('pitch');
    if (params.get('yaw')) J.jugador.yaw = +params.get('yaw');
    op.fps = true;
    // ⭐ 1.3: &galeria=<desde> pone en fila, delante del jugador, 24 bloques
    // nuevos (desde el id dado) para mirarlos en una captura
    if (params.has('galeria')) {
      const j = J.jugador, m = J.mundo, fx = -Math.sin(j.yaw), fz = -Math.cos(j.yaw);
      const desde = +(params.get('galeria') || B.TABLONES_OCOTE);
      const ids = BLOQUES.filter(d => d.id >= desde && d.forma !== 'objeto' && d.forma !== 'agua').slice(0, 24).map(d => d.id);
      ids.forEach((id, k) => {
        const fila = Math.floor(k / 8), col = (k % 8) - 3.5;
        const x = Math.floor(j.pos[0] + fx * (4 + fila * 2) - fz * col * 1.6), z = Math.floor(j.pos[2] + fz * (4 + fila * 2) + fx * col * 1.6);
        const s = m.alturaSuperficie(x, z);
        m.set(x, s, z, B.PIEDRA); m.set(x, s + 1, z, B.AIRE); m.set(x, s + 2, z, B.AIRE);
        if (FORMA[id] === 'tuna') { m.set(x, s + 1, z, B.NOPAL); m.set(x, s + 2, z, id); } else m.set(x, s + 1, z, id);
      });
    }
    // ⭐ 1.3: &horno=1 prueba el horno de barro (combustible, calor, recetas)
    if (params.has('horno')) {
      const inv = { [B.CRISTAL_HEMATITA]: 2, [B.CARBON_VEGETAL]: 1, [B.PINO]: 3, [B.ARCILLA]: 2, [B.HOJAS_PINO]: 2 };
      const f = { seg: 0, calor: 0 }, sin = { horno: false, fuego: f }, con = { horno: true, fuego: f };
      const R = id => RECETAS.find(x => x.id === id);
      const h = {};
      h.sinHorno = fabricar(inv, R('fundir_HEMATITA_par'), sin);
      h.hierro = fabricar(inv, R('fundir_HEMATITA_par'), con);              // gasta el carbon (ALTO 80 s), quedan 64
      h.fuegoTrasHierro = { ...f };
      h.ladrillos = fabricar(inv, R('ladrillo_arcilla'), con);              // MEDIO: otro calor -> quema un tronco (30 s)
      h.fuegoTrasLadrillo = { ...f };
      h.carbon = fabricar(inv, R('carbon_troncos'), con);                    // no quema los troncos que va a hacer carbon
      h.faltaTrasCarbon = faltaPara(inv, R('fundir_HEMATITA_par'), con);
      h.inv = Object.fromEntries(Object.entries(inv).filter(([, v]) => v > 0).map(([k, v]) => [BLOQUES[k].nombre, v]));
      h.recetas = RECETAS.length;
      document.title = 'HORNO'; $('prueba').hidden = false; $('prueba').textContent = JSON.stringify(h);
      console.log('HORNO ' + JSON.stringify(h));
    }
    // ?superv=1 (con &modo=supervivencia) prueba barras y recetas con la fisica real
    if (params.has('superv')) {
      const r = {}, j = J.jugador, quieto = { mx: 0, mz: 0 };
      const caer = alto => {
        J.barras.reponer();
        j.pos[1] += alto; j.vel = [0, 0, 0]; j.enSuelo = false; j.distCaida = 0;
        for (let i = 0; i < 360; i++) { j.actualizar(1 / 60, J.mundo, quieto, J.creativo); actualizarBarras(1 / 60); if (J.barras.vida <= 0) break; }
        return +J.barras.vida.toFixed(1);
      };
      r.caida3 = caer(3);        // no duele (<= 3.5)
      r.caida10 = caer(10);      // ~100 - 6.5*9 = 41.5
      r.vidaTrasDesmayo = caer(20); // la quita entera: desmayo y vuelve repuesto
      const inv = { [B.PINO]: 1, [B.HOJAS_ENCINO]: 1, [B.HOJAS_PINO]: 1 };
      const hacer = id => fabricar(inv, RECETAS.find(x => x.id === id));
      r.recetas = [hacer('tablones_pino'), hacer('palos_pino'), hacer('techo_hojas'), hacer('palos_pino'), hacer('pasto')];
      // Defensa: adulto timido solo en campo abierto huye; con una cria cerca encara y embiste
      {
        const f = J.fauna, fx = -Math.sin(j.yaw), fz = -Math.cos(j.yaw);
        J.barras.reponer();
        const sx = Math.floor(j.pos[0] + fx * 3), sz = Math.floor(j.pos[2] + fz * 3);
        const sy = f.suelo(sx, sz, j.pos[1] + 2) ?? j.pos[1];
        const solo = f.nuevoAgente(f.esp.pecari, sx + 0.5, sy, sz + 0.5, J.horaAbs); solo.audacia = 0.3;
        r.soloHuye = !f.golpear(solo, j.pos[0], j.pos[2]) && solo.alarma === 1;
        const man = { id: 999, miembros: [], casa: { x: sx, z: sz }, cx: sx, cz: sz, alarma: 0 };
        const madre = f.nuevoAgente(f.esp.pecari, sx + 0.5, sy, sz + 0.5, J.horaAbs); madre.audacia = 0.3;
        const cria = f.nuevoAgente(f.esp.pecari, sx + 1.5, sy, sz + 0.5, J.horaAbs); cria.etapa = 'cria'; cria.escala = 0.55;
        for (const a of [madre, cria]) { a.manada = man; man.miembros.push(a); }
        f.manadas.push(man);
        r.madreDefiende = f.golpear(madre, j.pos[0], j.pos[2]);
        r.criaHuye = !cria.defensa && cria.alarma === 1;
        for (let i = 0; i < 240; i++) {
          f.actualizar(1 / 60, { horaAbs: J.horaAbs, t: i / 60, jugador: { pos: j.pos, agachado: false, corriendo: false, quieto: true } });
          actualizarBarras(1 / 60);
        }
        r.vidaTrasEmbestidas = +J.barras.vida.toFixed(1);
        r.ultimaCausa = J.barras.ultimaCausa;
        // Movil 1.2 — pecari de labios blancos: un adulto timido SOLO huye;
        // con 3 adultos de su manada cerca, encara (defensa en grupo)
        const lejos = sx + 40;
        const s2 = f.suelo(lejos, sz, j.pos[1] + 2) ?? sy;
        const lsolo = f.nuevoAgente(f.esp.pecari_labios, lejos + 0.5, s2, sz + 0.5, J.horaAbs); lsolo.audacia = 0.3;
        r.labiosSoloHuye = !f.golpear(lsolo, j.pos[0], j.pos[2]);
        const man2 = { id: 998, miembros: [], casa: { x: lejos, z: sz }, cx: lejos, cz: sz, alarma: 0 };
        for (let i = 0; i < 4; i++) { const a = f.nuevoAgente(f.esp.pecari_labios, lejos + 0.5 + i, s2, sz + 3.5, J.horaAbs); a.audacia = 0.3; a.manada = man2; man2.miembros.push(a); }
        r.labiosGrupoDefiende = f.golpear(man2.miembros[0], j.pos[0], j.pos[2]) && man2.miembros.every(a => a.defensa);
        // Colibri en torpor: un golpe lo mata y deja cadaver; despierto huye
        const ave = f.nuevoAgente(f.esp.colibri, lejos, s2 + 2, sz, J.horaAbs);
        f.golpear(ave, j.pos[0], j.pos[2]); r.colibriDespiertoHuye = !ave.muerto && ave.alarma === 1;
        ave.regimen = 'TORPOR_PROFUNDO'; f.horaAbs = J.horaAbs;
        f.golpear(ave, j.pos[0], j.pos[2]); r.colibriTorporMuere = ave.muerto && f.cadaveres.length > 0;
        f.agentes = f.agentes.filter(a => !a.muerto && a !== lsolo && !man2.miembros.includes(a));
      }
      // ⭐ Movil 1.3 — nado, aire y entrenamiento (Barras.h y PhysicsSystem.h)
      Object.assign(r, pruebaNadoYAire());
      r.inv = Object.fromEntries(Object.entries(inv).filter(([, v]) => v).map(([k, v]) => [BLOQUES[k].nombre, v]));
      $('prueba').textContent = JSON.stringify(r);
      document.title = 'LISTO';
      return;
    }
    // ?abrir=fabricar abre el recetario con algo de material (revision visual)
    if (params.has('abrir')) {
      Object.assign(J.inv, { [B.PINO]: 3, [B.TABLONES_ENCINO]: 2, [B.HOJAS_OYAMEL]: 5, [B.TIERRA]: 2 });
      J.barras.vida = 63; J.barras.energia = 35; J.barras.aire = 60; J.barras.resistencia = 35;
      pintarBarras();
      if (params.get('abrir') === 'fabricar') { abrirInventario(); elegirPestana('fabricar'); }
    }
    // ⭐ Movil 1.3: ?agua=1 mete al jugador buceando en una piscina (captura del
    // HUD: aire bajando, "Buceando"); &agua=2 lo deja flotando en la superficie.
    if (params.has('agua')) {
      const P = crearPiscina(), j = J.jugador;
      const buceando = params.get('agua') !== '2';
      j.pos = [P.x0 + 1.5, buceando ? P.sup - 6 : P.sup - 1, P.z0 + 1.5]; j.vel = [0, 0, 0]; j.yaw = -Math.PI / 2; j.pitch = buceando ? -0.25 : 0.1;
      for (let i = 0; i < 300; i++) { j.actualizar(1 / 60, J.mundo, { mx: 0, mz: buceando ? 0.6 : 0, correr: buceando, bajar: buceando }, false); actualizarBarras(1 / 60); }
      for (const [k, c] of J.mundo.chunks) if (c.sucio) { render.subir(c, mallar(J.mundo, c)); c.sucio = false; }
      if (buceando) ctrl.agachadoToggle = true;   // sigue hundido mientras corre el reloj de la captura
      pintarBarras();
    }
    // ?ver=1 pone un pecari y un colibri frente a la camara (revision visual)
    if (params.has('ver')) {
      const j = J.jugador, f = J.fauna;
      j.volando = true; j.pos[1] += 1.6;
      const fx = -Math.sin(j.yaw), fz = -Math.cos(j.yaw);
      const px = j.pos[0] + fx * 3.2, pz = j.pos[2] + fz * 3.2;
      const s = f.suelo(Math.floor(px), Math.floor(pz), J.mundo.alturaTerreno(Math.floor(px), Math.floor(pz)) + 1) ?? j.pos[1];
      const p = f.nuevoAgente(f.esp.pecari, px - fz * 0.8, s, pz + fx * 0.8, J.horaAbs);
      p.yaw = j.yaw + 2.2; p.confianza = 1; p.tDecision = 1e9; p.comp = { id: 'VER', accion: 'nada' };
      const c = f.nuevoAgente(f.esp.colibri, j.pos[0] + fx * 1.3 + fz * 0.35, j.pos[1] + 1.2, j.pos[2] + fz * 1.3 - fx * 0.35, J.horaAbs);
      c.yaw = j.yaw - 2.0; c.tDecision = 1e9; c.comp = { id: 'VER', accion: 'nada' }; c.regimen = 'VUELO_ESTACIONARIO';
      // Movil 1.2 (?ver=2): ademas las especies nuevas, un nido con huevos,
      // un colibri dormido en torpor y un cadaver
      if (params.get('ver') === '2') {
        const fijo = (a, yaw) => { a.yaw = yaw; a.tDecision = 1e9; a.comp = { id: 'VER', accion: 'nada' }; a.confianza = 1; return a; };
        const sueloEn = (x, z) => f.suelo(Math.floor(x), Math.floor(z), J.mundo.alturaTerreno(Math.floor(x), Math.floor(z)) + 1) ?? j.pos[1] - 1.6;
        const lx = px + fz * 1.0, lz = pz - fx * 1.0;
        fijo(f.nuevoAgente(f.esp.pecari_labios, lx, sueloEn(lx, lz), lz, J.horaAbs), j.yaw + 1.0);
        const r = fijo(f.nuevoAgente(f.esp.garganta_rubi, j.pos[0] + fx * 1.3 - fz * 0.05, j.pos[1] + 1.25, j.pos[2] + fz * 1.3 + fx * 0.05, J.horaAbs), j.yaw - 2.0);
        r.sexo = 'macho'; r.escala = 1; r.regimen = 'VUELO_ESTACIONARIO';
        const b = fijo(f.nuevoAgente(f.esp.berilo, j.pos[0] + fx * 1.3 - fz * 0.45, j.pos[1] + 1.2, j.pos[2] + fz * 1.3 + fx * 0.45, J.horaAbs), j.yaw - 2.0);
        b.sexo = 'macho'; b.escala = 1; b.regimen = 'VUELO_ESTACIONARIO';
        // nido con dos huevos y, al lado, una hembra dormida en torpor
        const nx = j.pos[0] + fx * 1.5 - fz * 0.25 - 0.5, nz = j.pos[2] + fz * 1.5 + fx * 0.25 - 0.5, ny = j.pos[1] + 0.85;
        f.nidos.push({ x: nx, y: ny, z: nz, esp: f.esp.colibri, madre: null, etapa: 'huevos', t: 1, frio: 0, huevos: 2, pollos: 0 });
        const d = fijo(f.nuevoAgente(f.esp.colibri, nx + 0.5 - fz * 0.35, ny + 0.05, nz + 0.5 + fx * 0.35, J.horaAbs), j.yaw - 1.2);
        d.sexo = 'hembra'; d.posada = true; d.regimen = 'TORPOR_PROFUNDO'; d.ahuecado = 1.12;
        // cadaver de pecari tumbado en el suelo
        const cx = px - fz * 2.0 + fx * 0.6, cz = pz + fx * 2.0 + fz * 0.6;
        const m = f.nuevoAgente(f.esp.pecari, cx, s, cz, J.horaAbs); m.yaw = j.yaw + 0.4;
        f.horaAbs = J.horaAbs;
        f.morir(m, 'prueba visual'); f.agentes = f.agentes.filter(a => !a.muerto);
        f.eventos.length = 0;
        f.nidos[0].madre = null;
        // &vista=suelo: mirar hacia abajo para ver el suelo (cadaver y pecaries)
        if (params.get('vista') === 'suelo') j.pitch = -0.3;
      }
      J.ver = true;
    }
    const sim = +(params.get('sim') || 0);
    const salida = { version: VERSION, chunks: J.mundo.chunks.size, gen: J.mundo.gen };
    // ⭐ 1.3: &flujo=1 — se abre una zanja de 6 bloques desde la orilla mas
    // cercana y se deja correr el agua 60 pasos (12 s de juego)
    if (params.has('flujo')) {
      const m = J.mundo, p = J.jugador.pos;
      let orilla = null;
      busca: for (let r = 1; r < 40; r++) for (let dz = -r; dz <= r; dz++) for (let dx = -r; dx <= r; dx++) {
        if (Math.max(Math.abs(dx), Math.abs(dz)) !== r) continue;
        const x = Math.floor(p[0]) + dx, z = Math.floor(p[2]) + dz, s = m.alturaSuperficie(x, z);
        if (m.get(x, s, z) === B.AGUA && SOLIDO[m.get(x + 1, s, z)]) { orilla = [x + 1, s, z]; break busca; }
      }
      if (orilla) {
        const [x, y, z] = orilla;
        for (let k = 0; k < 6; k++) { m.set(x + k, y, z, B.AIRE); m.set(x + k, y + 1, z, B.AIRE); }
        const t0 = performance.now(); let celdas = 0;
        for (let k = 0; k < 60; k++) celdas += m.procesarAgua();
        const niveles = [];
        for (let k = 0; k < 6; k++) niveles.push(BLOQUES[m.get(x + k, y, z)].nivel ?? 0);
        salida.flujo = { orilla, niveles, celdas, ms: +(performance.now() - t0).toFixed(1), cola: m.aguaCola.size };
      } else salida.flujo = 'sin orilla cerca';
    }
    // ⭐ 1.3: censo de bloques en los chunks cargados (solo los que no son los de siempre de gen 1)
    if (params.has('censo')) {
      const n = {};
      for (const ch of J.mundo.chunks.values()) for (let i = 0; i < ch.datos.length; i++) { const id = ch.datos[i]; if (id > B.PALO || id === B.CARBON) n[id] = (n[id] || 0) + 1; }
      salida.censo = Object.fromEntries(Object.entries(n).sort((a, b) => b[1] - a[1]).map(([k, v]) => [BLOQUES[k].nombre + (BLOQUES[k].forma === 'agua' ? ' ' + BLOQUES[k].nivel : ''), v]));
      salida.bioma = NOMBRE_BIOMA[J.mundo.bioma(Math.floor(J.jugador.pos[0]), Math.floor(J.jugador.pos[2]))];
    }
    if (sim) {
      // Poblar alrededor del jugador real y luego simular lejos de el (sin amenaza)
      J.fauna.poblar(J.jugador.pos[0], J.jugador.pos[2], J.horaAbs);
      // Movil 1.2: &pareja=<especie> suelta un macho y una hembra junto al
      // jugador para ejercitar el nido (cortejo -> nido -> huevos -> pollos)
      if (params.get('pareja')) {
        const e = J.fauna.esp[params.get('pareja')], j = J.jugador;
        for (const sexo of ['macho', 'hembra']) {
          const a = J.fauna.nuevoAgente(e, j.pos[0] + (sexo === 'macho' ? 2 : -2), j.pos[1] + 2, j.pos[2] + 1, J.horaAbs);
          a.sexo = sexo; a.escala = e.cuerpo.escala_sexo?.[sexo] ?? 1; a.nec.proteina = 0.9; a.nec.grasa = 0.6;
        }
      }
      // &manada=<especie terrestre>: fuerza una manada junto al jugador (el de
      // labios blancos es raro y casi nunca sale en una semilla al azar)
      if (params.get('manada')) {
        const j = J.jugador;
        J.fauna.crearManada(J.fauna.esp[params.get('manada')], j.pos[0], j.pos[2], 'prueba', J.horaAbs, 'BOSQUE');
        J.fauna.contar();
      }
      const antes = J.fauna.resumen();
      const conducta = {};
      const muestras = Math.ceil(sim / 30);
      const traza = [], trazaP = [], nidosVistos = {}, enNido = { si: 0, n: 0 };
      for (let k = 0; k < muestras; k++) {
        simular(30);
        for (const a of J.fauna.agentes) { const id = a.esp.id + ':' + (a.comp?.id || '-'); conducta[id] = (conducta[id] || 0) + 1; }
        const c = J.fauna.agentes.find(a => a.esp.locomocion === 'vuelo');
        const pc = J.fauna.agentes.filter(a => a.esp.locomocion === 'terrestre').sort((p, q) => q.nec.sed - p.nec.sed)[0];
        // la meta medida (~60 % en el nido) es de dia: de noche duerme encima
        const hDia = J.horaAbs % 24;
        for (const n of J.fauna.nidos) { const k = n.esp.id + ':' + n.etapa; nidosVistos[k] = (nidosVistos[k] || 0) + 1; if (n.etapa !== 'construccion' && hDia > 7 && hDia < 18) { if (n.madreEn) enNido.si++; enNido.n++; } }
        if (pc && k % 4 === 1) trazaP.push([(J.horaAbs % 24).toFixed(1), pc.id, pc.comp?.id.slice(0, 9), +pc.nec.sed.toFixed(2), +pc.nec.hambre.toFixed(2), pc.mem.de('agua').length, pc.mem.de('comida').map(l => l.bloque).join('/'), pc.mem.vetos.size, Math.round(pc.x), Math.round(pc.z), Math.round(pc.temp ?? 0), pc.accion.objetivo ? 'obj' : '-']);
        if (c && k % 2 === 1) traza.push([(J.horaAbs % 24).toFixed(1), +c.nec.azucar.toFixed(2), +c.nec.grasa.toFixed(2), +(c.deficit ?? 0).toFixed(2), c.torporTipo[7] || 'N', c.regimen.slice(0, 9), +(c.temp ?? 0).toFixed(0), c.comp?.id.slice(0, 10)]);
      }
      salida.traza = traza.slice(0, 48);
      salida.trazaP = trazaP.slice(0, 30);
      salida.muertes = J.fauna.eventos.filter(e => e.startsWith('Murió'));
      salida.registro = J.fauna.registroMuertes;
      const aves = J.fauna.agentes.filter(a => a.esp.locomocion === 'vuelo');
      salida.antes = antes; salida.despues = J.fauna.resumen(); salida.conductas = conducta;
      salida.horaFinal = (J.horaAbs % 24).toFixed(2);
      // Movil 1.2: vida (nidos por etapa muestreados cada 30 s, fraccion de
      // muestras con la madre en el nido, volantones, fracasos, cadaveres)
      salida.vida = { estad: J.fauna.estad, nidosMuestreados: nidosVistos, madreEnNido: enNido.n ? +(enNido.si / enNido.n).toFixed(2) : null, madreEnNidoDiaExacto: J.fauna.estad.hDiaNido ? +(J.fauna.estad.hDiaEnNido / J.fauna.estad.hDiaNido).toFixed(2) : null, nidosAhora: J.fauna.nidos.map(n => n.esp.id + ':' + n.etapa), cadaveres: J.fauna.cadaveres.length, juveniles: aves.filter(a => a.etapa === 'juvenil').length, topeColibries: aves.length };
      salida.pecaries = J.fauna.agentes.filter(a => a.esp.locomocion === 'terrestre').slice(0, 4).map(a => ({ c: a.comp?.id, h: +a.nec.hambre.toFixed(2), s: +a.nec.sed.toFixed(2), f: +a.nec.fatiga.toFixed(2), mem: a.mem.lugares.length }));
      salida.colibries = aves.slice(0, 4).map(a => ({ c: a.comp?.id, reg: a.regimen, az: +a.nec.azucar.toFixed(2), gr: +a.nec.grasa.toFixed(2), flores: a.flores.length, noche: Object.fromEntries(Object.entries(a.nocheStats).map(([k, v]) => [k, +v.toFixed(2)])) }));
      salida.mods = Object.values(J.mundo.mods).reduce((n, m) => n + Object.keys(m).length, 0);
    }
    $('prueba').textContent = JSON.stringify(salida);
    document.title = 'LISTO';
  })();
} else mostrarMenu();
