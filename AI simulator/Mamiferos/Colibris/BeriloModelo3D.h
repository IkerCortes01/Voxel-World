#pragma once

#include <cstdint>

// ============================================================================
// ⭐ COLIBRI BERILO (Saucerottia beryllina) -- MODELO 3D ANATOMICO
// ============================================================================
// PEDIDO (2026-12-16): "ahora implementa este" -- la ficha del colibri berilo
// y su lamina "Colibri berilo Texture Map.webp".
//
// La traduccion a datos dibujables de 53_COLIBRI_BERILO_ANATOMIA.json. Header
// AUTOCONTENIDO (no depende del motor). Todo vive en Fauna::ColibriBerilo para
// no chocar con Fauna::Colibri (el generico, ColibriModelo3D.h).
//
// La malla la genera tools/colibri_berilo/ConstruirBerilo.ps1 (sin compilador
// de C++: C# al vuelo) y la deja en resourcepacks/Modelos/Animales/ColibriBerilo/.
// Esa herramienta comprueba que las constantes de abajo coinciden con el JSON y
// con lo que ella misma mide (triangulos, lado del atlas): si alguien cambia una
// y no la otra, la construccion avisa.
//
// ----------------------------------------------------------------------------
// LA LAMINA NO TRAE UV NI ALFA
// ----------------------------------------------------------------------------
// Es una referencia 2048x2048 con islas pintadas sobre gris, malla de lineas
// blancas y rotulos. La herramienta borra lineas y rotulos, recorta cada isla
// por su alfa y mapea la malla PROPIA a cada isla:
//   - tronco: tira continua (dorso de la cola al cuello, vientre del cuello a
//     la cola); la linea media de la isla es la linea media del ave,
//   - cabeza: dos lobulos (cada lado de la cara), polo lateral -> centro del
//     lobulo, linea media dorsal/ventral -> borde medido del lobulo,
//   - pico: desenrollado (culmen negro arriba, mandibula rosada abajo),
//   - alas, cola y patas: tarjetas con recorte alfa; plegadas = la misma pieza
//     comprimida (las primarias se apilan).
//
// ----------------------------------------------------------------------------
// COMO SE DIBUJA (OpenGL 2.1, sin shaders)
// ----------------------------------------------------------------------------
//   - El dibujo comun de la tabla de especies (main.cpp): GL_ALPHA_TEST 0.5,
//     sin descarte de caras, luz por normal e iridiscencia por vertice (los
//     OBJ traen "v x y z gorguera dorso" y "vn").
//   - En vuelo, ademas, el BORRON: 4 triangulos del grupo "borron" de las
//     mallas de vuelo, con mezcla y sin escribir profundidad, dibujados
//     despues del ave. Es el abanico que el ojo ve cuando el ala bate a
//     decenas de Hz.
//   - Dos atlas (macho y hembra) de 1024x1024 con las MISMAS UV: la hembra
//     solo cambia la textura.
//   - berilo_iridiscencia.png (512x512, mismas UV): R verde metalico, G
//     purpura, B bronce. De ella salen los pesos por vertice de los OBJ; el
//     juego no la carga.
// ============================================================================

namespace Fauna {
namespace ColibriBerilo {

constexpr float LADO_BLOQUE_M = 0.60f;
constexpr float aBloques(float metros) { return metros / LADO_BLOQUE_M; }

// ============================================================================
// EL EJEMPLAR (50_COLIBRI_BERILO_BIOLOGIA.json)
// ============================================================================
namespace Escala {
    constexpr float MASA_MACHO_KG     = 0.0044f;  // MEDIDO (Birds of the World)
    constexpr float MASA_HEMBRA_KG    = 0.0040f;  // MEDIDO (Birds of the World)
    constexpr float LARGO_TOTAL_MIN_M = 0.080f;   // MEDIDO
    constexpr float LARGO_TOTAL_MAX_M = 0.100f;   // MEDIDO
    constexpr float ENVERGADURA_MIN_M = 0.100f;   // MEDIDO (ficha del pedido)
    constexpr float ENVERGADURA_MAX_M = 0.130f;   // MEDIDO (ficha del pedido)
    constexpr float ENVERGADURA_M     = 0.120f;   // el centro redondeado
}

// ============================================================================
// FORMA EXTERNA (metros; +X derecha, +Y arriba, +Z hacia el pico)
// ============================================================================
namespace Externo {
constexpr float TRONCO_SEMI_X = 0.0093f;   // [JSON] DERIVADO (generico x 1.10 por masa)
constexpr float TRONCO_SEMI_Y = 0.0104f;   // [JSON]
constexpr float TRONCO_SEMI_Z = 0.0205f;   // [JSON]

constexpr float CABEZA_SEMI_X   = 0.0071f; // [JSON] DERIVADO
constexpr float CABEZA_SEMI_Y   = 0.0076f; // [JSON]
constexpr float CABEZA_SEMI_Z   = 0.0083f; // [JSON]
constexpr float CABEZA_CENTRO_Y = 0.0052f; // [JSON]
constexpr float CABEZA_CENTRO_Z = 0.0254f; // [JSON]

// PEDIDO: "Pico: Recto, con base rojiza/rosada y punta oscura".
constexpr float PICO_BASE_Y  = 0.0038f;    // [JSON]
constexpr float PICO_BASE_Z  = 0.0325f;    // [JSON]
constexpr float PICO_LARGO_M = 0.0185f;    // [JSON] ESTIMADO (culmen AUSENTE en fuente abierta)
constexpr float PICO_CURVATURA = 0.0f;     // MEDIDO (cualitativo): recto

constexpr float OJO_RADIO_M = 0.0014f;     // [JSON] ESTIMADO

constexpr float HOMBRO_X = 0.0086f;        // [JSON]
constexpr float ALA_LARGO_EXTENDIDA_M = 0.0514f;   // [JSON] DERIVADO de la envergadura
constexpr float ALA_LARGO_PLEGADA_M   = 0.052f;    // [JSON] INFERIDO (cuerda alar)

constexpr float COLA_BASE_Z  = -0.0151f;   // [JSON]
constexpr float COLA_LARGO_M = 0.030f;     // [JSON] ESTIMADO

constexpr float LARGO_TOTAL_M = (PICO_BASE_Z + PICO_LARGO_M) - (COLA_BASE_Z - COLA_LARGO_M);
constexpr float ENVERGADURA_MODELO_M = 2.0f * (HOMBRO_X + ALA_LARGO_EXTENDIDA_M);

static_assert(LARGO_TOTAL_M >= Escala::LARGO_TOTAL_MIN_M && LARGO_TOTAL_M <= Escala::LARGO_TOTAL_MAX_M,
              "El berilo modelado debe medir 8-10 cm (MEDIDO)");
static_assert(ENVERGADURA_MODELO_M >= Escala::ENVERGADURA_MIN_M && ENVERGADURA_MODELO_M <= Escala::ENVERGADURA_MAX_M,
              "La envergadura modelada debe caer en 10-13 cm (MEDIDO)");
}  // namespace Externo

// ============================================================================
// LO QUE MIDE LA HERRAMIENTA (se verifica en cada construccion)
// ============================================================================
constexpr int TRIANGULOS_PERCHADO      = 826;
constexpr int TRIANGULOS_ESTACIONARIO  = 822;
constexpr int TRIANGULOS_DIRECCIONAL   = 822;
constexpr int TRIANGULOS_TORPOR        = 826;
constexpr int TRIANGULOS_BORRON        = 4;
constexpr int TRIANGULOS_NIDO          = 336;
constexpr int ATLAS_LADO_PX            = 1024;
constexpr float RELACION_DE_ASPECTO_ALA = 6.9f;   // DERIVADO (silueta de la lamina)

// Memoria de video: dos atlas RGBA de 1024^2 con mipmaps (4/3).
constexpr long long BYTES_ATLAS_CON_MIPMAPS = (long long)ATLAS_LADO_PX * ATLAS_LADO_PX * 4 * 4 / 3;
constexpr long long BYTES_VIDEO_TOTAL = 2 * BYTES_ATLAS_CON_MIPMAPS;   // ~10.7 MB

constexpr float HITBOX_ANCHO_B = aBloques(Externo::ENVERGADURA_MODELO_M);
constexpr float HITBOX_LARGO_B = aBloques(Externo::LARGO_TOTAL_M);

}  // namespace ColibriBerilo
}  // namespace Fauna
