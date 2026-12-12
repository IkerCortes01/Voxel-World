// =============================================================================
// BARRAS DEL JUGADOR: VIDA, RESISTENCIA Y ENERGIA
// =============================================================================
// Traduccion directa de src/player/Barras.h del juego de PC (mismas constantes
// y las mismas reglas), para que la supervivencia se sienta igual:
//
//   VIDA (100)        CAIDA  mas de 3.5 bloques: 9 puntos por bloque de mas.
//                     AHOGO  20 s de aire bajo el agua; luego 6 por segundo.
//                     ANIMAL un animal que se defiende y lo alcanza.
//                     Vuelve sola tras 8 s sin dano si queda energia (>= 30).
//                     A cero, se desmaya y vuelve a su punto de partida.
//   RESISTENCIA (100) existe y se dibuja; en el juego de PC aun nada la mueve.
//   ENERGIA (100)     gasta: correr 7/s, nadar 3/s, golpear 1.2/s, salto 5.
//                     recarga: parado 9/s, con sigilo (agachado) 5/s.
//                     A cero queda AGOTADO: no corre hasta recuperar 20.
//
// En creativo nada baja.
// =============================================================================

export const BARRAS = {
  MAXIMO: 100, CAIDA_LIBRE: 3.5, DANO_POR_BLOQUE: 9, AIRE_SEG: 20, DANO_AHOGO: 6,
  SIN_DANO_PARA_CURAR: 8, CURA: 0.8, ENERGIA_PARA_CURAR: 30,
  GASTO_CORRER: 7, GASTO_NADAR: 3, GASTO_GOLPEAR: 1.2, GASTO_SALTO: 5,
  RECARGA_PARADO: 9, RECARGA_SIGILO: 5, ENERGIA_PARA_CORRER: 20,
};
const K = BARRAS;

export const CAUSAS = { CAIDA: 'la caída', AHOGO: 'ahogo', ANIMAL: 'un animal' };

export class Barras {
  constructor(guardado) {
    this.reponer();
    if (guardado) for (const k of ['vida', 'resistencia', 'energia', 'aire', 'agotado']) if (k in guardado) this[k] = guardado[k];
  }
  reponer() {
    this.vida = K.MAXIMO; this.resistencia = K.MAXIMO; this.energia = K.MAXIMO;
    this.aire = K.AIRE_SEG; this.sinDano = 99; this.golpe = 0; this.agotado = false; this.ultimaCausa = null;
  }
  guardar() { return { vida: this.vida, resistencia: this.resistencia, energia: this.energia, aire: this.aire, agotado: this.agotado }; }
  get sinVida() { return this.vida <= 0; }

  danar(puntos, causa) {
    if (!(puntos > 0) || this.vida <= 0) return;
    this.vida = Math.max(0, this.vida - puntos);
    this.sinDano = 0; this.golpe = 1; this.ultimaCausa = causa;
  }
  static danoDeCaida(bloques) { return bloques > K.CAIDA_LIBRE ? (bloques - K.CAIDA_LIBRE) * K.DANO_POR_BLOQUE : 0; }
  aterrizar(bloques) { this.danar(Barras.danoDeCaida(bloques), 'CAIDA'); }
  saltar() { this.gastar(K.GASTO_SALTO); }
  gastar(p) { this.energia = Math.max(0, this.energia - p); if (this.energia <= 0) this.agotado = true; }

  // e: { rapidez, corriendo, sigilo, enSuelo, nadando, bajoAgua, golpeando, volando, creativo }
  avanzar(dt, e) {
    if (!(dt > 0)) return;
    if (dt > 0.25) dt = 0.25;
    this.golpe = Math.max(0, this.golpe - dt * 2);
    if (e.creativo) { this.vida = this.energia = K.MAXIMO; this.aire = K.AIRE_SEG; this.agotado = false; this.sinDano = 99; return; }
    this.sinDano += dt;
    if (e.bajoAgua) {
      this.aire = Math.max(0, Math.min(this.aire, K.AIRE_SEG) - dt);
      if (this.aire <= 0) this.danar(K.DANO_AHOGO * dt, 'AHOGO');
    } else this.aire = Math.min(K.AIRE_SEG, this.aire + dt * 5);
    if (this.vida > 0 && this.sinDano >= K.SIN_DANO_PARA_CURAR && this.energia >= K.ENERGIA_PARA_CURAR)
      this.vida = Math.min(K.MAXIMO, this.vida + K.CURA * dt);
    const quieto = e.rapidez < 0.3;
    let cambio = 0;
    if (e.volando) cambio = 0;
    else if (e.nadando) cambio = quieto ? 0 : -K.GASTO_NADAR;
    else if (e.corriendo && !quieto) cambio = -K.GASTO_CORRER;
    else if (quieto && e.enSuelo) cambio = K.RECARGA_PARADO;
    else if (e.sigilo && e.enSuelo) cambio = K.RECARGA_SIGILO;
    if (e.golpeando) cambio = Math.min(cambio, 0) - K.GASTO_GOLPEAR;
    if (cambio < 0) this.gastar(-cambio * dt);
    else this.energia = Math.min(K.MAXIMO, this.energia + cambio * dt);
    if (this.agotado && this.energia >= K.ENERGIA_PARA_CORRER) this.agotado = false;
  }
}
