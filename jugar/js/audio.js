// Sonidos sintetizados en el momento, como las pisadas del juego de PC
// (src/audio/FootstepSynth.h): ruido filtrado con envolvente distinta por
// material. Cero archivos de audio que descargar en el telefono.

const PERFIL = {
  pasto:  { f: 1400, q: 0.7, dur: 0.12, vol: 0.35 },
  tierra: { f: 700,  q: 0.8, dur: 0.11, vol: 0.4 },
  arena:  { f: 2600, q: 0.5, dur: 0.14, vol: 0.3 },
  piedra: { f: 900,  q: 3.5, dur: 0.07, vol: 0.45 },
  madera: { f: 420,  q: 5.0, dur: 0.09, vol: 0.5 },
  hojas:  { f: 3200, q: 0.4, dur: 0.16, vol: 0.25 },
};

export class Audio {
  constructor() { this.ctx = null; this.volumen = 0.6; this.ruido = null; }

  // Los navegadores solo dejan crear audio tras un gesto del jugador.
  despertar() {
    if (this.ctx) { if (this.ctx.state === 'suspended') this.ctx.resume(); return; }
    const C = window.AudioContext || window.webkitAudioContext;
    if (!C) return;
    this.ctx = new C();
    const n = this.ctx.sampleRate * 0.5;
    this.ruido = this.ctx.createBuffer(1, n, this.ctx.sampleRate);
    const d = this.ruido.getChannelData(0);
    for (let i = 0; i < n; i++) d[i] = Math.random() * 2 - 1;
  }

  golpe(material, fuerza = 1) {
    if (!this.ctx || this.volumen <= 0) return;
    const p = PERFIL[material] || PERFIL.piedra, c = this.ctx, t = c.currentTime;
    const src = c.createBufferSource(); src.buffer = this.ruido;
    src.playbackRate.value = 0.85 + Math.random() * 0.3;
    const fil = c.createBiquadFilter(); fil.type = 'bandpass'; fil.frequency.value = p.f * (0.9 + Math.random() * 0.2); fil.Q.value = p.q;
    const g = c.createGain();
    g.gain.setValueAtTime(0, t);
    g.gain.linearRampToValueAtTime(p.vol * fuerza * this.volumen, t + 0.006);
    g.gain.exponentialRampToValueAtTime(0.0008, t + p.dur);
    src.connect(fil).connect(g).connect(c.destination);
    src.start(t, Math.random() * 0.3, p.dur + 0.02);
  }

  // Ladrido de alarma del pecari: dos pulsos graves.
  ladrido() {
    if (!this.ctx || this.volumen <= 0) return;
    const c = this.ctx, t = c.currentTime;
    for (const k of [0, 0.16]) {
      const o = c.createOscillator(); o.type = 'sawtooth';
      o.frequency.setValueAtTime(230, t + k); o.frequency.exponentialRampToValueAtTime(120, t + k + 0.12);
      const g = c.createGain(); g.gain.setValueAtTime(0, t + k);
      g.gain.linearRampToValueAtTime(0.12 * this.volumen, t + k + 0.01);
      g.gain.exponentialRampToValueAtTime(0.0005, t + k + 0.13);
      const f = c.createBiquadFilter(); f.type = 'lowpass'; f.frequency.value = 900;
      o.connect(f).connect(g).connect(c.destination); o.start(t + k); o.stop(t + k + 0.15);
    }
  }

  // Zumbido de alas del colibri (el macho de pico ancho zumba al volar).
  zumbido(distancia) {
    if (!this.ctx || this.volumen <= 0 || distancia > 6) return;
    const c = this.ctx, t = c.currentTime;
    const o = c.createOscillator(); o.type = 'triangle'; o.frequency.value = 180 + Math.random() * 40;
    const g = c.createGain(); const v = 0.05 * this.volumen * (1 - distancia / 6);
    g.gain.setValueAtTime(0, t); g.gain.linearRampToValueAtTime(v, t + 0.05); g.gain.linearRampToValueAtTime(0, t + 0.35);
    o.connect(g).connect(c.destination); o.start(t); o.stop(t + 0.4);
  }
}
