#pragma once
// ============================================================================
// ⭐ EL GRANIZO SE ACUMULA EN EL SUELO Y SE DERRITE (2026-12-13)
// ============================================================================
// PEDIDO: "que en el granizo, el granizo pueda acumularse en el suelo o zonas,
// pero cuando deja de llover, poco a poco se derrita en 10 minutos, y tengan
// colision etc."
//
// LO REAL: una granizada deja una capa de 1 a 5 cm de bolitas sobre lo que
// queda al cielo (el suelo, los techos, las rocas), mas gruesa donde cae mas.
// En cuanto para, se funde -- no toda a la vez: al sol antes, a la sombra
// despues --, y en un rato templado no queda nada.
//
// EN EL JUEGO:
//   * El granizo es una CAPA CON NIVELES (BLOCK_GRANIZO_L1..L3), como la
//     nieve: tiene colision, se pisa, los items se posan encima.
//   * Mientras graniza, cada segundo caen columnas al azar alrededor del
//     jugador (mas cuanto mas fuerte): la primera cosa al cielo de esa columna
//     recibe un nivel. Solo sobre lo macizo (no en el agua, las hojas, la
//     hierba alta); sobre granizo, el nivel sube hasta NIVEL_MAX.
//   * Cuando para, cada celda baja de nivel segun `nivelPermitido`: a los 600 s
//     (10 minutos) no queda ninguna. Cada celda tiene su ritmo (el hash de su
//     posicion: una al sol, otra a la sombra), asi que se derrite a manchas.
//
// Puro (sin el motor): lo prueba tests/test_granizo_suelo.cpp.
// ============================================================================

#include <cmath>
#include <cstdint>

namespace GranizoSuelo {

constexpr float FUNDIR_SEG = 600.0f;     // 10 minutos: no queda nada
constexpr int   NIVEL_MAX = 3;           // 5 px de 16: unos 4 cm de bolitas
constexpr float RADIO = 20.0f;           // donde cae alrededor del jugador
constexpr float UMBRAL = 0.15f;          // menos que esto es una llovizna de hielo: no cuaja

inline uint32_t hashCelda(int x, int y, int z) {
    uint32_t h = (uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u ^ (uint32_t)z * 83492791u ^ 0x6A11u;
    h ^= h >> 15; h *= 2246822519u; h ^= h >> 13;
    return h;
}

// Cuantas columnas reciben granizo por segundo con esta intensidad (0..1).
inline float columnasPorSegundo(float intensidad) {
    if (intensidad < UMBRAL) return 0.0f;
    return 14.0f * intensidad;
}

// El nivel que le queda a una celda tras `seg` segundos sin granizo.
//
// Cada celda tiene SU final (el hash de su posicion: al sol o a la sombra),
// entre el 40 % y el 100 % de FUNDIR_SEG -- de 4 a 10 minutos -- y hasta
// entonces pierde sus niveles a ritmo constante. Asi se funde POCO A POCO y a
// manchas: a los 5 minutos ya hay calvas, y a los 10 no queda nada.
// (MEDIDO en el test: la primera version restaba un desfase fijo y a los 5
// minutos no se habia ido ni una celda: todo desaparecia al final.)
inline int nivelPermitido(float seg, uint32_t hash) {
    if (seg <= 0.0f) return NIVEL_MAX;
    if (seg >= FUNDIR_SEG) return 0;
    const float sombra = (float)(hash & 0xFFu) / 255.0f;           // 0 al sol .. 1 a la sombra
    const float fin = FUNDIR_SEG * (0.40f + 0.60f * sombra);
    if (seg >= fin) return 0;
    const int n = (int)std::ceil((float)NIVEL_MAX * (1.0f - seg / fin));
    return n < 0 ? 0 : (n > NIVEL_MAX ? NIVEL_MAX : n);
}

} // namespace GranizoSuelo
