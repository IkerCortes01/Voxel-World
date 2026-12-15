#pragma once
// ============================================================================
// DONDE APARECE EL JUGADOR EN UN MUNDO NUEVO
// ============================================================================
// PEDIDO: "que jamas puedas aparecer en el oceano, rios y lugares no solidos al
// crear un mundo".
//
// LO QUE FALLABA. El buscador de antes miraba los bloques de alrededor del
// origen (0, 0), a 32 bloques como mucho. Si el origen caia en el mar -- y con
// rios de cien bloques de ancho o un lago encima, tambien -- no encontraba
// nada y devolvia el propio origen: el jugador aparecia en el agua. Ademas solo
// conocia el agua del mar (BLOCK_WATER); la lamina de un rio es otro bloque y
// la tomaba por suelo.
//
// AHORA SE DECIDE EN DOS PASOS:
//   1. AQUI, preguntando al generador (sin chunks, es una funcion de la
//      posicion y la semilla): se recorre el mundo en anillos desde el origen
//      hasta dar con TIERRA FIRME -- ni mar, ni rio, ni lago, ni la orilla de
//      ninguno -- con margen alrededor. Puede estar a miles de bloques.
//   2. En el juego, ya con los chunks de ese sitio cargados, se elige el
//      bloque exacto (suelo macizo, sin copa de arbol ni agua).
// Si el paso 2 no encuentra nada, se usa la columna del paso 1, que ya es
// tierra: al agua no se va nunca.
//
// Sin OpenGL ni estado del juego: se prueba tal cual.
// ============================================================================

#include <cmath>

namespace Aparicion {

constexpr int   SOBRE_EL_MAR = 2;       // el suelo, al menos tantos bloques por encima del mar
constexpr float MARGEN = 6.0f;          // y tierra firme tambien a esta distancia, todo alrededor
constexpr int   RADIO_MAX = 12000;      // hasta donde se busca

// Â¿Es tierra firme esta columna? `G` es el generador de terreno
// (TerrainGenerator, o cualquiera con GetColumnData y SEA_LEVEL).
template <class G>
bool columnaFirme(const G& g, float x, float z) {
    const auto c = g.GetColumnData(x, z);
    if (c.isOcean || c.isRiverBed || c.lakeLevel >= 0) return false;
    if (c.riverStrength > 0.0f) return false;                   // el talud de un cauce
    return c.surfaceHeight >= G::SEA_LEVEL + SOBRE_EL_MAR;
}

// La columna y un anillo a su alrededor: ni ella ni lo que la rodea es agua.
template <class G>
bool sitioFirme(const G& g, float x, float z) {
    if (!columnaFirme(g, x, z)) return false;
    for (int a = 0; a < 8; ++a) {
        const float ang = (float)a * 0.7853982f;
        if (!columnaFirme(g, x + std::cos(ang) * MARGEN, z + std::sin(ang) * MARGEN)) return false;
    }
    // ⭐ Y EL CUADRADO ENTERO, cada 2 bloques (2026-12-15). Con la tierra a ras del
    // mar hundida (TerrainGenerator::HundirRasDelMar) la costa queda mas cerca y
    // entre los 8 puntos del anillo se colaba agua. MEDIDO: semilla 174218, 2
    // columnas mojadas a 4 bloques del sitio. Solo se paga en el candidato que
    // ya paso el anillo (49 columnas).
    for (int dx = -6; dx <= 6; dx += 2)
        for (int dz = -6; dz <= 6; dz += 2)
            if (!columnaFirme(g, x + (float)dx, z + (float)dz)) return false;
    return true;
}

// El sitio de tierra firme mas cercano a (cx, cz). Anillos cada vez mas
// anchos: cerca se mira fino (cada 8 bloques) y lejos, mas grueso, para que
// un origen en mitad del oceano no tarde. Devuelve false si no hay tierra en
// RADIO_MAX bloques a la redonda (un mundo que es todo mar).
template <class G>
bool buscar(const G& g, int cx, int cz, int& outX, int& outZ) {
    if (sitioFirme(g, (float)cx, (float)cz)) { outX = cx; outZ = cz; return true; }
    for (int r = 8; r <= RADIO_MAX;) {
        const int paso = r < 512 ? 8 : (r < 2048 ? 16 : 48);
        const int n = (int)(6.2831853f * (float)r / (float)paso) + 1;
        for (int k = 0; k < n; ++k) {
            const float ang = 6.2831853f * (float)k / (float)n;
            const int x = cx + (int)std::lround(std::cos(ang) * (float)r);
            const int z = cz + (int)std::lround(std::sin(ang) * (float)r);
            if (sitioFirme(g, (float)x, (float)z)) { outX = x; outZ = z; return true; }
        }
        r += paso;
    }
    return false;
}

} // namespace Aparicion
