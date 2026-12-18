#pragma once
// ============================================================================
// ⭐ QUE AGUA ES: MAR, RIO, LAGO, CHARCO SUELTO O AGUA ESTANCADA
// ============================================================================
// PEDIDO (2026-12-05): "quitale el color azul al agua, pero que en el oceano si
// sea azul, y que si esta suelta, sera un 79% transparente y deje ver todo desde
// su superficie y dentro, pero en lagos y rios si sea o de color verde, por
// plantas, o sea azul de diferentes tonos dependiendo del bioma, y si esta
// estancada sea o algo marron, verdosa etc".
//
// COMO VIAJA EL TIPO HASTA EL SHADER. El vertice del agua ya va lleno: el color
// lleva la hondura (proporcion verde/azul, de ahi sale la transparencia) y la U
// lleva el codigo del oleaje. Queda la PARTE ENTERA DE LA V: la textura se
// repite (GL_REPEAT), asi que sumarle 4, 8, 12... no cambia ni un texel, y el
// shader la recupera con floor(v / 4). Cero bytes nuevos por vertice.
//
// Los tonos son INFERIDOS de como se ve el agua real (no hay medida en el
// proyecto): el mar abierto, azul; rios y lagos de bosque, verdosos por algas
// y plantas; los de montana, azules frios; los de desierto, turquesa sobre
// fondo claro; el agua estancada, parda-verdosa por materia organica.
// ============================================================================

#include <cmath>
#include <cstdint>
#include "../terrain/BiomeTypes.h"

namespace AguaTipo {

enum Tipo : int {
    POR_DEFECTO = 0,   // lava y lo que no se clasifica: como siempre
    OCEANO      = 1,   // azul (la textura de siempre)
    SUELTA      = 2,   // charco o agua puesta: 79 % transparente, casi sin color
    VERDE       = 3,   // rio o lago de bosque, planicie u ocotal
    AZUL_FRIO   = 4,   // rio o lago de montana
    TURQUESA    = 5,   // rio u oasis de desierto o playa
    ESTANCADA   = 6    // parda y verdosa
};

constexpr float PASO_V = 4.0f;              // el tipo va de 4 en 4 en la V
inline float codigoV(int tipo) { return PASO_V * (float)tipo; }

// bioma: el de la columna. corriente: el agua se mueve (rio). cotaMar: esta a
// la altura del mar. hondura: bloques de agua debajo. vecinasAgua: de 8.
inline int clasificar(uint8_t bioma, bool corriente, bool cotaMar, int hondura, int vecinasAgua) {
    using namespace TerrainGen;
    if (bioma == BIOME_OCEAN_DEEP || bioma == BIOME_OCEAN) return OCEANO;
    if (bioma == BIOME_BEACH && cotaMar && hondura >= 3) return OCEANO;
    // Suelta: poca agua, sin cuerpo alrededor (la que pone el jugador, un
    // charco de lluvia, lo que queda de un derrame).
    if (!corriente && hondura <= 1 && vecinasAgua <= 2) return SUELTA;
    // Estancada: quieta y somera, con cuerpo (orillas de charca, pantano).
    if (!corriente && hondura <= 1) return ESTANCADA;
    switch (bioma) {
        case BIOME_MOUNTAINS: case BIOME_MOUNTAIN_PEAKS: return AZUL_FRIO;
        case BIOME_DESERT: case BIOME_BEACH:             return TURQUESA;
        case BIOME_FOREST: case BIOME_PLAINS:
        case BIOME_OCOTAL_BLANCO: case BIOME_OCOTAL_CHINO: case BIOME_OCOTAL_MIXTO:
            return VERDE;
        default: return AZUL_FRIO;
    }
}

// ⭐ EL CUADRO DEL GIF DEL AGUA (2026-12-17). PEDIDO: "has que el agua tenga todas
// sus texturas como un bloque" (y el bloque es un GIF de 16 cuadros). El que toca
// a los `t` segundos con `retardo` por cuadro; -1 si no hay animacion. Lo usa
// TextureManager::animarAguaEnArray (main.cpp).
inline int cuadroDeAnimacion(double t, double retardo, int n) {
    if (n <= 0 || !(retardo > 0.0)) return -1;
    double c = std::fmod(t / retardo, (double)n);
    if (c < 0.0) c += (double)n;
    const int k = (int)c;
    return k >= n ? 0 : k;
}

} // namespace AguaTipo
