// =============================================================================
// CUERPOS 3D DE LA FAUNA — cajas a la medida, leidas del JSON
// =============================================================================
// Las medidas vienen en METROS de la anatomia investigada (13_PECARI_ANATOMIA
// "caja_m": centro y semiejes) y se pasan a bloques de 0.60 m, la escala del
// motor nativo (src/fauna/PecariModelo3D.h: LADO_BLOQUE_M = 0.60).
//
// Pocas cajas y bien proporcionadas en vez de una malla densa: en un telefono
// el pecari cuesta 144 triangulos y el colibri 108, y todo el reino animal
// visible sale en un solo draw call.
//
// Canales de animacion (campo "anim" de cada parte):
//   pata_a / pata_b  zancada en oposicion, amplitud segun velocidad
//   cabeza           baja al comer, beber u hozar
//   cresta           piloereccion (se eriza con la alarma)
//   ala_d / ala_i    aleteo; plegadas al perchar
//   cola             cabeceo en vuelo estacionario
// =============================================================================

const SOMBRA_CARA = [0.82, 0.82, 1.0, 0.55, 0.7, 0.7];   // +x -x +y -y +z -z
// Esquinas: bit0 = x, bit1 = y, bit2 = z.
const CARAS = [
  [1, 3, 7, 5], [0, 4, 6, 2], [2, 6, 7, 3], [0, 1, 5, 4], [4, 5, 7, 6], [0, 2, 3, 1],
];

export class GeometriaFauna {
  constructor() { this.cap = 65536; this.d = new Float32Array(this.cap); this.n = 0; }
  reset() { this.n = 0; }
  asegurar(m) {
    if (this.n + m <= this.cap) return;
    while (this.n + m > this.cap) this.cap *= 2;
    const d = new Float32Array(this.cap); d.set(this.d.subarray(0, this.n)); this.d = d;
  }
  resultado() { return this.d.subarray(0, this.n); }

  // Dibuja un agente. pose = { cabeza, cresta, echado, fasePaso, ampPaso, alas, cola }
  agente(esp, a, pose, colores) {
    const cuerpo = esp.cuerpo;
    // ahuecado: plumaje esponjado en torpor (x1.12, 23_COLIBRI_ANATOMIA "TORPOR")
    const s = (cuerpo.escala_visual ?? 1) * (a.escala ?? 1) * (a.ahuecado ?? 1) / (cuerpo.metros_por_bloque ?? 0.6);
    const th = a.yaw + Math.PI, ct = Math.cos(th), st = Math.sin(th);
    const pitchCuerpo = a.pitchCuerpo || 0, cpb = Math.cos(pitchCuerpo), spb = Math.sin(pitchCuerpo);
    // ⭐ Movil 1.2 — cadaver: el cuerpo tumbado de lado (giro alrededor del eje
    // largo, por el centro de la primera caja, que es el tronco).
    const roll = a.roll || 0, cr = Math.cos(roll), sr = Math.sin(roll), rp = roll ? cuerpo.partes[0].caja_m[1] : 0;
    const c8 = new Float32Array(24);
    this.asegurar(cuerpo.partes.length * 216);
    for (const p of cuerpo.partes) {
      const [cx, cy, cz, hx, hy, hz] = p.caja_m;
      let sy = 1, ang = 0, eje = 0, offY = 0;
      const piv = p.pivote_m || [cx, cy, cz];
      switch (p.anim) {
        case 'pata_a': ang = Math.sin(pose.fasePaso) * pose.ampPaso; eje = 0; break;
        case 'pata_b': ang = -Math.sin(pose.fasePaso) * pose.ampPaso; eje = 0; break;
        case 'cabeza': ang = pose.cabeza; eje = 0; break;
        case 'cresta': sy = 1 + 2.6 * pose.cresta; break;
        case 'ala_d': ang = pose.alas; eje = 2; break;
        case 'ala_i': ang = -pose.alas; eje = 2; break;
        case 'cola': ang = pose.cola; eje = 0; break;
      }
      // Echado: el cuerpo baja la altura de la pata y las patas se pliegan.
      const esPata = p.anim === 'pata_a' || p.anim === 'pata_b';
      if (pose.echado) {
        if (esPata) { sy *= 1 - 0.75 * pose.echado; }
        else offY = -0.16 * pose.echado;
      }
      const ca = Math.cos(ang), sa = Math.sin(ang);
      for (let k = 0; k < 8; k++) {
        let x = (k & 1 ? hx : -hx), y = (k & 2 ? hy : -hy) * sy, z = (k & 4 ? hz : -hz);
        if (esPata && pose.echado) y += hy * (1 - sy);       // se pliega hacia la cadera
        x += cx; y += cy; z += cz;
        // rotacion de la parte alrededor de su pivote
        if (ang !== 0) {
          let lx = x - piv[0], ly = y - piv[1], lz = z - piv[2];
          if (eje === 0) { const ny = ly * ca - lz * sa, nz = ly * sa + lz * ca; ly = ny; lz = nz; }
          else { const nx = lx * ca - ly * sa, ny = lx * sa + ly * ca; lx = nx; ly = ny; }
          x = lx + piv[0]; y = ly + piv[1]; z = lz + piv[2];
        }
        y += offY;
        // cabeceo de todo el cuerpo (vuelo)
        if (pitchCuerpo) { const ny = y * cpb - z * spb, nz = y * spb + z * cpb; y = ny; z = nz; }
        if (roll) { const ly = y - rp, nx = x * cr - ly * sr, ny = x * sr + ly * cr; x = nx; y = ny + rp; }
        x *= s; y *= s; z *= s;
        c8[k * 3] = a.x + x * ct + z * st;
        c8[k * 3 + 1] = a.y + y;
        c8[k * 3 + 2] = a.z - x * st + z * ct;
      }
      const col = typeof p.color === 'string' ? colores[p.color] : p.color;
      const d = this.d;
      for (let f = 0; f < 6; f++) {
        const q = CARAS[f], sh = SOMBRA_CARA[f];
        const r = col[0] * sh, g = col[1] * sh, b = col[2] * sh;
        for (const v of [q[0], q[1], q[2], q[0], q[2], q[3]]) {
          d[this.n++] = c8[v * 3]; d[this.n++] = c8[v * 3 + 1]; d[this.n++] = c8[v * 3 + 2];
          d[this.n++] = r; d[this.n++] = g; d[this.n++] = b;
        }
      }
    }
  }

  // ⭐ Movil 1.2 — caja suelta en coordenadas del mundo (nido, huevos, pollos).
  // Mismo formato que las partes: entra en el mismo draw call de la fauna.
  caja(cx, cy, cz, hx, hy, hz, col) {
    this.asegurar(216);
    const d = this.d;
    for (let f = 0; f < 6; f++) {
      const q = CARAS[f], sh = SOMBRA_CARA[f];
      const r = col[0] * sh, g = col[1] * sh, b = col[2] * sh;
      for (const v of [q[0], q[1], q[2], q[0], q[2], q[3]]) {
        d[this.n++] = cx + (v & 1 ? hx : -hx); d[this.n++] = cy + (v & 2 ? hy : -hy); d[this.n++] = cz + (v & 4 ? hz : -hz);
        d[this.n++] = r; d[this.n++] = g; d[this.n++] = b;
      }
    }
  }
}

// Contorno de un cubo (lineas) para el bloque apuntado.
export function contornoBloque(x, y, z, e = 0.003) {
  const a = [x - e, y - e, z - e], b = [x + 1 + e, y + 1 + e, z + 1 + e];
  const v = [];
  const P = (i) => [i & 1 ? b[0] : a[0], i & 2 ? b[1] : a[1], i & 4 ? b[2] : a[2]];
  const aristas = [[0, 1], [2, 3], [4, 5], [6, 7], [0, 2], [1, 3], [4, 6], [5, 7], [0, 4], [1, 5], [2, 6], [3, 7]];
  for (const [i, j] of aristas) { v.push(...P(i), 0.05, 0.05, 0.05, ...P(j), 0.05, 0.05, 0.05); }
  return new Float32Array(v);
}
