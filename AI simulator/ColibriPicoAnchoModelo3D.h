#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

// ============================================================================
// ⭐ COLIBRI PICO ANCHO NORTENO (Cynanthus latirostris) -- MODELO 3D
// ============================================================================
// PEDIDO (2026-12-16): "ahora el [colibri pico ancho norteno]" con su lamina.
// La traduccion a datos dibujables de 63_COLIBRI_PICO_ANCHO_ANATOMIA.json.
//
// Autocontenido: todo vive en Fauna::ColibriPicoAncho (no choca con
// Fauna::Colibri de ColibriModelo3D.h). La malla la genera
// tools/colibri_pico_ancho/ConstruirPicoAncho.ps1, que comprueba que las
// constantes [JSON] de aqui coinciden con el JSON y con lo que midio.
//
// LO QUE CAMBIA RESPECTO AL GENERICO
//   * La FORMA es la misma (23_ ya era C. latirostris): mismas medidas.
//   * El plumaje SI es el de la especie (lamina del macho, limpia) y hay un
//     segundo atlas, el de la HEMBRA, con las MISMAS UV: una malla, dos atlas.
//   * Mascara de iridiscencia para el shader comun.
//   * Nido (taza sencilla sin liquenes + 2 huevos blancos).
//
// Se compila en tests/test_colibri_pico_ancho.cpp (los static_assert corren).
// ============================================================================

namespace Fauna {
namespace ColibriPicoAncho {

constexpr float LADO_BLOQUE_M = 0.60f;
constexpr float aBloques(float metros) { return metros / LADO_BLOQUE_M; }
constexpr float absf(float v) { return v < 0.0f ? -v : v; }
constexpr bool  casiIgual(float a, float b, float tol) { return absf(a - b) <= tol; }

namespace Escala {
    constexpr float MASA_KG           = 0.0033f;  // MEDIDO (AnAge); fuentes 3-6 g
    constexpr float LARGO_TOTAL_MIN_M = 0.090f;   // MEDIDO (Audubon, ficha)
    constexpr float LARGO_TOTAL_MAX_M = 0.100f;   // MEDIDO
    constexpr float ENVERGADURA_M     = 0.130f;   // MEDIDO
    constexpr float CUERDA_ALAR_MIN_M = 0.0526f;  // MEDIDO
    constexpr float CUERDA_ALAR_MAX_M = 0.0548f;  // MEDIDO
}

// ============================================================================
// FORMA EXTERNA                                          [JSON] = verificada
// ============================================================================
namespace Externo {
constexpr float TRONCO_SEMI_X = 0.0085f;            // [JSON] ESTIMADO
constexpr float TRONCO_SEMI_Y = 0.0095f;            // [JSON] ESTIMADO
constexpr float TRONCO_SEMI_Z = 0.019f;             // [JSON] ESTIMADO
constexpr float CABEZA_SEMI_X = 0.0066f;            // [JSON] ESTIMADO
constexpr float CABEZA_SEMI_Y = 0.0071f;            // [JSON] ESTIMADO
constexpr float CABEZA_SEMI_Z = 0.0078f;            // [JSON] ESTIMADO
constexpr float CABEZA_CENTRO_Z = 0.0235f;
constexpr float PICO_BASE_Z   = 0.0305f;
constexpr float PICO_LARGO_M  = 0.021f;             // [JSON] MEDIDO con reserva
constexpr float PICO_SEMIANCHO_BASE_M = 0.0017f;    // [JSON] ESTIMADO: "pico ancho"
constexpr float PICO_SEMIALTO_BASE_M  = 0.0012f;    // [JSON] ESTIMADO: aplanado
constexpr float PICO_CURVATURA = 0.0f;              // MEDIDO: recto
constexpr float HOMBRO_X = 0.0080f;
constexpr float ALA_LARGO_EXTENDIDA_M = 0.057f;     // [JSON] DERIVADO
constexpr float ALA_LARGO_PLEGADA_M   = 0.054f;     // [JSON] MEDIDO (cuerda alar)
constexpr float COLA_BASE_Z  = -0.0140f;
constexpr float COLA_LARGO_M = 0.031f;              // [JSON] INFERIDO
constexpr bool  COLA_AHORQUILLADA = true;           // MEDIDO (ligeramente)
constexpr float LARGO_TOTAL_M = (PICO_BASE_Z + PICO_LARGO_M) - (COLA_BASE_Z - COLA_LARGO_M);
constexpr float ENVERGADURA_MODELO_M = 2.0f * (HOMBRO_X + ALA_LARGO_EXTENDIDA_M);
}

// ============================================================================
// OJO: donde lo pinta la lamina (medido por la herramienta)
// ============================================================================
namespace Ojo {
constexpr float AZIMUT_GRADOS    = 65.0f;   // INFERIDO: ojos laterales
constexpr float ELEVACION_GRADOS = 26.0f;   // DERIVADO de la lamina (pixel del ojo pintado)
}

// ============================================================================
// ATLAS DEL MOTOR (copiado de pico_ancho_atlas.json, que GENERA la herramienta)
// UV con origen arriba-izquierda: en OpenGL, 1 - v. MISMAS UV para los dos sexos.
// ============================================================================
namespace Atlas {
constexpr int ATLAS_LADO_PX = 1024;
constexpr int MASCARA_IRIDISCENCIA_LADO_PX = ATLAS_LADO_PX / 2;
constexpr bool TEXTURA_ES_DE_LA_ESPECIE = true;   // la lamina es de C. latirostris
constexpr bool HEMBRA_DERIVADA = true;            // no hay lamina de hembra: se deriva (63_)

enum class Pieza : std::uint8_t { CABEZA = 0, PICO, PATA, CUERPO, ALA, COLA, ALA_PLEGADA, COLA_CERRADA, NIDO, HUEVO, CUENTA };
struct RectUV { float u0, v0, u1, v1; };
constexpr std::array<RectUV, static_cast<int>(Pieza::CUENTA)> UV = {{
    { 0.365234f, 0.301758f, 0.854492f, 0.528320f },   // CABEZA (de frente, desdoblada)
    { 0.003906f, 0.789063f, 0.351563f, 0.868164f },   // PICO (desde arriba)
    { 0.370117f, 0.574219f, 0.436523f, 0.698242f },   // PATA
    { 0.003906f, 0.003906f, 0.944336f, 0.293945f },   // CUERPO (dorsal | ventral)
    { 0.003906f, 0.301758f, 0.357422f, 0.566406f },   // ALA abierta
    { 0.003906f, 0.574219f, 0.257813f, 0.781250f },   // COLA abierta
    { 0.549805f, 0.574219f, 0.903320f, 0.659180f },   // ALA_PLEGADA (derivada)
    { 0.265625f, 0.574219f, 0.362305f, 0.781250f },   // COLA_CERRADA (derivada)
    { 0.444336f, 0.574219f, 0.541992f, 0.671875f },   // NIDO (pintado)
    { 0.359375f, 0.789063f, 0.398438f, 0.828125f },   // HUEVO (pintado)
}};
constexpr bool solapan(const RectUV& a, const RectUV& b) { return a.u0 < b.u1 && b.u0 < a.u1 && a.v0 < b.v1 && b.v0 < a.v1; }
constexpr bool sinSolapes() {
    for (std::size_t i = 0; i < UV.size(); ++i)
        for (std::size_t j = i + 1; j < UV.size(); ++j) if (solapan(UV[i], UV[j])) return false;
    return true;
}
constexpr bool dentroDeLaTextura() {
    for (const auto& r : UV) if (r.u0 < 0.0f || r.v0 < 0.0f || r.u1 > 1.0f || r.v1 > 1.0f || r.u0 >= r.u1 || r.v0 >= r.v1) return false;
    return true;
}
} // namespace Atlas

// ============================================================================
// POSTURAS: las del generico (23_). Malla por postura, compartida por sexos.
// ============================================================================
enum class Postura : std::uint8_t { PERCHADO = 0, VUELO_ESTACIONARIO, VUELO_DIRECCIONAL, TORPOR, CUENTA };
constexpr float ALETEO_VISUAL_HZ = 12.0f;   // ESTIMADO (como el generico)
constexpr float ALFA_BORRON_ALA  = 0.35f;   // ESTIMADO

namespace Motor {
constexpr int TRIANGULOS_LOD0 = 826;   // medido por la herramienta (perchado)
constexpr int TRIANGULOS_LOD1 = 250;   // medido por la herramienta
constexpr int TRIANGULOS_NIDO = 280;   // taza + 2 huevos
}

// ============================================================================
// NIDO (MEDIDO: 20_ y Audubon; pared ESTIMADO)
// ============================================================================
namespace Nido {
constexpr float ALTO_M = 0.025f;
constexpr float DIAMETRO_INTERIOR_M = 0.019f;
constexpr float HUEVO_LARGO_M = 0.012f;
constexpr float HUEVO_ANCHO_M = 0.008f;
constexpr int   HUEVOS = 2;
constexpr bool  DECORADO_CON_LIQUEN = false;
}

// ============================================================================
// COMPROBACIONES
// ============================================================================
static_assert(Externo::LARGO_TOTAL_M >= Escala::LARGO_TOTAL_MIN_M && Externo::LARGO_TOTAL_M <= Escala::LARGO_TOTAL_MAX_M,
              "largo total fuera de 9-10 cm (medido)");
static_assert(casiIgual(Externo::ENVERGADURA_MODELO_M, Escala::ENVERGADURA_M, 0.001f), "envergadura distinta de 13 cm");
static_assert(Externo::ALA_LARGO_PLEGADA_M >= Escala::CUERDA_ALAR_MIN_M && Externo::ALA_LARGO_PLEGADA_M <= Escala::CUERDA_ALAR_MAX_M,
              "ala plegada fuera de la cuerda alar medida");
static_assert(Externo::PICO_CURVATURA == 0.0f, "el pico de C. latirostris es recto");
static_assert(Externo::PICO_SEMIANCHO_BASE_M > Externo::PICO_SEMIALTO_BASE_M, "pico ANCHO: mas ancho que alto en la base");
static_assert(Externo::PICO_LARGO_M > 2.0f * Externo::CABEZA_SEMI_Z, "pico mas largo que la cabeza");
static_assert(Atlas::dentroDeLaTextura(), "una pieza se sale del atlas");
static_assert(Atlas::sinSolapes(), "dos piezas del atlas se solapan");
static_assert(Motor::TRIANGULOS_LOD0 < 1000, "el modelo no debe saturar el motor (como el generico, < 1000)");
static_assert(Nido::HUEVO_LARGO_M < Nido::DIAMETRO_INTERIOR_M, "los huevos no caben en el nido");
static_assert(aBloques(Externo::ENVERGADURA_MODELO_M) < 1.0f, "el colibri no cabe en un bloque: algo esta mal escalado");

} // namespace ColibriPicoAncho
} // namespace Fauna
