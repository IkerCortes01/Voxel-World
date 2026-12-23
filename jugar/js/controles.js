// =============================================================================
// CONTROLES — pantalla tactil primero, teclado y raton tambien
// =============================================================================
// Telefono (horizontal):
//   * Mitad izquierda: joystick que aparece donde pones el pulgar. Llevarlo
//     hasta el borde del anillo = correr.
//   * Mitad derecha: arrastrar = mirar. Toque corto = colocar / interactuar.
//     Mantener sin mover = romper el bloque de la mira.
//   * Botones: saltar, agacharse, volar (creativo), romper, colocar,
//     observar animal, inventario, pausa. Barra de objetos tocable.
// PC: WASD, raton (clic en el juego para capturarlo), clic izq. romper,
//   clic der. colocar, rueda o 1-9 objeto, Espacio, Shift, Ctrl, E, F, Q, Esc.
//
// ⭐ Movil 1.3 — DOBLE TOQUE DE AVANZAR = CORRER (en tierra) / NADAR (en agua)
// PEDIDO: "si presionas W dos veces, empiezas a nadar, y gaste energia como si
// corrieras". Como src/player/InputManager.h: se mira el FLANCO (de suelto a
// pulsado), dos flancos dentro de la ventana encienden el sprint, que dura
// mientras se siga avanzando y se apaga al soltar.
//   Teclado: W W (ventana 0.35 s, MEDIDO del PC).
//   Tactil:  empujar el joystick hacia delante, soltar y volver a empujar
//            (ventana 0.45 s, ESTIMADO-MOVIL: el pulgar tarda mas que un
//            dedo en la tecla), o el boton » (correr / nadar): se enciende al
//            tocarlo y se apaga al dejar de avanzar, como soltar W.
//   En el agua el salto sube y agacharse hunde (como en el PC).
// =============================================================================
const VENTANA_TECLA = 0.35, VENTANA_TACTIL = 0.45;

export class Controles {
  constructor(lienzo, capa, opciones) {
    this.lienzo = lienzo; this.capa = capa; this.op = opciones;
    this.estado = { mx: 0, mz: 0, salto: false, bajar: false, correr: false, bajarVuelo: false, romper: false };
    this.dYaw = 0; this.dPitch = 0;
    this.eventos = [];          // 'colocar', 'inventario', 'pausa', 'volar', 'observar', {slot}
    this.teclas = new Set();
    this.agachadoToggle = false;
    this.correrToggle = false;
    this.dt = { antes: false, ultimo: -1000, activo: false, joy: false };   // doble toque de avanzar
    this.tactil = matchMedia('(pointer: coarse)').matches || 'ontouchstart' in window;
    this.punteros = new Map();
    this.joy = { id: null, x0: 0, y0: 0, x: 0, y: 0 };
    this.activo = false;
    this.base = document.getElementById('joy-base');
    this.pomo = document.getElementById('joy-pomo');
    this.instalar();
  }

  emitir(e) { this.eventos.push(e); }
  tomarEventos() { const e = this.eventos; this.eventos = []; return e; }

  instalar() {
    const c = this.capa;
    c.addEventListener('pointerdown', ev => this.abajo(ev));
    c.addEventListener('pointermove', ev => this.mueve(ev));
    c.addEventListener('pointerup', ev => this.arriba(ev));
    c.addEventListener('pointercancel', ev => this.arriba(ev, true));
    c.addEventListener('contextmenu', ev => ev.preventDefault());
    // Botones tactiles: data-boton="salto|bajar|volar|romper|colocar|observar|inventario|pausa"
    for (const b of document.querySelectorAll('[data-boton]')) {
      const tipo = b.dataset.boton;
      const mantener = tipo === 'salto' || tipo === 'romper' || tipo === 'bajarVuelo';
      b.addEventListener('pointerdown', ev => {
        ev.preventDefault(); ev.stopPropagation();
        b.setPointerCapture(ev.pointerId);
        b.classList.add('pulsado');
        if (navigator.vibrate && this.op.vibrar) navigator.vibrate(8);
        if (mantener) this.estado[tipo] = true;
        else if (tipo === 'bajar') { this.agachadoToggle = !this.agachadoToggle; b.classList.toggle('activo', this.agachadoToggle); }
        else if (tipo === 'correr') { this.correrToggle = !this.correrToggle; this.botonCorrer = b; b.classList.toggle('activo', this.correrToggle); }
        else this.emitir(tipo);
      });
      const soltar = ev => { b.classList.remove('pulsado'); if (mantener) this.estado[tipo] = false; };
      b.addEventListener('pointerup', soltar);
      b.addEventListener('pointercancel', soltar);
      b.addEventListener('contextmenu', ev => ev.preventDefault());
    }

    // Teclado
    addEventListener('keydown', ev => {
      if (!this.activo) return;
      if (ev.target instanceof HTMLInputElement) return;
      const k = ev.code;
      if (!this.teclas.has(k)) {
        if (k === 'KeyE') this.emitir('inventario');
        else if (k === 'Escape') this.emitir('pausa');
        else if (k === 'KeyF') this.emitir('volar');
        else if (k === 'KeyR') this.emitir('observar');
        else if (k.startsWith('Digit') && k !== 'Digit0') this.emitir({ slot: +k.slice(5) - 1 });
      }
      this.teclas.add(k);
      if (['Space', 'ArrowUp', 'ArrowDown', 'Tab'].includes(k)) ev.preventDefault();
    });
    addEventListener('keyup', ev => this.teclas.delete(ev.code));
    addEventListener('blur', () => { this.teclas.clear(); this.estado.romper = false; });

    // Raton
    this.lienzo.addEventListener('mousedown', ev => {
      if (!this.activo || this.tactilUltimo) return;
      if (document.pointerLockElement !== this.lienzo) { this.lienzo.requestPointerLock?.(); return; }
      if (ev.button === 0) this.estado.romper = true;
      if (ev.button === 2) this.emitir('colocar');
    });
    addEventListener('mouseup', ev => { if (ev.button === 0) this.estado.romper = false; });
    addEventListener('mousemove', ev => {
      if (document.pointerLockElement !== this.lienzo) return;
      const s = 0.0022 * this.op.sensibilidad;
      this.dYaw -= ev.movementX * s; this.dPitch -= ev.movementY * s * (this.op.invertirY ? -1 : 1);
    });
    addEventListener('wheel', ev => { if (this.activo && document.pointerLockElement === this.lienzo) this.emitir({ rueda: Math.sign(ev.deltaY) }); }, { passive: true });
  }

  abajo(ev) {
    if (!this.activo) return;
    if (ev.pointerType === 'mouse') { this.tactilUltimo = false; return; }
    this.tactilUltimo = true;
    ev.preventDefault();
    this.capa.setPointerCapture(ev.pointerId);
    const ancho = this.capa.clientWidth;
    if (ev.clientX < ancho * 0.42 && this.joy.id === null) {
      this.joy = { id: ev.pointerId, x0: ev.clientX, y0: ev.clientY, x: ev.clientX, y: ev.clientY };
      this.base.style.transform = `translate(${ev.clientX}px, ${ev.clientY}px)`;
      this.pomo.style.transform = `translate(${ev.clientX}px, ${ev.clientY}px)`;
      this.base.hidden = false; this.pomo.hidden = false;
      return;
    }
    const p = { x: ev.clientX, y: ev.clientY, x0: ev.clientX, y0: ev.clientY, t0: performance.now(), movido: 0, rompiendo: false };
    p.temporizador = setTimeout(() => { if (p.movido < 12) { p.rompiendo = true; this.estado.romper = true; if (navigator.vibrate && this.op.vibrar) navigator.vibrate(12); } }, 330);
    this.punteros.set(ev.pointerId, p);
  }

  mueve(ev) {
    if (!this.activo || ev.pointerType === 'mouse') return;
    if (ev.pointerId === this.joy.id) {
      this.joy.x = ev.clientX; this.joy.y = ev.clientY;
      return;
    }
    const p = this.punteros.get(ev.pointerId);
    if (!p) return;
    const dx = ev.clientX - p.x, dy = ev.clientY - p.y;
    p.x = ev.clientX; p.y = ev.clientY;
    p.movido += Math.abs(dx) + Math.abs(dy);
    const s = 0.0055 * this.op.sensibilidad;
    this.dYaw -= dx * s; this.dPitch -= dy * s * (this.op.invertirY ? -1 : 1);
  }

  arriba(ev, cancelado) {
    if (ev.pointerType === 'mouse') return;
    if (ev.pointerId === this.joy.id) {
      this.joy.id = null; this.base.hidden = true; this.pomo.hidden = true;
      return;
    }
    const p = this.punteros.get(ev.pointerId);
    if (!p) return;
    clearTimeout(p.temporizador);
    if (p.rompiendo) this.estado.romper = [...this.punteros.values()].some(q => q !== p && q.rompiendo);
    else if (!cancelado && p.movido < 12 && performance.now() - p.t0 < 300) this.emitir('colocar');
    this.punteros.delete(ev.pointerId);
  }

  // Lo llama el bucle cada frame: devuelve la entrada combinada.
  leer() {
    const e = this.estado, t = this.teclas;
    let mx = 0, mz = 0;
    if (t.has('KeyW') || t.has('ArrowUp')) mz += 1;
    if (t.has('KeyS') || t.has('ArrowDown')) mz -= 1;
    if (t.has('KeyD') || t.has('ArrowRight')) mx += 1;
    if (t.has('KeyA') || t.has('ArrowLeft')) mx -= 1;
    let correr = t.has('ControlLeft') || t.has('ControlRight');
    if (this.joy.id !== null) {
      const R = 58;
      let dx = this.joy.x - this.joy.x0, dy = this.joy.y - this.joy.y0;
      const d = Math.hypot(dx, dy);
      const lim = Math.min(d, R);
      const ux = d ? dx / d : 0, uy = d ? dy / d : 0;
      this.pomo.style.transform = `translate(${this.joy.x0 + ux * lim}px, ${this.joy.y0 + uy * lim}px)`;
      const m = d < 6 ? 0 : Math.min(1, (d - 6) / (R - 6));
      mx = ux * m; mz = -uy * m;
      if (d > R * 1.15 && -uy > 0.6) correr = true;
    }
    // Doble toque de avanzar (InputManager.h setForward). El joystick se
    // suelta entre los dos toques, asi que la ventana tactil se elige por
    // quien dio el primer toque.
    const adelante = mz > 0.5, ahora = performance.now() / 1000, D = this.dt;
    if (adelante && !D.antes) {
      const ventana = D.joy ? VENTANA_TACTIL : VENTANA_TECLA;
      if (ahora - D.ultimo <= ventana) { D.activo = true; D.ultimo = -1000; }
      else { D.ultimo = ahora; D.joy = this.joy.id !== null; }
    }
    if (!adelante && D.antes) {
      D.activo = false;
      if (this.correrToggle) { this.correrToggle = false; this.botonCorrer?.classList.remove('activo'); }
    }
    D.antes = adelante;
    if (D.activo || this.correrToggle) correr = true;
    const bajar = t.has('ShiftLeft') || t.has('ShiftRight') || this.agachadoToggle;
    return {
      mx, mz, correr,
      salto: e.salto || t.has('Space'),
      bajar,
      bajarVuelo: e.bajarVuelo || bajar,
      romper: e.romper,
      autoSalto: this.op.autoSalto && this.tactilUltimo !== false && this.tactil,
      tirar: t.has('KeyQ'),
    };
  }

  tomarMirada() { const r = [this.dYaw, this.dPitch]; this.dYaw = 0; this.dPitch = 0; return r; }

  soltarTodo() {
    this.estado.romper = false; this.estado.salto = false; this.estado.bajarVuelo = false;
    for (const p of this.punteros.values()) clearTimeout(p.temporizador);
    this.punteros.clear(); this.joy.id = null;
    this.dt.activo = false; this.dt.antes = false; this.correrToggle = false; this.botonCorrer?.classList.remove('activo');
    if (this.base) { this.base.hidden = true; this.pomo.hidden = true; }
    this.teclas.clear();
  }
}
