#pragma once

#include <array>
#include <cstdint>

// ============================================================================
// TEPORINGO o ZACATUCHE (Romerolagus diazi) -- MODELO 3D ANATOMICO
// ============================================================================
// La traduccion a geometria dibujable de 33_TEPORINGO_ANATOMIA.json.
//
// Cuatro capas de la MISMA criatura: la piel por fuera, el esqueleto que la
// sostiene, los organos que van dentro y el encefalo que los manda. Estan
// encajadas unas dentro de otras y los static_assert del final lo verifican.
//
// Header AUTOCONTENIDO: no depende de PecariModelo3D.h ni de nada del motor.
// Todo vive en Fauna::Teporingo para no chocar con los simbolos del pecari.
//
// ----------------------------------------------------------------------------
// DE DONDE SALEN LOS NUMEROS
// ----------------------------------------------------------------------------
// Cada constante lleva su confianza en comentario, con la misma escala que el
// resto del AI simulator: MEDIDO / DERIVADO / INFERIDO / ESTIMADO / AUSENTE.
//
//   LO QUE ESTA MEDIDO son las medidas EXTERNAS (cabeza-cuerpo, oreja, pata
//   trasera, cola oculta, masa) y lo que el animal tiene o no tiene a la
//   vista. Fuente: Handbook of the Mammals of the World vol. 6 (2016) y
//   Animal Diversity Web. La monografia primaria (Mammalian Species 360) NO
//   se pudo abrir; eso esta declarado en 30_TEPORINGO_BIOLOGIA.json.
//
//   LO QUE ES INFERIDO es la anatomia de familia: lo que tiene cualquier
//   leporido (cuatro incisivos superiores, ciego enorme, estomago simple).
//   No se verifico en un atlas de ESTA especie.
//
//   TODAS LAS CAJAS INTERNAS son ESTIMADO. No existe publicada -- o no se
//   localizo -- ninguna coordenada visceral ni osea de Romerolagus diazi.
//
// ----------------------------------------------------------------------------
// POR QUE HAY static_assert AL FINAL
// ----------------------------------------------------------------------------
// El error natural al modelar "un conejo chiquito" es deslizarse hacia el
// conejo comun (Sylvilagus): alargarle las orejas, ponerle la borla blanca de
// cola, estirarlo. El teporingo es justo lo contrario en esos tres rasgos, y
// los static_assert convierten ese deslizamiento en un error de compilacion.
// ============================================================================

namespace Fauna {
namespace Teporingo {

// ----------------------------------------------------------------------------
// ESCALA
// ----------------------------------------------------------------------------
// La anatomia se declara en METROS. El motor mide en BLOQUES de 0.60 m. La
// conversion ocurre solo aqui. (Se repite la constante en vez de incluir otro
// header: este archivo tiene que compilar solo.)

constexpr float LADO_BLOQUE_M = 0.60f;

constexpr float aBloques(float metros) { return metros / LADO_BLOQUE_M; }
constexpr float aMetros(float bloques) { return bloques * LADO_BLOQUE_M; }

constexpr float absf(float v) { return v < 0.0f ? -v : v; }
constexpr bool  casiIgual(float a, float b, float tol) { return absf(a - b) <= tol; }

// ----------------------------------------------------------------------------
// UNA CAJA ANATOMICA
// ----------------------------------------------------------------------------
// Centro y medias-dimensiones, igual que en el modelo del pecari, para que
// reflejar izquierda/derecha sea negar cx.
//
// Ejes:  +X derecha del animal   +Y arriba   +Z hacia el HOCICO
// Origen: punto medio entre las cuatro patas, a nivel del suelo.
struct Caja {
    float cx, cy, cz;      // centro, en metros desde el origen
    float hx, hy, hz;      // medias-dimensiones

    constexpr float ancho() const { return hx * 2.0f; }
    constexpr float alto()  const { return hy * 2.0f; }
    constexpr float largo() const { return hz * 2.0f; }

    constexpr float volumen() const { return ancho() * alto() * largo(); }

    constexpr float minX() const { return cx - hx; }
    constexpr float maxX() const { return cx + hx; }
    constexpr float minY() const { return cy - hy; }
    constexpr float maxY() const { return cy + hy; }
    constexpr float minZ() const { return cz - hz; }
    constexpr float maxZ() const { return cz + hz; }

    constexpr bool dentroDe(const Caja& o) const {
        return minX() >= o.minX() && maxX() <= o.maxX() &&
               minY() >= o.minY() && maxY() <= o.maxY() &&
               minZ() >= o.minZ() && maxZ() <= o.maxZ();
    }

    constexpr Caja espejo() const {
        return Caja{ -cx, cy, cz, hx, hy, hz };
    }
};

// ============================================================================
// EL EJEMPLAR MODELADO
// ============================================================================
// Un adulto medio, sin distinguir sexo (las hembras son mayores; ver abajo).

namespace Escala {
    // DERIVADO -- media de las medias por sexo MEDIDAS: macho 417 g, hembra
    // 536 g (Animal Diversity Web). Rango MEDIDO 387-602 g (HMW 2016).
    constexpr float MASA_KG        = 0.4765f;
    constexpr float MASA_MIN_KG    = 0.387f;   // MEDIDO (HMW 2016)
    constexpr float MASA_MAX_KG    = 0.602f;   // MEDIDO (HMW 2016)
    constexpr float MASA_MACHO_KG  = 0.417f;   // MEDIDO (ADW)
    constexpr float MASA_HEMBRA_KG = 0.536f;   // MEDIDO (ADW)

    // DERIVADO -- centro del rango MEDIDO de cabeza-cuerpo, 230-350 mm
    // (HMW 2016). ADW da longitud total 234-321 mm.
    constexpr float LARGO_CABEZA_CUERPO_M     = 0.290f;
    constexpr float LARGO_CABEZA_CUERPO_MIN_M = 0.230f;   // MEDIDO
    constexpr float LARGO_CABEZA_CUERPO_MAX_M = 0.350f;   // MEDIDO

    // MEDIDO -- 40-45 mm (HMW 2016). Otra fuente, no verificada, dice
    // "menos de 40 mm". Se modela 40 mm: la frontera entre ambas.
    constexpr float LARGO_OREJA_M     = 0.040f;
    constexpr float LARGO_OREJA_MAX_M = 0.045f;   // MEDIDO

    // DERIVADO -- centro del rango MEDIDO 40-55 mm (HMW 2016).
    constexpr float LARGO_PIE_TRASERO_M = 0.0475f;

    // LA COLA. Dos numeros distintos, y la diferencia ES el rasgo:
    //   - las vertebras caudales miden 12-31 mm (MEDIDO, HMW 2016), pero
    //   - quedan OCULTAS bajo la piel, como en las pikas (MEDIDO).
    // Por fuera no se ve nada. No hay borla.
    constexpr float LARGO_COLA_OSEA_M    = 0.0215f;  // DERIVADO: centro de 12-31 mm
    constexpr float LARGO_COLA_VISIBLE_M = 0.0f;     // MEDIDO: no visible en el adulto

    // AUSENTE -- no se localizo ninguna altura publicada. ESTIMADO a partir
    // de la silueta agazapada de un leporido de este largo.
    constexpr float ALTO_LOMO_M = 0.115f;
}

// Contraste con el conejo comun con el que convive. MEDIDO en Animal
// Diversity Web para Sylvilagus floridanus: longitud total 395-477 mm,
// masa 0.8-1.53 kg. Solo se usan los MINIMOS, como techo que el teporingo
// no debe alcanzar.
namespace Sylvilagus {
    constexpr float LARGO_TOTAL_MIN_M = 0.395f;   // MEDIDO (ADW, S. floridanus)
    constexpr float MASA_MIN_KG       = 0.800f;   // MEDIDO (ADW, S. floridanus)
}

// ============================================================================
// CAPA 1 -- FORMA EXTERNA
// ============================================================================

namespace Externo {

// --- EL TRONCO ---
// Compacto y redondeado. ESTIMADO: el largo sale de restar cabeza y hocico al
// largo cabeza-cuerpo; ancho y alto son reconstruccion.
constexpr Caja TRONCO = { 0.000f, 0.070f, -0.0075f, 0.050f, 0.045f, 0.1075f };

// --- LA CABEZA ---  ESTIMADO
constexpr Caja CABEZA = { 0.000f, 0.085f, 0.1275f, 0.029f, 0.031f, 0.0275f };

// --- EL HOCICO ---  ESTIMADO. Corto y romo.
constexpr Caja HOCICO = { 0.000f, 0.075f, 0.165f, 0.016f, 0.016f, 0.010f };

// --- LAS OREJAS: cortas y redondeadas ---
// El alto de la caja ES el largo MEDIDO de la oreja (40 mm). El ancho y el
// grosor son ESTIMADO. Nacen del borde superior de la cabeza.
constexpr float OREJA_ANCHO_M  = 0.024f;   // ESTIMADO
constexpr float OREJA_GROSOR_M = 0.006f;   // ESTIMADO
constexpr Caja OREJA_IZQUIERDA = { -0.016f, CABEZA.cy + CABEZA.hy + Escala::LARGO_OREJA_M * 0.5f, 0.108f,
                                   OREJA_ANCHO_M * 0.5f, Escala::LARGO_OREJA_M * 0.5f, OREJA_GROSOR_M * 0.5f };
constexpr Caja OREJA_DERECHA   = OREJA_IZQUIERDA.espejo();

// Que tan redonda es: ancho / largo. Una oreja de Sylvilagus es una lanceta
// larga; esta es casi una moneda. ESTIMADO (la descripcion "redondeada" es
// MEDIDA, el cociente no).
constexpr float OREJA_REDONDEZ = OREJA_ANCHO_M / Escala::LARGO_OREJA_M;   // 0.60

// Largo de la oreja respecto al cuerpo. DERIVADO. Con los extremos medidos,
// el cociente va de 40/350 = 0.11 a 45/230 = 0.196: nunca llega a 0.20.
constexpr float OREJA_SOBRE_CUERPO = Escala::LARGO_OREJA_M / Escala::LARGO_CABEZA_CUERPO_M;   // ~0.138
constexpr float OREJA_SOBRE_CUERPO_MAX = 0.20f;

// --- LOS OJOS ---  ESTIMADO. Laterales, como en todo leporido.
constexpr Caja OJO_IZQUIERDO = { -0.025f, 0.092f, 0.135f, 0.003f, 0.007f, 0.007f };
constexpr Caja OJO_DERECHO   = OJO_IZQUIERDO.espejo();

// --- LAS PATAS ---
// Patas y pies cortos (MEDIDO, cualitativo). Las cajas son ESTIMADO salvo el
// largo del pie trasero.
constexpr Caja PATA_DELANTERA_IZQ = { -0.028f, 0.0125f,  0.070f, 0.007f, 0.0125f, 0.008f };
constexpr Caja PATA_DELANTERA_DER = PATA_DELANTERA_IZQ.espejo();
constexpr Caja MUSLO_IZQ          = { -0.040f, 0.045f,  -0.075f, 0.014f, 0.033f,  0.030f };
constexpr Caja MUSLO_DER          = MUSLO_IZQ.espejo();
// El pie trasero apoya entero en el suelo; su largo es el MEDIDO.
constexpr Caja PIE_TRASERO_IZQ    = { -0.032f, 0.006f,  -0.070f, 0.008f, 0.006f,  Escala::LARGO_PIE_TRASERO_M * 0.5f };
constexpr Caja PIE_TRASERO_DER    = PIE_TRASERO_IZQ.espejo();

// INFERIDO -- formula digital de Leporidae; no verificada en esta especie.
constexpr int DEDOS_DELANTEROS = 5;
constexpr int DEDOS_TRASEROS   = 4;
// INFERIDO -- los leporidos tienen la planta cubierta de pelo, sin almohadillas.
constexpr bool PLANTAS_CON_ALMOHADILLAS = false;

// --- LA COLA ---
// No hay caja externa. A proposito. Ver Escala::LARGO_COLA_VISIBLE_M.
constexpr bool TIENE_BORLA_DE_COLA = false;   // MEDIDO: cola no visible

// --- EL PELAJE ---
// Corto y denso (MEDIDO). Dorso y flancos de pardo oscuro a negro, entrecano
// por la banda amarilla de cada pelo; pies ante claro por arriba (MEDIDO,
// cualitativo). Los valores RGB son ESTIMADO: nadie publico un color.
struct Color { std::uint8_t r, g, b; };
constexpr Color PELAJE_DORSO  = {  74,  58,  40 };   // ESTIMADO
constexpr Color PELAJE_VIENTRE = { 122, 104,  82 };  // ESTIMADO
constexpr Color PELAJE_PIES   = { 176, 156, 120 };   // ESTIMADO
constexpr int luminancia(Color c) { return (c.r * 299 + c.g * 587 + c.b * 114) / 1000; }

// Largo del pelo: AUSENTE. ESTIMADO para el sombreado.
constexpr float PELO_LARGO_M = 0.012f;

// Mamas. MEDIDO (HMW 2016): tres pares.
constexpr int PARES_DE_MAMAS = 3;

// Todo lo que se dibuja en la capa externa, en un solo arreglo.
constexpr std::array<Caja, 13> CAJAS = {{
    TRONCO, CABEZA, HOCICO,
    OREJA_IZQUIERDA, OREJA_DERECHA,
    OJO_IZQUIERDO, OJO_DERECHO,
    PATA_DELANTERA_IZQ, PATA_DELANTERA_DER,
    MUSLO_IZQ, MUSLO_DER,
    PIE_TRASERO_IZQ, PIE_TRASERO_DER
}};

// Medidas del conjunto, calculadas a partir de las cajas (no escritas a mano).
constexpr float LARGO_TOTAL_M = HOCICO.maxZ() - TRONCO.minZ();   // debe dar 0.29
constexpr float ALTO_TOTAL_M  = OREJA_IZQUIERDA.maxY();          // punta de la oreja
constexpr float ANCHO_TOTAL_M = MUSLO_DER.maxX() - MUSLO_IZQ.minX();

} // namespace Externo

// ============================================================================
// CAPA 2 -- ESQUELETO
// ============================================================================
// Ninguna medida osea de la especie se localizo. Cajas ESTIMADO; conteos
// INFERIDO de Leporidae.

namespace Esqueleto {

constexpr Caja CRANEO = { 0.000f, 0.086f, 0.1275f, 0.024f, 0.024f, 0.0265f };  // ESTIMADO

// --- LA SENA DEL ORDEN: cuatro incisivos superiores ---
// Los lagomorfos tienen DOS PARES de incisivos superiores: un segundo par
// pequeno ("de clavija") justo detras del primero. Un roedor tiene uno solo.
// INFERIDO: es el caracter diagnostico de Lagomorpha, no verificado en un
// craneo de esta especie.
constexpr int INCISIVOS_SUPERIORES = 4;
constexpr int INCISIVOS_INFERIORES = 2;
constexpr int CANINOS              = 0;
constexpr int PREMOLARES           = 10;   // 3/2 por lado
constexpr int MOLARES              = 12;   // 3/3 por lado
// INFERIDO -- formula de Leporidae 2/1, 0/0, 3/2, 3/3.
constexpr int TOTAL_DIENTES = INCISIVOS_SUPERIORES + INCISIVOS_INFERIORES +
                              CANINOS + PREMOLARES + MOLARES;   // 28

// Columna. INFERIDO del conejo domestico (C7 T12 L7); no verificado aqui.
constexpr int VERTEBRAS_CERVICALES = 7;
constexpr int VERTEBRAS_TORACICAS  = 12;
constexpr int VERTEBRAS_LUMBARES   = 7;
constexpr int PARES_COSTILLAS      = 12;   // DERIVADO: una por toracica

constexpr Caja CAJA_TORACICA = { 0.000f, 0.075f,  0.050f, 0.040f, 0.036f, 0.045f };  // ESTIMADO
constexpr Caja PELVIS        = { 0.000f, 0.075f, -0.080f, 0.030f, 0.022f, 0.028f };  // ESTIMADO

// --- LA COLA QUE NO SE VE ---
// Las vertebras caudales existen (12-31 mm, MEDIDO) pero quedan DENTRO del
// contorno del cuerpo. La caja tiene el largo medido y esta entera dentro
// del tronco: el static_assert de abajo es la traduccion literal de "oculta
// bajo la piel".
constexpr Caja COLA_OCULTA = { 0.000f, 0.085f, -0.103f, 0.004f, 0.004f, Escala::LARGO_COLA_OSEA_M * 0.5f };

// Miembro posterior. Cajas ESTIMADO.
constexpr Caja FEMUR_IZQ = { -0.036f, 0.055f, -0.070f, 0.005f, 0.020f, 0.008f };
constexpr Caja TIBIA_IZQ = { -0.036f, 0.030f, -0.082f, 0.004f, 0.018f, 0.006f };
// INFERIDO -- en los leporidos la fibula esta fusionada distalmente a la tibia.
constexpr bool TIBIA_Y_FIBULA_FUSIONADAS_DISTAL = true;

constexpr std::array<Caja, 8> CAJAS = {{
    CRANEO, CAJA_TORACICA, PELVIS, COLA_OCULTA,
    FEMUR_IZQ, FEMUR_IZQ.espejo(), TIBIA_IZQ, TIBIA_IZQ.espejo()
}};

} // namespace Esqueleto

// ============================================================================
// CAPA 3 -- ORGANOS
// ============================================================================
// Todo INFERIDO de la anatomia general de los leporidos (cualitativo) y
// ESTIMADO en dimensiones. No hay atlas visceral de la especie.

namespace Organos {

// --- EL CIEGO: el organo que explica al animal ---
// El teporingo vive de zacaton con ~70% de fibra y ~5% de proteina (MEDIDO,
// Martinez-Garcia et al. 2012). Un leporido no lo resuelve con un estomago
// de camaras, como el pecari, sino al reves: estomago SIMPLE y un ciego
// enorme donde fermenta la fibra, mas la reingestion de las heces blandas
// (cecotrofia; la coprofagia esta MEDIDA en la especie).
constexpr int  CAMARAS_ESTOMACALES   = 1;      // INFERIDO (Leporidae)
constexpr bool FERMENTACION_CECAL    = true;   // INFERIDO (Leporidae)
constexpr bool PRACTICA_CECOTROFIA   = true;   // MEDIDO (coprofagia, ADW)
constexpr bool ES_RUMIANTE           = false;  // INFERIDO (Leporidae)

constexpr Caja ESTOMAGO  = { -0.012f, 0.058f, -0.015f, 0.022f, 0.018f, 0.016f };  // ESTIMADO
constexpr Caja CIEGO     = {  0.008f, 0.052f, -0.058f, 0.032f, 0.022f, 0.026f };  // ESTIMADO
constexpr Caja INTESTINO = {  0.000f, 0.090f, -0.045f, 0.036f, 0.014f, 0.040f };  // ESTIMADO
constexpr Caja HIGADO    = {  0.006f, 0.062f,  0.008f, 0.028f, 0.022f, 0.012f };  // ESTIMADO

constexpr Caja CORAZON          = { -0.004f, 0.068f, 0.062f, 0.011f, 0.012f, 0.011f };  // ESTIMADO
constexpr Caja PULMON_IZQUIERDO = { -0.022f, 0.082f, 0.052f, 0.013f, 0.020f, 0.028f };  // ESTIMADO
constexpr Caja PULMON_DERECHO   = PULMON_IZQUIERDO.espejo();

constexpr Caja UROGENITAL = { 0.000f, 0.045f, -0.095f, 0.014f, 0.012f, 0.012f };  // ESTIMADO

constexpr std::array<Caja, 8> CAJAS = {{
    ESTOMAGO, CIEGO, INTESTINO, HIGADO,
    CORAZON, PULMON_IZQUIERDO, PULMON_DERECHO, UROGENITAL
}};

} // namespace Organos

// ============================================================================
// CAPA 4 -- ENCEFALO
// ============================================================================
// Ningun dato neuroanatomico de la especie. Cajas ESTIMADO.

namespace Encefalo {

constexpr Caja ENCEFALO          = { 0.000f, 0.094f, 0.118f, 0.013f, 0.011f, 0.016f };  // ESTIMADO
constexpr Caja BULBOS_OLFATORIOS = { 0.000f, 0.090f, 0.139f, 0.006f, 0.005f, 0.005f };  // ESTIMADO
constexpr Caja HIPOCAMPO         = { 0.000f, 0.092f, 0.112f, 0.008f, 0.005f, 0.006f };  // ESTIMADO

// INFERIDO -- el conejo domestico es lisencefalico (corteza lisa).
constexpr bool ES_GIRENCEFALICO = false;

// --- LA VOZ ---
// El rasgo de conducta que distingue a la especie de casi todos los demas
// leporidos: VOCALIZA, y mucho. Se han descrito hasta cinco tipos de llamada
// (MEDIDO, HMW 2016); solo tres tienen funcion identificable en las fuentes.
enum class Vocalizacion : std::uint8_t {
    ALARMA = 0,        // aguda y penetrante; dispara la huida a la madriguera
    CHILLIDO_SUAVE,    // mas bajo, de contacto
    ANGUSTIA_DE_CRIA   // la cria llama y la madre acude
};
constexpr int VOCALIZACIONES_DESCRITAS     = 5;   // MEDIDO ("hasta cinco")
constexpr int VOCALIZACIONES_IMPLEMENTADAS = 3;   // decision de modelado

// Alcances. ESTIMADO todos: no hay ninguna medida acustica publicada que se
// haya localizado.
constexpr float ALCANCE_ALARMA_M   = 40.0f;
constexpr float ALCANCE_CHILLIDO_M = 8.0f;
constexpr float ALCANCE_ANGUSTIA_M = 15.0f;

// Mapa mental: veredas, letrinas y refugios. El uso de veredas marcadas con
// letrinas esta MEDIDO; la capacidad es ESTIMADO.
constexpr int PUNTOS_MEMORIZADOS_MAX = 12;   // ESTIMADO

constexpr std::array<Caja, 3> CAJAS = {{ ENCEFALO, BULBOS_OLFATORIOS, HIPOCAMPO }};

} // namespace Encefalo

// ============================================================================
// DERIVADOS PARA EL MOTOR
// ============================================================================
// Salen de las cajas; no se escriben a mano. DERIVADO.

namespace Motor {
    constexpr float HOLGURA_M      = 0.02f;   // ESTIMADO
    constexpr float HITBOX_ANCHO_B = aBloques(Externo::ANCHO_TOTAL_M + HOLGURA_M);
    constexpr float HITBOX_ALTO_B  = aBloques(Externo::ALTO_TOTAL_M);
    constexpr float HITBOX_LARGO_B = aBloques(Externo::LARGO_TOTAL_M);

    // Velocidades. AUSENTE en la literatura; la unica pista es cualitativa
    // ("no es rapido, depende de la cobertura"). ESTIMADO sin disimulo.
    constexpr float VEL_PASTANDO_B_S = 0.25f;
    constexpr float VEL_SALTOS_B_S   = 3.0f;
    constexpr float VEL_HUIDA_B_S    = 9.0f;    // ~5.4 m/s
}

// ============================================================================
// ESTADO VIVO
// ============================================================================

enum class Actividad : std::uint8_t {
    PASTANDO = 0,     // comiendo zacaton junto a una macolla
    SALTANDO,         // desplazamiento por la vereda
    ALERTA,           // erguido, orejas arriba
    CHILLANDO,        // llamada de alarma
    HUYENDO,          // por la vereda hacia la madriguera
    EN_REFUGIO,       // dentro de la macolla o la madriguera
    DESCANSANDO,      // fuera, quieto, al mediodia
    JUGANDO           // persecuciones entre las macollas
};

enum class Capa : std::uint8_t {
    EXTERNO = 0,
    ESQUELETO,
    ORGANOS,
    NERVIOSO
};

// ============================================================================
// COMPROBACIONES DE COHERENCIA
// ============================================================================

// --- 1. Contencion: nada se sale de donde tiene que estar ---
static_assert(Organos::ESTOMAGO.dentroDe(Externo::TRONCO),         "el estomago se sale del tronco");
static_assert(Organos::CIEGO.dentroDe(Externo::TRONCO),            "el ciego se sale del tronco");
static_assert(Organos::INTESTINO.dentroDe(Externo::TRONCO),        "el intestino se sale del tronco");
static_assert(Organos::HIGADO.dentroDe(Externo::TRONCO),           "el higado se sale del tronco");
static_assert(Organos::CORAZON.dentroDe(Externo::TRONCO),          "el corazon se sale del tronco");
static_assert(Organos::PULMON_IZQUIERDO.dentroDe(Externo::TRONCO), "el pulmon izquierdo se sale del tronco");
static_assert(Organos::PULMON_DERECHO.dentroDe(Externo::TRONCO),   "el pulmon derecho se sale del tronco");
static_assert(Organos::UROGENITAL.dentroDe(Externo::TRONCO),       "el aparato urogenital se sale del tronco");

static_assert(Organos::CORAZON.dentroDe(Esqueleto::CAJA_TORACICA),          "el corazon no esta dentro de las costillas");
static_assert(Organos::PULMON_IZQUIERDO.dentroDe(Esqueleto::CAJA_TORACICA), "el pulmon izquierdo no esta dentro de las costillas");
static_assert(Organos::PULMON_DERECHO.dentroDe(Esqueleto::CAJA_TORACICA),   "el pulmon derecho no esta dentro de las costillas");

static_assert(Esqueleto::CAJA_TORACICA.dentroDe(Externo::TRONCO), "la caja toracica se sale del tronco");
static_assert(Esqueleto::PELVIS.dentroDe(Externo::TRONCO),        "la pelvis se sale del tronco");
static_assert(Esqueleto::CRANEO.dentroDe(Externo::CABEZA),        "el craneo se sale de la cabeza");

static_assert(Encefalo::ENCEFALO.dentroDe(Esqueleto::CRANEO),          "el encefalo se sale del craneo");
static_assert(Encefalo::BULBOS_OLFATORIOS.dentroDe(Esqueleto::CRANEO), "los bulbos olfatorios se salen del craneo");
static_assert(Encefalo::HIPOCAMPO.dentroDe(Encefalo::ENCEFALO),        "el hipocampo se sale del encefalo");

static_assert(Externo::OJO_IZQUIERDO.dentroDe(Externo::CABEZA), "el ojo se sale de la cabeza");

// --- 2. Tamano: es el conejo mas pequeno de Mexico ---
// El modelo mide lo que dice que mide.
static_assert(casiIgual(Externo::LARGO_TOTAL_M, Escala::LARGO_CABEZA_CUERPO_M, 0.002f),
              "las cajas externas no suman el largo cabeza-cuerpo declarado");
// Intervalo del encargo (0.26-0.35 m), que cae dentro del publicado.
static_assert(Externo::LARGO_TOTAL_M >= 0.26f && Externo::LARGO_TOTAL_M <= 0.35f,
              "largo total fuera de 0.26-0.35 m");
// Y dentro del rango MEDIDO de la especie (230-350 mm).
static_assert(Externo::LARGO_TOTAL_M >= Escala::LARGO_CABEZA_CUERPO_MIN_M &&
              Externo::LARGO_TOTAL_M <= Escala::LARGO_CABEZA_CUERPO_MAX_M,
              "largo fuera del rango medido de Romerolagus diazi");
static_assert(Escala::MASA_KG >= Escala::MASA_MIN_KG && Escala::MASA_KG <= Escala::MASA_MAX_KG,
              "masa fuera del rango medido 387-602 g");
// Las hembras son MAYORES que los machos (MEDIDO). Invertirlo es un error.
static_assert(Escala::MASA_HEMBRA_KG > Escala::MASA_MACHO_KG,
              "en esta especie la hembra es mayor que el macho");

// --- 3. Que no se deslice hacia Sylvilagus ---
// (a) Mas corto que el conejo comun mas pequeno.
static_assert(Externo::LARGO_TOTAL_M < Sylvilagus::LARGO_TOTAL_MIN_M,
              "tan largo como un Sylvilagus: ya no es un teporingo");
static_assert(Escala::LARGO_CABEZA_CUERPO_MAX_M < Sylvilagus::LARGO_TOTAL_MIN_M,
              "el maximo de la especie no debe alcanzar al minimo de Sylvilagus");
// (b) Mas ligero.
static_assert(Escala::MASA_MAX_KG < Sylvilagus::MASA_MIN_KG,
              "tan pesado como un Sylvilagus");
// (c) Orejas CORTAS: nunca por encima del maximo medido...
static_assert(Externo::OREJA_IZQUIERDA.alto() <= Escala::LARGO_OREJA_MAX_M + 0.0001f,
              "oreja mas larga que el maximo medido (45 mm)");
// ...y siempre menos de un quinto del largo del cuerpo.
static_assert(Externo::OREJA_SOBRE_CUERPO < Externo::OREJA_SOBRE_CUERPO_MAX,
              "orejas demasiado largas respecto al cuerpo");
// ...y mas cortas que la propia cabeza.
static_assert(Externo::OREJA_IZQUIERDA.alto() < Externo::CABEZA.largo() + Externo::HOCICO.largo(),
              "la oreja no debe ser mas larga que la cabeza");
// (d) Orejas REDONDEADAS, no lanceoladas.
static_assert(Externo::OREJA_REDONDEZ >= 0.5f,
              "oreja demasiado estrecha: es redondeada, no una lanceta");
// (e) La cola NO se ve. Ni borla ni munon.
static_assert(Escala::LARGO_COLA_VISIBLE_M == 0.0f, "la cola del teporingo no es visible");
static_assert(!Externo::TIENE_BORLA_DE_COLA,        "sin borla de cola: eso es un Sylvilagus");
// Las vertebras caudales existen, pero dentro del contorno del cuerpo.
static_assert(Esqueleto::COLA_OCULTA.dentroDe(Externo::TRONCO),
              "la cola osea asoma fuera del tronco: debe quedar oculta bajo la piel");
static_assert(Escala::LARGO_COLA_OSEA_M >= 0.012f && Escala::LARGO_COLA_OSEA_M <= 0.031f,
              "cola osea fuera del rango medido 12-31 mm");
// (f) Pie trasero corto, dentro del rango medido 40-55 mm.
static_assert(Externo::PIE_TRASERO_IZQ.largo() >= 0.040f && Externo::PIE_TRASERO_IZQ.largo() <= 0.055f,
              "pie trasero fuera del rango medido");

// --- 4. Senas de identidad de lagomorfo ---
static_assert(Esqueleto::INCISIVOS_SUPERIORES == 4, "dos incisivos superiores seria un roedor");
static_assert(Esqueleto::CANINOS == 0,              "los lagomorfos no tienen caninos");
static_assert(Esqueleto::TOTAL_DIENTES == 28,       "la formula dentaria de Leporidae suma 28");
static_assert(Organos::CAMARAS_ESTOMACALES == 1,    "estomago simple: el que tiene camaras es el pecari");
static_assert(Organos::CIEGO.volumen() > Organos::ESTOMAGO.volumen(),
              "en un leporido el ciego es mayor que el estomago");
static_assert(Externo::PARES_DE_MAMAS == 3,         "tres pares de mamas (medido)");

// --- 5. Coherencia visual ---
static_assert(Externo::HOCICO.hx < Externo::CABEZA.hx, "el hocico es mas estrecho que la cabeza");
static_assert(Externo::luminancia(Externo::PELAJE_DORSO) < Externo::luminancia(Externo::PELAJE_PIES),
              "el dorso es pardo oscuro; los pies, ante claro");
static_assert(Externo::PATA_DELANTERA_IZQ.minY() >= 0.0f && Externo::PIE_TRASERO_IZQ.minY() >= 0.0f,
              "una pata atraviesa el suelo");
static_assert(casiIgual(Escala::ALTO_LOMO_M, Externo::TRONCO.maxY(), 0.001f), "el lomo declarado no coincide con el tronco");
// Cabe de sobra en un bloque: es un animal de un tercio de bloque.
static_assert(Motor::HITBOX_LARGO_B < 1.0f && Motor::HITBOX_ALTO_B < 1.0f && Motor::HITBOX_ANCHO_B < 1.0f,
              "el teporingo no cabe en un bloque: algo esta mal escalado");

// --- 6. La voz ---
static_assert(Encefalo::VOCALIZACIONES_IMPLEMENTADAS <= Encefalo::VOCALIZACIONES_DESCRITAS,
              "no se implementan mas llamadas de las descritas en la literatura");
static_assert(Encefalo::ALCANCE_ALARMA_M > Encefalo::ALCANCE_CHILLIDO_M,
              "la alarma tiene que oirse mas lejos que el chillido de contacto");

} // namespace Teporingo
} // namespace Fauna
