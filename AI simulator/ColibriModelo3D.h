#pragma once

#include <array>
#include <cstdint>

// ============================================================================
// COLIBRI DE PICO ANCHO (Cynanthus latirostris) -- MODELO 3D ANATOMICO
// ============================================================================
// La traduccion a datos dibujables de 23_COLIBRI_ANATOMIA.json.
//
// Header AUTOCONTENIDO: no depende de otros modelos ni del motor. Todo vive en
// Fauna::Colibri para no chocar con los simbolos del pecari y del teporingo.
//
// ----------------------------------------------------------------------------
// QUE HAY AQUI Y QUE NO
// ----------------------------------------------------------------------------
// Aqui estan las MEDIDAS (en metros), las cajas de las cuatro capas, la tabla
// de UV del atlas del motor y las posturas. La malla en si la genera
// tools/colibri/ConstruirColibri.ps1, que lee el JSON y exporta un OBJ por
// postura en resourcepacks/Modelos/Animales/Colibri/. Esa herramienta comprueba
// que las constantes marcadas [JSON] de este archivo coinciden con el JSON:
// si alguien cambia una y no la otra, la construccion avisa.
//
// AVISO: este archivo NO se ha compilado. La maquina donde se escribio no tiene
// compilador de C++. Los static_assert estan escritos y los mismos numeros se
// verificaron con la herramienta en C#, pero hasta el primer build del motor
// no hay garantia de que compile.
//
// ----------------------------------------------------------------------------
// LA TEXTURA NO ES DE ESTA ESPECIE
// ----------------------------------------------------------------------------
// El atlas entregado (pico negro, gorguera roja, collar blanco) es el plumaje
// del colibri garganta rubi (Archilochus colubris). El macho de C. latirostris
// tiene el pico ROJO y la gorguera AZUL. La forma es de C. latirostris; el
// plumaje no. Ver ADVERTENCIA_DE_PLUMAJE en el JSON.
//
// ----------------------------------------------------------------------------
// COMO SE DIBUJA EN OPENGL 2.1 (fixed-function, sin shaders)
// ----------------------------------------------------------------------------
//   - Tronco, cabeza, pico y ojos: malla OPACA, sin prueba de alfa.
//   - Alas, cola, patas y cobertoras: TARJETAS de doble cara con
//     glAlphaFunc(GL_GREATER, 0.5) + glEnable(GL_ALPHA_TEST), y
//     glDisable(GL_CULL_FACE) mientras se dibujan.
//   - Una sola textura de 1024x1024 para todos los colibries.
//   - El borron de las alas en vuelo estacionario es una segunda tarjeta con
//     alfa 0.35 (mezcla, sin escritura en el z-buffer), dibujada al final.
// ============================================================================

namespace Fauna {
namespace Colibri {

// ----------------------------------------------------------------------------
// ESCALA
// ----------------------------------------------------------------------------
constexpr float LADO_BLOQUE_M = 0.60f;
constexpr float aBloques(float metros) { return metros / LADO_BLOQUE_M; }
constexpr float aMetros(float bloques) { return bloques * LADO_BLOQUE_M; }
constexpr float absf(float v) { return v < 0.0f ? -v : v; }
constexpr bool  casiIgual(float a, float b, float tol) { return absf(a - b) <= tol; }

// Centro y medias-dimensiones, como en los otros modelos.
// Ejes: +X derecha del ave, +Y arriba, +Z hacia la punta del pico.
// Origen: centro del tronco (no el suelo: el ave vive en el aire y en perchas).
struct Caja {
    float cx, cy, cz;
    float hx, hy, hz;
    constexpr float volumen() const { return 8.0f * hx * hy * hz; }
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
};

// ============================================================================
// EL EJEMPLAR
// ============================================================================
namespace Escala {
    constexpr float MASA_KG          = 0.0033f;   // MEDIDO (AnAge), rango 3-4 g
    constexpr float LARGO_TOTAL_MIN_M = 0.080f;   // MEDIDO
    constexpr float LARGO_TOTAL_MAX_M = 0.100f;   // MEDIDO
    constexpr float ENVERGADURA_M    = 0.130f;    // MEDIDO
    // Cuerda alar de machos: 52.64 mm (n=38, Plazi) y 54.8 mm (n=8, Moore 1939)
    constexpr float CUERDA_ALAR_MIN_M = 0.0526f;  // MEDIDO
    constexpr float CUERDA_ALAR_MAX_M = 0.0548f;  // MEDIDO
    // Fraccion de musculo de vuelo: dato del usuario; INFERIDO para Trochilidae
    constexpr float FRACCION_MUSCULO_VUELO = 0.25f;
}

// ============================================================================
// CAPA 1 -- FORMA EXTERNA                                  [JSON] = verificada
// ============================================================================
namespace Externo {

// --- TRONCO: elipsoide regordete, frente lleno (pectorales), popa afilada ---
constexpr float TRONCO_SEMI_X = 0.0085f;   // [JSON] ESTIMADO
constexpr float TRONCO_SEMI_Y = 0.0095f;   // [JSON] ESTIMADO
constexpr float TRONCO_SEMI_Z = 0.019f;    // [JSON] ESTIMADO
constexpr float ABULTAMIENTO_PECTORAL = 0.14f;  // ESTIMADO
constexpr float EXPONENTE_POPA        = 1.6f;   // ESTIMADO (superelipse)
constexpr Caja TRONCO = { 0.0f, 0.0f, 0.0f, TRONCO_SEMI_X, TRONCO_SEMI_Y, TRONCO_SEMI_Z };

// --- CABEZA: pequena ---
constexpr float CABEZA_SEMI_X   = 0.0066f;  // [JSON] ESTIMADO
constexpr float CABEZA_SEMI_Y   = 0.0071f;  // [JSON] ESTIMADO
constexpr float CABEZA_SEMI_Z   = 0.0078f;  // [JSON] ESTIMADO
constexpr float CABEZA_CENTRO_Y = 0.0048f;  // [JSON]
constexpr float CABEZA_CENTRO_Z = 0.0235f;  // [JSON]
constexpr Caja CABEZA = { 0.0f, CABEZA_CENTRO_Y, CABEZA_CENTRO_Z, CABEZA_SEMI_X, CABEZA_SEMI_Y, CABEZA_SEMI_Z };

// --- PICO: largo, recto, ancho en la base y aplanado ---
constexpr float PICO_BASE_Y           = 0.0035f;   // [JSON]
constexpr float PICO_BASE_Z           = 0.0305f;   // [JSON]
constexpr float PICO_LARGO_M          = 0.021f;    // [JSON] MEDIDO con reserva (Moore 1939)
constexpr float PICO_SEMIANCHO_BASE_M = 0.0017f;   // [JSON] ESTIMADO
constexpr float PICO_SEMIALTO_BASE_M  = 0.0012f;   // [JSON] ESTIMADO
constexpr float PICO_RADIO_PUNTA_M    = 0.00015f;  // ESTIMADO
constexpr float PICO_CURVATURA        = 0.0f;      // MEDIDO (cualitativo): recto

// --- OJOS: sobre el ojo pintado en la textura de la cabeza ---
constexpr float OJO_RADIO_M = 0.0013f;             // [JSON] ESTIMADO

// --- ALAS: largas y estrechas, en cuchilla ---
constexpr float HOMBRO_X = 0.0080f;                // [JSON]
constexpr float HOMBRO_Y = 0.0050f;
constexpr float HOMBRO_Z = 0.0060f;
constexpr float ALA_LARGO_EXTENDIDA_M = 0.057f;    // [JSON] DERIVADO de la envergadura
constexpr float ALA_LARGO_PLEGADA_M   = 0.054f;    // [JSON] MEDIDO (cuerda alar)
// Medida por la herramienta contando pixeles opacos del ala a escala:
constexpr float ALA_AREA_M2         = 0.000957f;   // DERIVADO (9.57 cm2 por ala)
constexpr float RELACION_DE_ASPECTO = (Escala::ENVERGADURA_M * Escala::ENVERGADURA_M) / (2.0f * ALA_AREA_M2);

// --- COLA ---
constexpr float COLA_BASE_Y  = 0.0010f;
constexpr float COLA_BASE_Z  = -0.0140f;           // [JSON]
constexpr float COLA_LARGO_M = 0.031f;             // [JSON] INFERIDO (Moore 1939, con reserva)

// --- PATAS: muy cortas; el colibri no camina ---
constexpr float PATA_LARGO_M = 0.008f;             // [JSON] ESTIMADO
constexpr bool  PUEDE_CAMINAR = false;             // INFERIDO (Apodiformes)

// Medidas del conjunto, calculadas (no escritas a mano). DERIVADO.
constexpr float LARGO_TOTAL_M = (PICO_BASE_Z + PICO_LARGO_M) - (COLA_BASE_Z - COLA_LARGO_M);
constexpr float ENVERGADURA_MODELO_M = 2.0f * (HOMBRO_X + ALA_LARGO_EXTENDIDA_M);

} // namespace Externo

// ============================================================================
// CAPA 2 -- ESQUELETO   (cajas ESTIMADO; rasgos INFERIDO de Trochilidae)
// ============================================================================
namespace Esqueleto {
constexpr Caja CRANEO          = { 0.0f,  0.0048f, 0.0235f, 0.0055f, 0.0058f, 0.0066f };
// La quilla del esternon, muy profunda: ancla de los pectorales.
constexpr Caja QUILLA_ESTERNAL = { 0.0f, -0.0040f, 0.0040f, 0.0010f, 0.0045f, 0.0110f };
constexpr Caja PELVIS          = { 0.0f,  0.0020f, -0.0120f, 0.0045f, 0.0025f, 0.0045f };
// Humero corto y robusto: el ala gira en el hombro (aleteo en "8").
constexpr bool HUMERO_CORTO = true;   // INFERIDO
} // namespace Esqueleto

// ============================================================================
// CAPA 3 -- ORGANOS
// ============================================================================
namespace Organos {
constexpr Caja MUSCULOS_DE_VUELO = { 0.0f, -0.0025f,  0.0050f, 0.0070f, 0.0055f, 0.0100f };  // ESTIMADO
constexpr Caja CORAZON           = { 0.0f, -0.0010f,  0.0105f, 0.0022f, 0.0024f, 0.0024f };  // ESTIMADO
constexpr Caja BUCHE_Y_DIGESTIVO = { 0.0f, -0.0030f, -0.0060f, 0.0040f, 0.0035f, 0.0070f };  // ESTIMADO
} // namespace Organos

// ============================================================================
// CAPA 4 -- ENCEFALO
// ============================================================================
namespace Encefalo {
constexpr Caja ENCEFALO = { 0.0f, 0.0058f, 0.0225f, 0.0040f, 0.0035f, 0.0045f };  // ESTIMADO
} // namespace Encefalo

// ============================================================================
// ATLAS DEL MOTOR  (copiado de resourcepacks/Modelos/Animales/Colibri/
// colibri_atlas.json, que GENERA la herramienta; si se regenera el atlas,
// copiar de nuevo). UV con origen arriba-izquierda: en OpenGL usar 1 - v.
// ============================================================================
namespace Atlas {
constexpr int LADO_PX = 1024;
constexpr bool TEXTURA_ES_DE_LA_ESPECIE = false;   // ver aviso arriba

enum class Pieza : std::uint8_t {
    CUERPO = 0,          // cabeza (caras laterales) + tronco desenrollado
    COLA_ABIERTA,
    ALA_FASE_A,          // pieza "ala_izquierda" del atlas fuente
    ALA_FASE_B,          // pieza "ala_derecha" del atlas fuente
    CORONA,
    SUPRACAUDALES,
    ALA_PLEGADA_DER,
    COLA_PLEGADA,
    PATA,
    ALA_PLEGADA_IZQ,
    PLUMA_SUELTA_1,
    INFRACAUDALES,
    PLUMA_SUELTA_2,
    OJO,
    PICO,
    CUENTA
};

struct RectUV { float u0, v0, u1, v1; };

constexpr std::array<RectUV, static_cast<int>(Pieza::CUENTA)> UV = {{
    { 0.003906f, 0.003906f, 0.462891f, 0.480469f },   // CUERPO
    { 0.470703f, 0.003906f, 0.732422f, 0.178711f },   // COLA_ABIERTA
    { 0.003906f, 0.488281f, 0.303711f, 0.655273f },   // ALA_FASE_A
    { 0.311523f, 0.488281f, 0.604492f, 0.651367f },   // ALA_FASE_B
    { 0.612305f, 0.488281f, 0.674805f, 0.602539f },   // CORONA
    { 0.682617f, 0.488281f, 0.778320f, 0.589844f },   // SUPRACAUDALES
    { 0.786133f, 0.488281f, 0.929688f, 0.572266f },   // ALA_PLEGADA_DER
    { 0.937500f, 0.488281f, 0.982422f, 0.570313f },   // COLA_PLEGADA
    { 0.003906f, 0.663086f, 0.065430f, 0.742188f },   // PATA
    { 0.073242f, 0.663086f, 0.206055f, 0.737305f },   // ALA_PLEGADA_IZQ
    { 0.213867f, 0.663086f, 0.246094f, 0.727539f },   // PLUMA_SUELTA_1
    { 0.253906f, 0.663086f, 0.341797f, 0.724609f },   // INFRACAUDALES
    { 0.349609f, 0.663086f, 0.389648f, 0.720703f },   // PLUMA_SUELTA_2
    { 0.397461f, 0.663086f, 0.453125f, 0.717773f },   // OJO
    { 0.460938f, 0.663086f, 0.699219f, 0.709961f },   // PICO
}};

constexpr bool solapan(const RectUV& a, const RectUV& b) {
    return a.u0 < b.u1 && b.u0 < a.u1 && a.v0 < b.v1 && b.v0 < a.v1;
}
constexpr bool sinSolapes() {
    for (std::size_t i = 0; i < UV.size(); ++i)
        for (std::size_t j = i + 1; j < UV.size(); ++j)
            if (solapan(UV[i], UV[j])) return false;
    return true;
}
constexpr bool dentroDeLaTextura() {
    for (const auto& r : UV)
        if (r.u0 < 0.0f || r.v0 < 0.0f || r.u1 > 1.0f || r.v1 > 1.0f || r.u0 >= r.u1 || r.v0 >= r.v1) return false;
    return true;
}
} // namespace Atlas

// ============================================================================
// POSTURAS (grados; inclinacion > 0 = morro arriba)        ESTIMADO salvo nota
// ============================================================================
enum class Postura : std::uint8_t { PERCHADO = 0, VUELO_ESTACIONARIO, VUELO_DIRECCIONAL, TORPOR, CUENTA };
enum class Alas    : std::uint8_t { PLEGADAS = 0, FASE_A, FASE_B };
enum class Cola    : std::uint8_t { PLEGADA = 0, ABIERTA };

struct Pose {
    float inclinacionCuerpo, cabeza, colaInclinacion, plumajeAhuecado;
    Alas alas; Cola cola; bool patas;
};

constexpr std::array<Pose, static_cast<int>(Postura::CUENTA)> POSES = {{
    { 25.0f, -20.0f, -15.0f, 1.00f, Alas::PLEGADAS, Cola::PLEGADA, true  },  // PERCHADO (estado mas frecuente, 21_)
    { 45.0f, -40.0f, -25.0f, 1.00f, Alas::FASE_A,   Cola::ABIERTA, false },  // VUELO_ESTACIONARIO
    {  5.0f,   0.0f,   0.0f, 1.00f, Alas::FASE_B,   Cola::PLEGADA, false },  // VUELO_DIRECCIONAL
    { 30.0f,  40.0f, -10.0f, 1.12f, Alas::PLEGADAS, Cola::PLEGADA, true  },  // TORPOR: ahuecado, pico arriba (INFERIDO)
}};

// Aleteo: la frecuencia real de la especie es AUSENTE. Se alternan las dos
// tarjetas de ala a una frecuencia VISUAL (a 60 FPS no se puede mostrar la real
// sin aliasing) y se dibuja una copia translucida de la fase opuesta.
constexpr float ALETEO_VISUAL_HZ = 12.0f;   // ESTIMADO
constexpr float ALFA_BORRON_ALA  = 0.35f;   // ESTIMADO

// ============================================================================
// DERIVADOS PARA EL MOTOR
// ============================================================================
namespace Motor {
constexpr int TRIANGULOS_LOD0 = 830;   // medido por la herramienta
constexpr int TRIANGULOS_LOD1 = 254;   // medido por la herramienta
constexpr float HITBOX_ANCHO_B = aBloques(Externo::ENVERGADURA_MODELO_M);
constexpr float HITBOX_LARGO_B = aBloques(Externo::LARGO_TOTAL_M);
constexpr float HITBOX_ALTO_B  = aBloques(2.0f * Externo::TRONCO_SEMI_Y + 2.0f * Externo::CABEZA_SEMI_Y);
}

// ============================================================================
// COMPROBACIONES
// ============================================================================

// --- 1. El tamano es el de la especie ---
static_assert(Externo::LARGO_TOTAL_M >= Escala::LARGO_TOTAL_MIN_M && Externo::LARGO_TOTAL_M <= Escala::LARGO_TOTAL_MAX_M,
              "largo total fuera de 8-10 cm (medido)");
static_assert(casiIgual(Externo::ENVERGADURA_MODELO_M, Escala::ENVERGADURA_M, 0.001f),
              "la envergadura del modelo no es la medida (13 cm)");
static_assert(Externo::ALA_LARGO_PLEGADA_M >= Escala::CUERDA_ALAR_MIN_M && Externo::ALA_LARGO_PLEGADA_M <= Escala::CUERDA_ALAR_MAX_M,
              "ala plegada fuera del rango medido de cuerda alar");

// --- 2. La forma pedida ---
// Tronco regordete: tan alto como ancho o mas, y no mas de 2.5 veces mas largo que alto.
static_assert(Externo::TRONCO_SEMI_Y >= Externo::TRONCO_SEMI_X, "el tronco debe ser regordete (pecho profundo)");
static_assert(Externo::TRONCO_SEMI_Z / Externo::TRONCO_SEMI_Y <= 2.5f, "tronco demasiado alargado: deja de ser compacto");
// Cabeza pequena.
static_assert(Externo::CABEZA.volumen() < 0.30f * Externo::TRONCO.volumen(), "cabeza demasiado grande");
// Pico largo y fino: mas largo que la cabeza y al menos 5 veces mas largo que ancho.
static_assert(Externo::PICO_LARGO_M > 2.0f * Externo::CABEZA_SEMI_Z, "el pico debe ser mas largo que la cabeza");
static_assert(Externo::PICO_LARGO_M / (2.0f * Externo::PICO_SEMIANCHO_BASE_M) >= 5.0f, "el pico debe ser fino");
static_assert(Externo::PICO_CURVATURA == 0.0f, "Cynanthus latirostris tiene el pico recto");
// Alas largas y estrechas.
static_assert(Externo::ALA_LARGO_EXTENDIDA_M > 2.0f * Externo::TRONCO_SEMI_Z, "el ala debe ser mas larga que el tronco");
static_assert(Externo::RELACION_DE_ASPECTO >= 7.0f && Externo::RELACION_DE_ASPECTO <= 10.0f,
              "relacion de aspecto fuera de la de un colibri: el ala no es una cuchilla");
// Patas muy cortas.
static_assert(Externo::PATA_LARGO_M < 0.1f * Externo::LARGO_TOTAL_M, "patas demasiado largas");
static_assert(!Externo::PUEDE_CAMINAR, "un colibri no camina: solo se posa");

// --- 3. Las piezas encajan ---
static_assert(Externo::PICO_BASE_Z <= Externo::CABEZA.maxZ(), "el pico no nace dentro de la cabeza");
static_assert(Externo::COLA_BASE_Z >= Externo::TRONCO.minZ(), "la cola no nace dentro del tronco");
static_assert(Esqueleto::CRANEO.dentroDe(Externo::CABEZA), "el craneo se sale de la cabeza");
static_assert(Encefalo::ENCEFALO.dentroDe(Esqueleto::CRANEO), "el encefalo se sale del craneo");
static_assert(Esqueleto::QUILLA_ESTERNAL.dentroDe(Externo::TRONCO), "la quilla se sale del tronco");
static_assert(Esqueleto::PELVIS.dentroDe(Externo::TRONCO), "la pelvis se sale del tronco");
static_assert(Organos::MUSCULOS_DE_VUELO.dentroDe(Externo::TRONCO), "los pectorales se salen del tronco");
static_assert(Organos::CORAZON.dentroDe(Externo::TRONCO), "el corazon se sale del tronco");
static_assert(Organos::BUCHE_Y_DIGESTIVO.dentroDe(Externo::TRONCO), "el digestivo se sale del tronco");

// --- 4. Los pectorales son ~25% del cuerpo ---
// Con densidades parecidas, fraccion de volumen ~ fraccion de masa.
static_assert(casiIgual(Organos::MUSCULOS_DE_VUELO.volumen() / Externo::TRONCO.volumen(), Escala::FRACCION_MUSCULO_VUELO, 0.03f),
              "los musculos de vuelo no ocupan ~25% del tronco");

// --- 5. Atlas ---
static_assert(Atlas::dentroDeLaTextura(), "una pieza del atlas se sale de la textura");
static_assert(Atlas::sinSolapes(), "dos piezas del atlas se solapan: la prueba de alfa mostraria la vecina");

// --- 6. Escala de motor ---
static_assert(Motor::HITBOX_ANCHO_B < 1.0f && Motor::HITBOX_LARGO_B < 1.0f && Motor::HITBOX_ALTO_B < 1.0f,
              "el colibri no cabe en un bloque: algo esta mal escalado");

} // namespace Colibri
} // namespace Fauna
