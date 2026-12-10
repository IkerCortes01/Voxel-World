#pragma once

#include <cstdint>

// ============================================================================
// ⭐ LA LLUVIA EN EL SUELO: LO QUE SE MOJA Y LOS CHARCOS
// ============================================================================
// PEDIDO: "quiero que cuando llueva deje charcos que se encharcan o que fluyen,
// y pon mas oscuro el pasto, la madera, las hojas de los arboles y todo lo que
// quede tiempo en la lluvia".
//
// Dos cosas, las dos sin mundo ni OpenGL para poder probarlas:
//
//   LO MOJADO   un numero de 0 a 1 que sube mientras llueve y baja despacio
//               cuando escampa. El dibujo oscurece con el todo lo que esta a
//               la intemperie (lo mas alto de cada columna: el pasto, la copa
//               de los arboles, los techos). Bajo techo no se moja nada.
//               Se dibuja en PASOS (0..PASOS): solo al cambiar de paso hay que
//               rehacer las mallas, no en cada instante.
//
//   LOS CHARCOS una casilla de agua de nivel minimo (Compuesto::Agua::charco)
//               que nace con la lluvia sobre suelo macizo. Sus reglas de
//               movimiento estan en AguaFlujo.h: cae si tiene hueco debajo,
//               escurre hacia el escalon de al lado, y donde no puede bajar
//               mas se queda: se encharca. Al escampar se van secando.
// ============================================================================
namespace Charcos {

// Con cuanta lluvia (0..1, Clima::Perfil::agua bajo la nube) se considera que
// llueve, y por debajo de cuanta, que ha escampado.
constexpr float LLUEVE = 0.15f;
constexpr float ESCAMPA = 0.05f;

// Lo que tarda en empaparse todo con lluvia fuerte, y en secarse despues.
constexpr float SEGUNDOS_EN_MOJARSE = 50.0f;
constexpr float SEGUNDOS_EN_SECARSE = 160.0f;

constexpr int PASOS = 3;

// Lo mojado, `dt` segundos despues.
inline float mojadoTras(float mojado, float lluvia, float dt) {
    if (lluvia >= LLUEVE) mojado += dt * (0.4f + 0.6f * lluvia) / SEGUNDOS_EN_MOJARSE;
    else if (lluvia < ESCAMPA) mojado -= dt / SEGUNDOS_EN_SECARSE;
    return mojado < 0.0f ? 0.0f : (mojado > 1.0f ? 1.0f : mojado);
}
// El paso con el que se dibuja: 0 seco, PASOS empapado.
inline int pasoDe(float mojado) {
    const int p = (int)(mojado * (float)PASOS + 0.999f);
    return p < 0 ? 0 : (p > PASOS ? PASOS : p);
}
// El color de algo mojado: mas oscuro y un punto mas frio (el azul baja
// menos), como la tierra empapada que ya tenia el juego. Empapado del todo
// queda al 66 % de su brillo.
inline void oscurecer(int paso, float& r, float& g, float& b) {
    if (paso <= 0) return;
    const float k = (float)(paso > PASOS ? PASOS : paso) / (float)PASOS;
    r *= 1.0f - 0.36f * k;
    g *= 1.0f - 0.34f * k;
    b *= 1.0f - 0.28f * k;
}

// Cuantas casillas se miran por tanda (cada MEDIO segundo) alrededor del
// jugador, y en que radio.
constexpr int RADIO = 28;
// (Eran 10 y 14. Cada charco que nace o se seca cambia un bloque, y eso obliga
// a rehacer la malla de su chunk: veinte por segundo, lloviendo, trababan el
// juego. Con 3 y 4 los charcos tardan algo mas en salir y en irse.)
constexpr int MUESTRAS = 3;
constexpr int MUESTRAS_SECAR = 4;
constexpr double TANDA_S = 0.5;

// ¿Nace un charco en esta casilla? Donde el agua se quedaria: con algun lado
// cerrado (un rincon, el pie de un muro, una hondonada) siempre; en llano
// abierto, solo en una de cada cuatro casillas, para que el campo no se
// vuelva un espejo. `azar` decide ademas segun lo fuerte que llueve.
inline bool naceCharco(int x, int z, int ladosCerrados, float lluvia, uint32_t azar) {
    if (lluvia < LLUEVE) return false;
    if ((float)(azar % 1000u) >= 1000.0f * (0.25f + 0.75f * lluvia)) return false;
    if (ladosCerrados > 0) return true;
    uint32_t h = (uint32_t)x * 73856093u ^ (uint32_t)z * 19349663u;
    h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
    return (h & 3u) == 0u;
}

}  // namespace Charcos
