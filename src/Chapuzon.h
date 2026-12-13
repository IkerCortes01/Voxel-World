#pragma once
// ============================================================================
// ⭐ EL CHAPUZON: LO QUE PASA CUANDO ALGO CAE AL AGUA (2026-12-13)
// ============================================================================
// PEDIDO: "al tirar items, bloques sueltos y entidades y el jugador, en el agua,
// dependiendo de cuantos bloques de agua en el radio del item o bloque caiga,
// dara un nivel de salpicar particulas de agua y dar espuma, esto con un nuevo
// parametro de items que calcular, su densidad y peso del item/bloque suelto o
// entidad y jugador, y tambien para bloques en modo Falling por gravedad".
//
// LA FISICA (simplificada, pero con las magnitudes de verdad):
//
//   * Lo que salpica es la ENERGIA con que entra: E = 1/2 * m * v^2 (julios).
//     Una piedra de 60 cm (560 kg) a 10 m/s son 28.000 J; una tuna (0,2 kg) a
//     3 m/s, menos de 1 J. El oido y el ojo responden al LOGARITMO de la
//     energia (por eso hay decibelios), asi que la intensidad sale del log10:
//     de ~0,1 J (nada) a ~100.000 J (un bloque desde lo alto: el maximo).
//
//   * El AGUA QUE HAY ALREDEDOR manda tanto como la energia. Se cuentan las
//     celdas de agua en una esfera de radio 2 alrededor del punto de entrada
//     (33 como mucho). En un charco (1-3 celdas) el agua no tiene de donde
//     levantarse: poca salpicadura y nada de columna. En un lago, todo.
//
//   * La DENSIDAD frente a la del agua (1000 kg/m3) decide la FORMA:
//       - lo denso (piedra, metal) entra de punta y se hunde: abre un crater y
//         levanta una COLUMNA estrecha y alta (las gotas salen rapidas y hacia
//         arriba), con poca espuma porque se lleva el aire hacia el fondo;
//       - lo ligero (madera, hojas, nieve) choca de plano y se queda arriba:
//         salpicadura BAJA y ANCHA y mucha espuma, porque bate la superficie.
//     Y lo que es menos denso que el agua FLOTA (ver `flota`).
//
// Puro: sin mundo ni OpenGL. main.cpp cuenta el agua y pinta las gotas.
// ============================================================================

#include <cmath>

namespace Chapuzon {

constexpr float DENSIDAD_AGUA = 1000.0f;     // kg/m3
constexpr int RADIO_AGUA = 2;                // la esfera donde se cuenta el agua
constexpr int AGUA_PLENA = 20;               // con esto o mas, cuenta como agua abierta

// LO QUE CAE: su densidad (kg/m3) y su masa (kg).
struct Cuerpo {
    float densidad = 1000.0f;
    float masa = 1.0f;
};

// Las entidades: densidad media del cuerpo (un mamifero con los pulmones
// llenos, ~985: por eso se flota muerto) y masa de un adulto.
inline Cuerpo jugador() { return { 985.0f, 70.0f }; }
inline Cuerpo pecari() { return { 990.0f, 25.0f }; }        // pecari de collar adulto, 20-30 kg
inline Cuerpo colibri() { return { 900.0f, 0.0045f }; }     // colibri de pico ancho, 3-4 g

// Un ITEM suelto no es un bloque entero: es el objeto en la mano. Se toma un
// volumen de unos 5 litros (una piedra que se agarra con una mano, una pina,
// un lingote grande), con su densidad de verdad.
constexpr float VOLUMEN_ITEM_M3 = 0.005f;
inline Cuerpo item(float densidad) { return { densidad, densidad * VOLUMEN_ITEM_M3 }; }

// ¿Flota? Lo que es menos denso que el agua.
inline bool flota(float densidad) { return densidad < DENSIDAD_AGUA; }

// Cuanto se hunde algo que flota: la fraccion de su alto bajo la linea del
// agua es su densidad relativa (Arquimedes). Una tabla de pino (500) va medio
// fuera; el hielo (917), casi entera dentro.
inline float fraccionHundida(float densidad) {
    const float f = densidad / DENSIDAD_AGUA;
    return f < 0.05f ? 0.05f : (f > 1.0f ? 1.0f : f);
}

// LA SALPICADURA
struct Salpicadura {
    int gotas = 0;           // particulas de agua que saltan
    float fuerza = 0.0f;     // 0..1: lo rapido que salen (la Espuma la convierte en velocidad)
    int espuma = 0;          // copos de espuma que quedan flotando
    float abertura = 0.5f;   // 0 columna estrecha (denso) .. 1 abanico bajo y ancho (ligero)
    float intensidad = 0.0f; // 0..1, para el sonido
};

// `velocidad` en m/s al tocar el agua (positiva), `celdasAgua` las celdas de
// agua en la esfera de radio RADIO_AGUA alrededor de donde entra.
inline Salpicadura calcular(const Cuerpo& c, float velocidad, int celdasAgua) {
    Salpicadura s;
    if (celdasAgua <= 0 || velocidad <= 0.3f || c.masa <= 0.0f) return s;
    const float energia = 0.5f * c.masa * velocidad * velocidad;            // julios
    // log10: 0,1 J -> 0 ; 100.000 J -> 1.
    float i = (std::log10(energia + 1e-6f) + 1.0f) / 6.0f;
    i = i < 0.0f ? 0.0f : (i > 1.0f ? 1.0f : i);
    // El agua que hay: un charco apaga casi todo; el agua abierta no.
    const float agua = celdasAgua >= AGUA_PLENA ? 1.0f : (float)celdasAgua / (float)AGUA_PLENA;
    const float factorAgua = 0.15f + 0.85f * std::sqrt(agua);
    i *= factorAgua;
    s.intensidad = i;
    if (i < 0.02f) return s;
    // La forma, por la densidad relativa (en escala log: de 0,1 a 10 veces el agua).
    float rel = std::log10(c.densidad / DENSIDAD_AGUA);                     // -1 .. +1
    rel = rel < -1.0f ? -1.0f : (rel > 1.0f ? 1.0f : rel);
    s.abertura = 0.5f - 0.5f * rel;                                         // ligero 1, denso 0
    s.gotas = (int)std::lround(3.0f + 70.0f * i * i + 20.0f * i);
    // Lo denso dispara las gotas mas rapido (la columna); lo ligero, mas flojas y abiertas.
    s.fuerza = i * (0.75f + 0.35f * (1.0f - s.abertura));
    if (s.fuerza > 1.0f) s.fuerza = 1.0f;
    // La espuma: lo ligero bate la superficie; lo denso se lleva el aire abajo.
    s.espuma = (int)std::lround((2.0f + 22.0f * i) * (0.35f + 0.65f * s.abertura) * (0.3f + 0.7f * agua));
    return s;
}

} // namespace Chapuzon
