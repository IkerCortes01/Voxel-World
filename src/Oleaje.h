#pragma once
// ============================================================================
// EL OLEAJE DEL MAR
// ============================================================================
// PEDIDO: "que el oceano, sus olas sean niveles de agua moviendose en la
// superficie del agua, arriba y luego bajan, y saquen espuma".
//
// La superficie del mar sube y baja de verdad: cada esquina de la malla del
// agua se desplaza en vertical con tres trenes de ola que viajan, y el
// desplazamiento va A ESCALONES DE UN PIXEL (1/16 de bloque): son niveles de
// agua que suben y luego bajan, no una lamina que se ondula.
//
// Cuanto se mueve cada esquina lo decide el mallador (amplitud de 0 a 1):
//   - con el FONDO: en la orilla casi nada, a 6 bloques de hondo, todo;
//   - solo el MAR a su cota se mueve entero; un lago, un tercio; un rio (que
//     ya lleva su corriente), casi nada.
// La amplitud viaja al shader escondida en la U de la textura (U + 8 * codigo:
// la textura se repite, asi que no se nota y no hace falta otro atributo).
//
// ⚠️ La forma de la ola esta escrita DOS veces: aqui (para que la espuma sepa
// donde hay cresta) y en el shader de vertices (render/TerrenoGL.h). Tienen
// que decir lo mismo; tests/test_espuma.cpp vigila que las cifras coincidan.
//
// Los numeros de onda son multiplos de 2*pi/16: la ola cabe un numero entero
// de veces en un chunk y no se rompe en sus bordes.
// ============================================================================

#include <cmath>

namespace Oleaje {

constexpr int   CODIGOS  = 15;          // la amplitud, cuantizada de 0 a 15
constexpr float PASO_UV  = 8.0f;        // lo que suma cada codigo a la U
constexpr float ALTO     = 0.34f;       // bloques que sube (y baja) la cresta en mar abierto
constexpr float K        = 0.39269908f; // 2*pi/16
constexpr float ESCALON  = 1.0f / 16.0f;
constexpr int   FONDO_PLENO = 6;        // con este fondo la ola ya es entera
constexpr int   COTA_DEL_MAR = 62;      // TerrainGen::ClimateGenerator::SEA_LEVEL

// ⭐ EL COLOR DEL AGUA CON EL FONDO. PEDIDO: "que el cambio [...] del agua sea
// mas suave, realista y cambie de color mas lento". El agua se oscurecia un 7%
// por bloque de fondo y a los 6 ya estaba al maximo: en una orilla con algo de
// pendiente pasaba de clara a oscura en tres o cuatro casillas. Ahora llega al
// mismo oscuro a los 12 bloques: la mitad de deprisa.
constexpr int   FONDO_MAX = 12;
constexpr float SOMBRA_MAX = 0.42f;
inline float sombraDeFondo(float fondo) {
    if (fondo < 0.0f) fondo = 0.0f;
    if (fondo > (float)FONDO_MAX) fondo = (float)FONDO_MAX;
    return SOMBRA_MAX * fondo / (float)FONDO_MAX;
}

inline bool esCotaDeMar(int y) { return y == COTA_DEL_MAR || y == COTA_DEL_MAR - 1; }

// Cuanto oleaje le toca a una columna de agua (0..1). `fondo` son las celdas
// de agua que tiene debajo la de la superficie.
inline float amplitudDeColumna(int fondo, bool conCorriente, bool enElMar) {
    if (fondo < 0) fondo = 0;
    float a = (float)(fondo > FONDO_PLENO ? FONDO_PLENO : fondo) / (float)FONDO_PLENO;
    if (conCorriente) a *= 0.20f;
    if (!enElMar) a *= 0.35f;
    return a;
}

inline int codigo(float amplitud) {
    const int c = (int)std::floor(amplitud * (float)CODIGOS + 0.5f);
    return c < 0 ? 0 : (c > CODIGOS ? CODIGOS : c);
}
inline float amplitudDeCodigo(int c) { return (float)c / (float)CODIGOS; }

// La forma de la ola, de -1 a 1: tres trenes que viajan en direcciones
// distintas. (Las mismas cifras que el shader.)
inline float forma(float x, float z, float t) {
    return 0.52f * std::sin(K * x - 0.9f * t) +
           0.28f * std::sin(K * (x + 2.0f * z) - 1.3f * t) +
           0.20f * std::sin(K * (z - 2.0f * x) + 1.1f * t);
}

// Lo que sube o baja la superficie ahi, en bloques y a escalones de un pixel.
inline float altura(float x, float z, float t, float amplitud) {
    return std::floor(amplitud * ALTO * forma(x, z, t) / ESCALON + 0.5f) * ESCALON;
}

// Cuanta espuma lleva la cresta (0 = ninguna): solo lo alto de la ola.
inline float espumaDeCresta(float x, float z, float t, float amplitud) {
    float f = (forma(x, z, t) - 0.45f) / 0.45f;
    f = f < 0.0f ? 0.0f : (f > 1.0f ? 1.0f : f);
    return amplitud * f * f * (3.0f - 2.0f * f);
}

}  // namespace Oleaje
