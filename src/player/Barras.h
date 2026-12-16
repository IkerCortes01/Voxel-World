#pragma once

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

// ============================================================================
// ⭐ LAS TRES BARRAS DEL JUGADOR: VIDA, RESISTENCIA Y ENERGIA
// ============================================================================
// PEDIDO: "elimina el corazon y [...] pon 3 barras del lado izquierdo hasta
// arriba, una es de vida con 100 puntos, otra es de resistencia que es de 100,
// y la otra es de energia que es de 100".
//
//   VIDA (100)         "se gasta cuando el personaje recibe dano, como caer de
//                      gran altura o que un animal le haga dano etc, tu inventa
//                      las demas formas de perder vida":
//                        CAIDA   mas de 3,5 bloques: 9 puntos por bloque de mas
//                                (14,6 bloques la quitan entera).
//                        ANIMAL  un animal que se defiende y lo alcanza.
//                        AHOGO   20 s de aire bajo el agua; luego 6 por segundo.
//                        LAVA    dentro de ella, 25 por segundo.
//                        FUEGO   pegado a lava o a un horno encendido.
//                        FRIO / CALOR  en "demasiado frio" o "demasiado calor".
//                      Vuelve sola, despacio, si lleva 8 s sin recibir dano y
//                      le queda energia; durmiendo, mas deprisa. A cero, se
//                      desmaya (el motor lo devuelve a su punto de partida).
//
//   RESISTENCIA (0..100)  Ver "⭐ LA RESISTENCIA SE ENTRENA", abajo: empieza en
//                      0, sube con ejercicio y se pierde sin el.
//
//   ENERGIA (80..150)  "se gasta al correr, saltar, etc y se recarga sola al
//                      estar parado, dormido y caminando con sigilo":
//                        gasta   correr 7/s, nadar (doble toque de W) 3/s,
//                                golpear o picar 1,2/s, cada salto 5.
//                        recarga parado 9/s, dormido 16/s, con sigilo 5/s,
//                                flotando quieto en la superficie 4/s.
//                        Andar normal, o chapotear en agua honda sin nadar,
//                        ni gasta ni recarga.
//                      Los gastos son con resistencia 0 y entrenado; las
//                      recargas, por cada 100 de maximo (llenarla tarda lo
//                      mismo con cualquier maximo).
//                      A cero queda AGOTADO: no puede correr hasta recuperar 20.
//
// ============================================================================
// ⭐ LA RESISTENCIA SE ENTRENA (y se pierde)
// ============================================================================
// PEDIDO: "has que la resistencia al principio este en 0, y que solo se gane
// cuando corres o haces ejercicio fisico, por ejemplo, si saltas
// repetidamente, como 20 veces, ganas 3 de resistencia y duras mas tiempo
// saltando, y si corres una distancia de 1000 bloques, ganas 10 de
// resistencia para que cuando vuelvas a hacerlo, sea mas rapido, y emtre mas
// resistencia tenga, incrementara el maximo de energia y hara que tarde menos
// en gastarse exponencialmente, pero si el jugador no hace actividad fisica,
// pierde un poco de resistencia si no hace en 3-6 dia/noche y la energia poco
// a poco perdera su maximo y cunado tarde [en hacer ejercicio, se canse mas
// rapido]".
//
//   GANAR    20 saltos seguidos (menos de 4 s entre uno y otro)  +3
//            1000 bloques corriendo (se acumulan, aunque se pare) +10
//            400 bloques nadando (doble toque de W; unos 3 min, como los
//            1000 corriendo) +5
//            Tope 100. En creativo no se entrena.
//   EFECTO   maximo de energia = 80 + 0,7 x resistencia  (80 .. 150)
//            gasto x exp(-0,008 x resistencia)            (x1 .. x0,45)
//            Con 0 se aguanta 80 / 7 = 11 s corriendo (hoy 14 s); con 100,
//            150 / (7 x 0,45) = 48 s: tres veces y media mas.
//   PERDER   Cada dia/noche sin ejercicio suma; el ejercicio lo descuenta
//            (30 s de ejercicio borran un dia). Desde el dia 3 empieza a
//            perder resistencia y a partir del 6 pierde 2 por dia: el maximo
//            de energia baja con ella, poco a poco.
//            PEDIDO: "y que cuando tarde en hacer ejercicio, se canse mas
//            rapido": el gasto crece un 5 % por dia sin ejercicio, hasta un
//            35 % (a los 7 dias). Se va en cuanto vuelve a entrenar.
//   MUNDOS   La resistencia y lo entrenado se guardan con el mundo
//            (saves/<mundo>/entrenamiento.txt). Un mundo de antes de esto
//            entra con 28,6: la resistencia que da justo el maximo de 100
//            que tenia.
//
// En creativo nada baja. Cabecera sola, sin motor: tests/test_barras.cpp.
// ============================================================================

namespace BarrasJugador {

constexpr float MAXIMO = 100.0f;

constexpr float CAIDA_LIBRE = 3.5f;            // bloques que no duelen
constexpr float DANO_POR_BLOQUE = 9.0f;
constexpr float AIRE_SEG = 20.0f;
constexpr float DANO_AHOGO = 6.0f;             // por segundo, sin aire
constexpr float DANO_LAVA = 25.0f;
constexpr float DANO_FUEGO = 4.0f;             // por segundo, pegado a el
constexpr float FUEGO_CERCA = 0.6f;            // desde que cercania quema (0..1)
constexpr float DANO_TEMPERATURA = 1.5f;       // por segundo, en los extremos
constexpr float TEMPERATURA_EXTREMA = 4.5f;
constexpr float SIN_DANO_PARA_CURAR = 8.0f;
constexpr float CURA = 0.8f, CURA_DORMIDO = 2.5f;
constexpr float ENERGIA_PARA_CURAR = 30.0f;

constexpr float GASTO_CORRER = 7.0f, GASTO_NADAR = 3.0f, GASTO_GOLPEAR = 1.2f, GASTO_SALTO = 5.0f;
constexpr float RECARGA_PARADO = 9.0f, RECARGA_DORMIDO = 16.0f, RECARGA_SIGILO = 5.0f;
// PEDIDO: "al quedarce quieto y flotar en el agua, recarga energia". Menos que
// parado en tierra: flotar tambien es un poco de esfuerzo. Bajo el agua,
// quieto, ni gasta ni recarga (aguanta la respiracion).
constexpr float RECARGA_FLOTANDO = 4.0f;
constexpr float ENERGIA_PARA_CORRER = 20.0f;   // lo que hay que recuperar tras agotarse

// ---- LA RESISTENCIA ----
constexpr float RESISTENCIA_MAX = 100.0f;
constexpr int   SALTOS_POR_PREMIO = 20;        // "si saltas repetidamente, como 20 veces..."
constexpr float PREMIO_SALTOS = 3.0f;          // "...ganas 3 de resistencia"
constexpr float RACHA_SALTOS_SEG = 4.0f;       // mas que esto entre dos saltos corta la racha
constexpr float BLOQUES_CORRER = 1000.0f;      // "si corres una distancia de 1000 bloques..."
constexpr float PREMIO_CORRER = 10.0f;         // "...ganas 10 de resistencia"
constexpr float BLOQUES_NADAR = 400.0f;        // nadar a 2,2 b/s: 3 min, lo que 1000 corriendo
constexpr float PREMIO_NADAR = 5.0f;
constexpr float ENERGIA_BASE = 80.0f;          // el maximo con resistencia 0
constexpr float ENERGIA_POR_RESISTENCIA = 0.7f;// +70 con resistencia 100 (maximo 150)
constexpr float CURVA_GASTO = 0.008f;          // gasto x exp(-k r): x0,45 con 100
// Un mundo guardado antes de que hubiera entrenamiento: la resistencia que da
// el maximo de 100 de entonces.
constexpr float RESISTENCIA_MUNDO_VIEJO = (MAXIMO - ENERGIA_BASE) / ENERGIA_POR_RESISTENCIA;
// ---- EL DESENTRENAMIENTO ----
constexpr float DIAS_GRACIA = 3.0f;            // "si no hace en 3-6 dia/noche": empieza a perder...
constexpr float DIAS_PLENO = 6.0f;             // ...y desde aqui pierde a ritmo pleno
constexpr float PERDIDA_POR_DIA = 2.0f;        // "pierde un poco de resistencia"
constexpr float EJERCICIO_POR_DIA = 30.0f;     // segundos de ejercicio que borran un dia sin el
constexpr float DESENTRENO_POR_DIA = 0.05f;    // "se canse mas rapido": +5 % de gasto por dia...
constexpr float DESENTRENO_MAX = 0.35f;        // ...hasta +35 %

// Lo que el jugador ajusta en OPCIONES (secciones VIDA, ENERGIA y
// TEMPERATURA): multiplicadores sobre las constantes de arriba. Todos a 1 dan
// exactamente el juego de siempre (y lo que comprueban los tests).
struct Ajustes {
    float caidaLibre = 1.0f, danoCaida = 1.0f, aire = 1.0f, ahogo = 1.0f;
    float lava = 1.0f, fuego = 1.0f, temperatura = 1.0f, extrema = 1.0f;
    float esperaCurar = 1.0f, cura = 1.0f, curaDormido = 1.0f, danoGlobal = 1.0f;
    float gastoCorrer = 1.0f, gastoNadar = 1.0f, gastoGolpear = 1.0f, gastoSalto = 1.0f;
    float recargaParado = 1.0f, recargaDormido = 1.0f, recargaSigilo = 1.0f;
    float energiaCurar = 1.0f, energiaCorrer = 1.0f, recuperarAire = 1.0f;
};
inline Ajustes ajustes;

enum class Causa { NINGUNA, CAIDA, ANIMAL, AHOGO, LAVA, FUEGO, FRIO, CALOR };

struct Entradas {
    float rapidez = 0.0f;          // bloques/s en horizontal
    bool corriendo = false;        // en agua honda: nadando (el doble toque de W)
    bool sigilo = false;
    bool durmiendo = false;
    bool enSuelo = true;
    bool nadando = false;          // en agua honda (2 bloques): flota, chapotea o nada (no vadeando)
    bool bajoAgua = false;         // la cabeza bajo el agua
    bool enLava = false;
    bool golpeando = false;        // picando, talando o pegando
    bool volando = false;
    float fuego = 0.0f;            // 0..1: lo cerca que hay lava o un horno encendido
    float temperatura = 0.0f;      // -5 (demasiado frio) .. +5 (demasiado calor)
    bool creativo = false;
    float dias = 0.0f;             // dias/noche del mundo que han pasado en este paso
};

// Lo entrenado: se guarda con el mundo (ver texto() y leer()).
struct Entreno {
    float corrido = 0.0f;          // bloques corriendo hacia el siguiente premio
    float nadado = 0.0f;           // bloques nadando hacia el siguiente premio
    float sinEjercicio = 0.0f;     // dias/noche sin ejercicio (el ejercicio lo descuenta)
    int racha = 0;                 // saltos seguidos (no se guarda)
    float desdeSalto = 99.0f;      // segundos desde el ultimo salto (no se guarda)
};

// La energia maxima y el gasto, segun la resistencia (y los dias sin entrenar).
inline float energiaMaxima(float resistencia) {
    return ENERGIA_BASE + ENERGIA_POR_RESISTENCIA * (std::max)(0.0f, (std::min)(RESISTENCIA_MAX, resistencia));
}
inline float desentreno(float diasSinEjercicio) {
    return (std::min)(DESENTRENO_MAX, DESENTRENO_POR_DIA * (std::max)(0.0f, diasSinEjercicio));
}
inline float factorGasto(float resistencia, float diasSinEjercicio) {
    return std::exp(-CURVA_GASTO * (std::max)(0.0f, resistencia)) * (1.0f + desentreno(diasSinEjercicio));
}
// Lo que pierde de resistencia por dia, segun los dias que lleva sin ejercicio.
inline float perdidaPorDia(float diasSinEjercicio) {
    const float t = (diasSinEjercicio - DIAS_GRACIA) / (DIAS_PLENO - DIAS_GRACIA);
    return PERDIDA_POR_DIA * (std::max)(0.0f, (std::min)(1.0f, t));
}

struct Estado {
    float vida = MAXIMO, resistencia = 0.0f, energia = ENERGIA_BASE;
    float aire = AIRE_SEG;
    float sinDano = 99.0f;         // segundos desde el ultimo dano
    float golpe = 0.0f;            // 1 al recibir dano, se apaga en ~0,5 s (para el HUD)
    bool agotado = false;
    Causa ultimaCausa = Causa::NINGUNA;
    Entreno entreno;

    // Despues de un desmayo: vida, aire y energia llenas. Lo entrenado se queda.
    void reponer() {
        const float r = resistencia;
        const Entreno en = entreno;
        *this = Estado();
        resistencia = r;
        entreno = en;
        entreno.racha = 0;
        energia = energiaMax();
    }
    // Un jugador nuevo, o el de un mundo de antes, con la resistencia dada.
    void empezar(float conResistencia) {
        *this = Estado();
        resistencia = (std::max)(0.0f, (std::min)(RESISTENCIA_MAX, conResistencia));
        energia = energiaMax();
    }
    bool sinVida() const { return vida <= 0.0f; }
    bool puedeCorrer() const { return !agotado; }
    float energiaMax() const { return energiaMaxima(resistencia); }
    float gasto() const { return factorGasto(resistencia, entreno.sinEjercicio); }

    void danar(float puntos, Causa causa) {
        puntos *= ajustes.danoGlobal;
        if (!(puntos > 0.0f) || vida <= 0.0f) return;
        vida = (std::max)(0.0f, vida - puntos);
        sinDano = 0.0f;
        golpe = 1.0f;
        ultimaCausa = causa;
    }
    // Lo que quita caer `bloques` de alto.
    static float danoDeCaida(float bloques) {
        const float libre = CAIDA_LIBRE * ajustes.caidaLibre;
        return bloques > libre ? (bloques - libre) * DANO_POR_BLOQUE * ajustes.danoCaida : 0.0f;
    }
    void aterrizar(float bloques) { danar(danoDeCaida(bloques), Causa::CAIDA); }
    // Un salto: gasta y entrena (20 seguidos dan +3). El motor no lo llama en creativo.
    void saltar() {
        gastar(GASTO_SALTO * ajustes.gastoSalto * gasto());
        Entreno& en = entreno;
        en.racha = en.desdeSalto <= RACHA_SALTOS_SEG ? en.racha + 1 : 1;
        en.desdeSalto = 0.0f;
        hacerEjercicio(0.5f);
        if (en.racha >= SALTOS_POR_PREMIO) {
            en.racha = 0;
            ganar(PREMIO_SALTOS);
        }
    }
    void gastar(float puntos) {
        energia = (std::max)(0.0f, energia - puntos);
        if (energia <= 0.0f) agotado = true;
    }
    void ganar(float puntos) { resistencia = (std::min)(RESISTENCIA_MAX, resistencia + puntos); }
    // `segundos` de ejercicio: descuentan dias sin ejercicio.
    void hacerEjercicio(float segundos) {
        entreno.sinEjercicio = (std::max)(0.0f, entreno.sinEjercicio - segundos / EJERCICIO_POR_DIA);
    }

    void avanzar(float dt, const Entradas& e) {
        if (!(dt > 0.0f)) return;
        if (dt > 0.25f) dt = 0.25f;
        golpe = (std::max)(0.0f, golpe - dt * 2.0f);
        if (e.creativo) {
            vida = MAXIMO;
            energia = energiaMax();
            aire = AIRE_SEG;
            agotado = false;
            sinDano = 99.0f;
            return;
        }
        sinDano += dt;

        // --- La vida ---
        const Ajustes& a = ajustes;
        const float aireMax = AIRE_SEG * a.aire;
        if (e.bajoAgua) {
            aire = (std::max)(0.0f, (std::min)(aire, aireMax) - dt);
            if (aire <= 0.0f) danar(DANO_AHOGO * a.ahogo * dt, Causa::AHOGO);
        } else {
            aire = (std::min)(aireMax, aire + dt * 5.0f * a.recuperarAire);
        }
        if (e.enLava) danar(DANO_LAVA * a.lava * dt, Causa::LAVA);
        else if (e.fuego > FUEGO_CERCA) danar(DANO_FUEGO * a.fuego * e.fuego * dt, Causa::FUEGO);
        const float extrema = TEMPERATURA_EXTREMA * a.extrema;
        if (e.temperatura <= -extrema) danar(DANO_TEMPERATURA * a.temperatura * dt, Causa::FRIO);
        if (e.temperatura >= extrema) danar(DANO_TEMPERATURA * a.temperatura * dt, Causa::CALOR);
        if (vida > 0.0f && sinDano >= SIN_DANO_PARA_CURAR * a.esperaCurar) {
            if (e.durmiendo) vida += CURA_DORMIDO * a.curaDormido * dt;
            else if (energia >= ENERGIA_PARA_CURAR * a.energiaCurar) vida += CURA * a.cura * dt;
            vida = (std::min)(MAXIMO, vida);
        }

        // --- La resistencia: el ejercicio la sube, los dias sin el la bajan ---
        const bool quieto = e.rapidez < 0.3f;
        Entreno& en = entreno;
        en.desdeSalto += dt;
        if (en.desdeSalto > RACHA_SALTOS_SEG) en.racha = 0;
        const bool corre = !e.nadando && !e.volando && e.corriendo && !quieto;
        const bool nada = e.nadando && !e.volando && e.corriendo && !quieto;
        if (corre) {
            en.corrido += e.rapidez * dt;
            while (en.corrido >= BLOQUES_CORRER) { en.corrido -= BLOQUES_CORRER; ganar(PREMIO_CORRER); }
        }
        if (nada) {
            en.nadado += e.rapidez * dt;
            while (en.nadado >= BLOQUES_NADAR) { en.nadado -= BLOQUES_NADAR; ganar(PREMIO_NADAR); }
        }
        if (corre || nada) hacerEjercicio(dt);
        if (e.dias > 0.0f) {
            // Los dias cuentan enteros, con su noche (durmiendo tambien): "3-6
            // dia/noche". Un salto de reloj enorme cuenta como mucho un dia.
            const float d = (std::min)(e.dias, 1.0f);
            en.sinEjercicio += d;
            resistencia = (std::max)(0.0f, resistencia - perdidaPorDia(en.sinEjercicio) * d);
        }

        // --- La energia ---
        const float maximo = energiaMax(), lleno = maximo / MAXIMO, g = gasto();
        float cambio = 0.0f;
        if (e.durmiendo) cambio = RECARGA_DORMIDO * a.recargaDormido * lleno;
        else if (e.volando) cambio = 0.0f;
        else if (e.nadando) {
            if (!quieto) cambio = e.corriendo ? -GASTO_NADAR * a.gastoNadar * g : 0.0f;   // chapotear, como andar
            else if (!e.bajoAgua) cambio = RECARGA_FLOTANDO * a.recargaParado * lleno;
        }
        else if (e.corriendo && !quieto) cambio = -GASTO_CORRER * a.gastoCorrer * g;
        else if (quieto && e.enSuelo) cambio = RECARGA_PARADO * a.recargaParado * lleno;
        else if (e.sigilo && e.enSuelo) cambio = RECARGA_SIGILO * a.recargaSigilo * lleno;
        if (e.golpeando && !e.durmiendo) cambio = (std::min)(cambio, 0.0f) - GASTO_GOLPEAR * a.gastoGolpear * g;
        if (cambio < 0.0f) gastar(-cambio * dt);
        else energia = energia + cambio * dt;
        energia = (std::min)(maximo, energia);          // si el maximo baja, la energia con el
        if (agotado && energia >= ENERGIA_PARA_CORRER * a.energiaCorrer) agotado = false;
    }

    // ⭐ LO ENTRENADO, EN TEXTO (saves/<mundo>/entrenamiento.txt): una linea
    // "clave=valor" por dato. Lo que falte o no se entienda se queda como esta.
    std::string texto() const {
        char b[256];
        std::snprintf(b, sizeof(b), "resistencia=%.4f\ncorrido=%.3f\nnadado=%.3f\nsin_ejercicio=%.5f\n",
                      resistencia, entreno.corrido, entreno.nadado, entreno.sinEjercicio);
        return b;
    }
    void leer(const std::string& s) {
        size_t i = 0;
        while (i < s.size()) {
            size_t fin = s.find('\n', i);
            if (fin == std::string::npos) fin = s.size();
            const std::string linea = s.substr(i, fin - i);
            i = fin + 1;
            const size_t igual = linea.find('=');
            if (igual == std::string::npos) continue;
            const std::string clave = linea.substr(0, igual);
            const char* v = linea.c_str() + igual + 1;
            char* finNum = nullptr;
            const float x = std::strtof(v, &finNum);
            if (finNum == v || !std::isfinite(x)) continue;
            if (clave == "resistencia") resistencia = (std::max)(0.0f, (std::min)(RESISTENCIA_MAX, x));
            else if (clave == "corrido") entreno.corrido = (std::max)(0.0f, (std::min)(BLOQUES_CORRER, x));
            else if (clave == "nadado") entreno.nadado = (std::max)(0.0f, (std::min)(BLOQUES_NADAR, x));
            else if (clave == "sin_ejercicio") entreno.sinEjercicio = (std::max)(0.0f, (std::min)(365.0f, x));
        }
        energia = (std::min)(energia, energiaMax());
    }
};

inline const char* nombre(Causa c) {
    switch (c) {
        case Causa::CAIDA:  return "CAIDA";
        case Causa::ANIMAL: return "ANIMAL";
        case Causa::AHOGO:  return "AHOGO";
        case Causa::LAVA:   return "LAVA";
        case Causa::FUEGO:  return "FUEGO";
        case Causa::FRIO:   return "FRIO";
        case Causa::CALOR:  return "CALOR";
        default:            return "";
    }
}

}  // namespace BarrasJugador
