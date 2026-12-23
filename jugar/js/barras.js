// =============================================================================
// ⭐ BARRAS DEL JUGADOR: VIDA, RESISTENCIA, ENERGIA Y AIRE (Movil 1.3)
// =============================================================================
// PEDIDO: "añade todos los sistemas originales de la version de Computadora,
// adaptarlas para que funcionan igual pero en telefono".
// Traduccion completa de src/player/Barras.h del juego de PC: mismas
// constantes y mismas reglas. Lo unico que cambia son las COTAS del aire,
// porque el mundo del telefono es mas bajo (ver "EL AIRE", abajo).
//
//   VIDA (100)        CAIDA  mas de 3.5 bloques: 9 puntos por bloque de mas.
//                     AHOGO  sin aire bajo el agua: 6 por segundo.
//                     ANIMAL un animal que se defiende y lo alcanza.
//                     LAVA   dentro de ella, 25 por segundo.
//                     FUEGO  pegado a lava o a un horno encendido, 4/s.
//                     FRIO / CALOR  en "demasiado frio" o "demasiado calor", 1.5/s.
//                     Vuelve sola tras 8 s sin dano si queda energia (>= 30).
//                     A cero, se desmaya y vuelve a su punto de partida.
//   RESISTENCIA (0..100) se ENTRENA: empieza en 0; 20 saltos seguidos +3,
//                     1000 bloques corriendo +10, 400 nadando +5. Sin
//                     ejercicio, desde el dia 3 se pierde (2 por dia desde el 6)
//                     y el gasto crece un 5 % por dia (tope 35 %).
//   ENERGIA (80..150) maximo = 80 + 0.7 x resistencia; gasto x exp(-0.008 r).
//                     gasta: correr 7/s, NADAR (doble toque) 7/s como correr,
//                     golpear 1.2/s, salto 5. recarga: parado 9/s, sigilo 5/s,
//                     flotando quieto en la superficie 4/s.
//                     A cero queda AGOTADO: no corre ni nada hasta recuperar 20.
//   AIRE (0..100)     ver abajo.
//
// En creativo nada baja.
// =============================================================================

export const BARRAS = {
  MAXIMO: 100, CAIDA_LIBRE: 3.5, DANO_POR_BLOQUE: 9, AIRE_SEG: 20, DANO_AHOGO: 6,
  DANO_LAVA: 25, DANO_FUEGO: 4, FUEGO_CERCA: 0.6, DANO_TEMPERATURA: 1.5, TEMPERATURA_EXTREMA: 4.5,
  SIN_DANO_PARA_CURAR: 8, CURA: 0.8, ENERGIA_PARA_CURAR: 30,
  GASTO_CORRER: 7, GASTO_NADAR: 7, GASTO_GOLPEAR: 1.2, GASTO_SALTO: 5,
  RECARGA_PARADO: 9, RECARGA_SIGILO: 5, RECARGA_FLOTANDO: 4, ENERGIA_PARA_CORRER: 20,
  // ---- La resistencia (Barras.h, MEDIDO = las cifras del pedido en el PC) ----
  RESISTENCIA_MAX: 100, SALTOS_POR_PREMIO: 20, PREMIO_SALTOS: 3, RACHA_SALTOS_SEG: 4,
  BLOQUES_CORRER: 1000, PREMIO_CORRER: 10, BLOQUES_NADAR: 400, PREMIO_NADAR: 5,
  ENERGIA_BASE: 80, ENERGIA_POR_RESISTENCIA: 0.7, ENERGIA_TOPE: 150, CURVA_GASTO: 0.008,
  DIAS_GRACIA: 3, DIAS_PLENO: 6, PERDIDA_POR_DIA: 2, EJERCICIO_POR_DIA: 30,
  DESENTRENO_POR_DIA: 0.05, DESENTRENO_MAX: 0.35,
  // ---- ⭐ EL AIRE ----
  // PEDIDO (PC, 2026-12-22): "el Aire [...] al 100 cuando esta en tierra, y
  // entre mas profundo en agua y cuevas y mas profundo o lo mas alto de
  // altitud etc baje, solo en las partes bajas o normales esta al 100".
  //   Bajo el agua: 100/20 = 5/s justo bajo la superficie, x2 a 12 bloques,
  //   tope x3 (igual que el PC: los mares del telefono llegan a ~24 de hondo).
  //   Fuera: tiende al aire del LUGAR; lo recupera a 25/s y se enrarece a 3/s.
  //   Con poco aire fuera del agua, el gasto sube hasta +80 % y las recargas
  //   bajan a la mitad. No quita vida: eso solo el ahogo.
  AIRE_MAX: 100, AIRE_PROF_DOBLE: 12, AIRE_PROF_TOPE: 3, AIRE_RECUPERA: 25, AIRE_SE_ENRARECE: 3,
  AIRE_GASTO_EXTRA: 0.8, AIRE_RECARGA_MIN: 0.5,
  // ESTIMADO-MOVIL — las cotas, adaptadas al mundo del telefono:
  //   PC: mar en y=64, aire lleno hasta y=140 (76 sobre el mar) y 0.30 menos
  //   por bloque; los picos del PC suben ~100 bloques sobre esa cota.
  //   Telefono: mar en y=28, la montana empieza en y=54 y el pico mas alto es
  //   y=74 (H-6). Cota = 56 (justo sobre donde empieza la montana: playas,
  //   valles, llanuras y cerros quedan a 100) y, como sobre la cota solo hay
  //   ~18 bloques en vez de ~100, la pendiente se multiplica ~5.5: 1.6 por
  //   bloque -> en la cumbre (y=74) el aire baja a ~71, en vuelo alto al tope 35.
  AIRE_COTA_NORMAL: 56, AIRE_POR_BLOQUE_ALTO: 1.6, AIRE_MIN_ALTURA: 35,
  //   Cuevas: PC 16 bloques de roca encima no se notan y 0.8 menos por bloque
  //   mas. El subsuelo del telefono es la mitad de hondo (superficie ~30-50
  //   bloques sobre el lecho, frente a 64+ en el PC): 8 bloques y 1.6 por
  //   bloque, mismo tope 45 en el fondo de una cueva honda.
  AIRE_ROCA_NORMAL: 8, AIRE_POR_BLOQUE_ROCA: 1.6, AIRE_MIN_CUEVA: 45,
  // ---- La temperatura del cuerpo (Temperatura.h: escala -5..+5) ----
  // ESTIMADO-MOVIL: el telefono da grados (mundo.temperatura); se pasan a la
  // escala del PC con 20 °C = templado y 5 °C por nivel (-2.5 °C = "demasiado
  // frio", 42.5 °C = "demasiado calor"); en el agua, 2 niveles menos (PC). El
  // cuerpo sigue al ambiente con ~40 s de inercia (PC).
  TEMP_TEMPLADA_C: 20, TEMP_C_POR_NIVEL: 5, TEMP_AGUA: 2, TEMP_INERCIA_S: 40,
};
const K = BARRAS;
// Un mundo de antes del entrenamiento (Movil 1.2): la resistencia que da justo
// el maximo de 100 que tenia (PC: RESISTENCIA_MUNDO_VIEJO = 28.6).
export const RESISTENCIA_MUNDO_VIEJO = (K.MAXIMO - K.ENERGIA_BASE) / K.ENERGIA_POR_RESISTENCIA;

export const CAUSAS = { CAIDA: 'la caída', AHOGO: 'ahogo', ANIMAL: 'un animal', LAVA: 'la lava', FUEGO: 'el fuego', FRIO: 'el frío', CALOR: 'el calor' };

const cl = (v, a, b) => v < a ? a : v > b ? b : v;

// El aire del sitio (fuera del agua): `y` la altura de los pies, `roca` los
// bloques solidos encima de la cabeza hasta el cielo. (Barras.h aireDelLugar)
export function aireDelLugar(y, roca) {
  let a = K.AIRE_MAX;
  if (y > K.AIRE_COTA_NORMAL) a = Math.min(a, Math.max(K.AIRE_MIN_ALTURA, K.AIRE_MAX - (y - K.AIRE_COTA_NORMAL) * K.AIRE_POR_BLOQUE_ALTO));
  if (roca > K.AIRE_ROCA_NORMAL) a = Math.min(a, Math.max(K.AIRE_MIN_CUEVA, K.AIRE_MAX - (roca - K.AIRE_ROCA_NORMAL) * K.AIRE_POR_BLOQUE_ROCA));
  return a;
}
// Lo que baja por segundo bajo el agua con `profundidad` bloques de agua encima.
export function gastoDeAire(profundidad) {
  const k = 1 + Math.max(0, profundidad) / K.AIRE_PROF_DOBLE;
  return (K.AIRE_MAX / K.AIRE_SEG) * Math.min(K.AIRE_PROF_TOPE, k);
}
export const energiaMaxima = r => K.ENERGIA_BASE + K.ENERGIA_POR_RESISTENCIA * cl(r, 0, K.RESISTENCIA_MAX);
export const desentreno = d => Math.min(K.DESENTRENO_MAX, K.DESENTRENO_POR_DIA * Math.max(0, d));
export const factorGasto = (r, d) => Math.exp(-K.CURVA_GASTO * Math.max(0, r)) * (1 + desentreno(d));
export const perdidaPorDia = d => K.PERDIDA_POR_DIA * cl((d - K.DIAS_GRACIA) / (K.DIAS_PLENO - K.DIAS_GRACIA), 0, 1);
// Grados del telefono -> escala -5..+5 del PC (ver TEMP_* arriba).
export const nivelTermico = (gradosC, enAgua) => cl((gradosC - K.TEMP_TEMPLADA_C) / K.TEMP_C_POR_NIVEL - (enAgua ? K.TEMP_AGUA : 0), -6, 6);

export class Barras {
  constructor(guardado) {
    this.empezar(0);
    if (!guardado) return;
    if (guardado.v >= 2) {
      for (const k of ['vida', 'resistencia', 'energia', 'aire', 'agotado', 'cuerpo']) if (k in guardado) this[k] = guardado[k];
      if (guardado.entreno) for (const k of ['corrido', 'nadado', 'sinEjercicio']) if (k in guardado.entreno) this.entreno[k] = +guardado.entreno[k] || 0;
    } else {
      // Guardado de Movil 1.2: el aire eran segundos (0..20) y la resistencia
      // no se usaba (valia 100). Entra como un mundo viejo del PC.
      this.resistencia = RESISTENCIA_MUNDO_VIEJO;
      if ('vida' in guardado) this.vida = guardado.vida;
      if ('energia' in guardado) this.energia = guardado.energia;
      if ('agotado' in guardado) this.agotado = guardado.agotado;
      this.aire = K.AIRE_MAX;
    }
    this.resistencia = cl(+this.resistencia || 0, 0, K.RESISTENCIA_MAX);
    this.aire = cl(+this.aire || 0, 0, K.AIRE_MAX);
    this.energia = Math.min(this.energia, this.energiaMax);
  }
  // Un jugador nuevo, con la resistencia dada.
  empezar(r) {
    this.vida = K.MAXIMO; this.resistencia = cl(r, 0, K.RESISTENCIA_MAX);
    this.aire = K.AIRE_MAX; this.sinDano = 99; this.golpe = 0; this.agotado = false; this.ultimaCausa = null;
    this.cuerpo = 0;
    this.entreno = { corrido: 0, nadado: 0, sinEjercicio: 0, racha: 0, desdeSalto: 99 };
    this.energia = this.energiaMax;
  }
  // Despues de un desmayo: vida, aire y energia llenas. Lo entrenado se queda.
  reponer() {
    const r = this.resistencia, en = this.entreno;
    this.empezar(r);
    this.entreno = Object.assign(en, { racha: 0 });
  }
  guardar() {
    const e = this.entreno;
    return { v: 2, vida: this.vida, resistencia: this.resistencia, energia: this.energia, aire: this.aire, agotado: this.agotado, cuerpo: this.cuerpo,
      entreno: { corrido: e.corrido, nadado: e.nadado, sinEjercicio: e.sinEjercicio } };
  }
  get sinVida() { return this.vida <= 0; }
  get energiaMax() { return energiaMaxima(this.resistencia); }
  get gasto() { return factorGasto(this.resistencia, this.entreno.sinEjercicio); }

  danar(puntos, causa) {
    if (!(puntos > 0) || this.vida <= 0) return;
    this.vida = Math.max(0, this.vida - puntos);
    this.sinDano = 0; this.golpe = 1; this.ultimaCausa = causa;
  }
  static danoDeCaida(bloques) { return bloques > K.CAIDA_LIBRE ? (bloques - K.CAIDA_LIBRE) * K.DANO_POR_BLOQUE : 0; }
  aterrizar(bloques) { this.danar(Barras.danoDeCaida(bloques), 'CAIDA'); }
  // Un salto: gasta y entrena (20 seguidos dan +3). No se llama en creativo.
  saltar() {
    this.gastar(K.GASTO_SALTO * this.gasto);
    const en = this.entreno;
    en.racha = en.desdeSalto <= K.RACHA_SALTOS_SEG ? en.racha + 1 : 1;
    en.desdeSalto = 0;
    this.hacerEjercicio(0.5);
    if (en.racha >= K.SALTOS_POR_PREMIO) { en.racha = 0; this.ganar(K.PREMIO_SALTOS); }
  }
  gastar(p) { this.energia = Math.max(0, this.energia - p); if (this.energia <= 0) this.agotado = true; }
  ganar(p) { this.resistencia = Math.min(K.RESISTENCIA_MAX, this.resistencia + p); }
  hacerEjercicio(seg) { this.entreno.sinEjercicio = Math.max(0, this.entreno.sinEjercicio - seg / K.EJERCICIO_POR_DIA); }

  // e: { rapidez, corriendo (en agua: nadando con doble toque), sigilo, enSuelo,
  //      nadando (en agua honda), bajoAgua, enLava, fuego 0..1, temperatura °C,
  //      golpeando, volando, creativo, dias, profundidad, aireLugar }
  avanzar(dt, e) {
    if (!(dt > 0)) return;
    if (dt > 0.25) dt = 0.25;
    this.golpe = Math.max(0, this.golpe - dt * 2);
    if (e.creativo) { this.vida = K.MAXIMO; this.energia = this.energiaMax; this.aire = K.AIRE_MAX; this.agotado = false; this.sinDano = 99; return; }
    this.sinDano += dt;

    // --- La vida ---
    if (e.bajoAgua) {
      this.aire = Math.max(0, Math.min(this.aire, K.AIRE_MAX) - gastoDeAire(e.profundidad || 0) * dt);
      if (this.aire <= 0) this.danar(K.DANO_AHOGO * dt, 'AHOGO');
    } else {
      const lugar = cl(e.aireLugar ?? K.AIRE_MAX, 0, K.AIRE_MAX);
      if (this.aire < lugar) this.aire = Math.min(lugar, this.aire + dt * K.AIRE_RECUPERA);
      else this.aire = Math.max(lugar, this.aire - dt * K.AIRE_SE_ENRARECE);
    }
    if (e.enLava) this.danar(K.DANO_LAVA * dt, 'LAVA');
    else if ((e.fuego || 0) > K.FUEGO_CERCA) this.danar(K.DANO_FUEGO * e.fuego * dt, 'FUEGO');
    // La temperatura del cuerpo sigue a la del sitio con inercia (Temperatura.h)
    if (e.temperatura != null) {
      const amb = nivelTermico(e.temperatura, e.nadando || e.bajoAgua);
      this.cuerpo += (amb - this.cuerpo) * (1 - Math.exp(-dt / K.TEMP_INERCIA_S));
      if (this.cuerpo <= -K.TEMPERATURA_EXTREMA) this.danar(K.DANO_TEMPERATURA * dt, 'FRIO');
      if (this.cuerpo >= K.TEMPERATURA_EXTREMA) this.danar(K.DANO_TEMPERATURA * dt, 'CALOR');
    }
    if (this.vida > 0 && this.sinDano >= K.SIN_DANO_PARA_CURAR && this.energia >= K.ENERGIA_PARA_CURAR)
      this.vida = Math.min(K.MAXIMO, this.vida + K.CURA * dt);

    // --- La resistencia: el ejercicio la sube, los dias sin el la bajan ---
    const quieto = e.rapidez < 0.3, en = this.entreno;
    en.desdeSalto += dt;
    if (en.desdeSalto > K.RACHA_SALTOS_SEG) en.racha = 0;
    const corre = !e.nadando && !e.volando && e.corriendo && !quieto;
    const nada = e.nadando && !e.volando && e.corriendo && !quieto;
    if (corre) { en.corrido += e.rapidez * dt; while (en.corrido >= K.BLOQUES_CORRER) { en.corrido -= K.BLOQUES_CORRER; this.ganar(K.PREMIO_CORRER); } }
    if (nada) { en.nadado += e.rapidez * dt; while (en.nadado >= K.BLOQUES_NADAR) { en.nadado -= K.BLOQUES_NADAR; this.ganar(K.PREMIO_NADAR); } }
    if (corre || nada) this.hacerEjercicio(dt);
    if (e.dias > 0) {
      const d = Math.min(e.dias, 1);
      en.sinEjercicio += d;
      this.resistencia = Math.max(0, this.resistencia - perdidaPorDia(en.sinEjercicio) * d);
    }

    // --- La energia ---
    const maximo = this.energiaMax, lleno = maximo / K.MAXIMO, g = this.gasto;
    let cambio = 0;
    if (e.volando) cambio = 0;
    else if (e.nadando) {
      if (!quieto) cambio = e.corriendo ? -K.GASTO_NADAR * g : 0;      // chapotear, como andar
      else if (!e.bajoAgua) cambio = K.RECARGA_FLOTANDO * lleno;
    }
    else if (e.corriendo && !quieto) cambio = -K.GASTO_CORRER * g;
    else if (quieto && e.enSuelo) cambio = K.RECARGA_PARADO * lleno;
    else if (e.sigilo && e.enSuelo) cambio = K.RECARGA_SIGILO * lleno;
    if (e.golpeando) cambio = Math.min(cambio, 0) - K.GASTO_GOLPEAR * g;
    // El aire fino cansa (fuera del agua; bajo ella el aire es la apnea).
    if (!e.bajoAgua) {
      const falta = 1 - cl(this.aire, 0, K.AIRE_MAX) / K.AIRE_MAX;
      cambio *= cambio < 0 ? 1 + K.AIRE_GASTO_EXTRA * falta : 1 - (1 - K.AIRE_RECARGA_MIN) * falta;
    }
    if (cambio < 0) this.gastar(-cambio * dt);
    else this.energia += cambio * dt;
    this.energia = Math.min(maximo, this.energia);
    if (this.agotado && this.energia >= K.ENERGIA_PARA_CORRER) this.agotado = false;
  }
}
