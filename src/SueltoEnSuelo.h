#pragma once
// ============================================================================
// ⭐ LO QUE HAY SUELTO EN EL SUELO: CUANTAS PIEZAS SE VEN = CUANTAS SE RECOGEN
// ============================================================================
// PEDIDO (2026-12-06): "añade los palos como modelo 3D tirado por el mundo,
// cerca de arboles sera comun verlos, y que dependiendo de cuantos palos se
// ven en el modelo, el jugador obtendra esa cantidad de items, si se ven 3, le
// dara 3, y lo mismo con las piedritas y pedernal etc, y has que las
// piedritas sean muy comunes".
//
// UNA SOLA VERDAD. El mallador dibuja N piezas (cantos o palos) en cada bloque
// suelto, y al romperlo getBlockDrops da N items. Las dos cosas salen de ESTA
// funcion, con la posicion del bloque como semilla: no hay estado guardado y
// no pueden desacordarse nunca. (Antes el mallador ponia de 3 a 6 cantos y al
// romperlo se recogia 1.)
//
// Puro y sin dependencias: lo prueban tests/test_suelto_en_suelo.cpp.
// ============================================================================

#include <cstdint>
#include <climits>   // INT_MIN: DROP_SIN_POSICION en main.cpp

namespace Suelto {

// El hash de siempre del mallador de guijarros (mismas constantes): la
// colocacion de cada canto no cambia respecto a antes.
inline uint32_t semilla(int wx, int wy, int wz) {
    uint32_t hp = (uint32_t)(wx * 73856093) ^ (uint32_t)(wy * 19349663) ^ (uint32_t)(wz * 83492791);
    hp ^= hp >> 13; hp *= 1274126177u; hp ^= hp >> 16;
    return hp;
}
inline uint32_t mezcla(uint32_t hp, uint32_t sal) {
    uint32_t v = hp ^ (sal * 2654435761u);
    v ^= v >> 15; v *= 2246822519u; v ^= v >> 13;
    v *= 3266489917u; v ^= v >> 16;
    return v;
}

constexpr int MAX_CANTOS = 5;     // piedritas, pedernal, cobre... de 1 a 5
constexpr int MAX_PALOS  = 4;     // palos caidos, de 1 a 4

// Cuantos cantos (esPalos = false) o palos (true) hay en este bloque.
// Sesgado hacia pocos: lo mas comun es 1-2, y un monton de 5 se celebra.
inline int cuantos(bool esPalos, int wx, int wy, int wz) {
    const uint32_t m = mezcla(semilla(wx, wy, wz), 1u) % 100u;
    if (esPalos) return m < 40 ? 1 : m < 72 ? 2 : m < 92 ? 3 : 4;
    return m < 34 ? 1 : m < 62 ? 2 : m < 82 ? 3 : m < 94 ? 4 : 5;
}

} // namespace Suelto
