#pragma once
// ============================================================================
// LA ESPUMA: COMO SE VEN LAS CORRIENTES
// ============================================================================
// PEDIDO: "arregla los rios, lagos y oceanos para que tengan corrientes, solo
// particulas blancas de espuma que son similares a las nubes pero salpican
// gotas de agua o fluyen uniforme".
//
// La corriente no se pinta en el agua: se VE por lo que arrastra. Dos clases
// de mota, las dos blancas:
//
//   COPO   una mancha plana de espuma posada en la superficie, como una nube
//          pequena. Va a la velocidad del agua que tiene debajo: en un rio
//          baja con el cauce; en un lago o en el mar, despacio y todas a una
//          ("fluyen uniforme"). Aparece y se va poco a poco.
//   GOTA   una salpicadura: sale despedida hacia arriba y cae. Nace al pie de
//          una cascada y donde un copo choca con la orilla o con una piedra.
//
// De donde sale la velocidad lo dice el juego (el rio lleva su direccion, el
// motor hidraulico su caudal). El agua quieta y abierta -- lagos y oceanos --
// no tenia ninguna: aqui se le da una DERIVA, un campo suave que solo depende
// del sitio, asi que dos motas vecinas van hacia el mismo lado.
//
// Sin OpenGL ni estado del juego: el mundo entra por un adaptador, y se prueba
// con uno de mentira (tests/test_espuma.cpp).
//
//   struct Mundo {
//       bool esAgua(int x, int y, int z);
//       bool esSolido(int x, int y, int z);
//       float altura(int x, int y, int z);            // 0..1, lo que llena el agua su celda
//       bool corriente(int x, int y, int z, float& vx, float& vz);   // false = agua quieta
//   };
// ============================================================================

#include <cmath>
#include <cstdint>
#include <vector>

#include "Oleaje.h"

namespace Espuma {

constexpr int MAX_MOTAS = 700;
constexpr float RADIO = 30.0f;              // hasta donde se siembra, alrededor del jugador
constexpr float MUESTRAS_POR_SEG = 260.0f;  // columnas que se miran cada segundo
constexpr float DERIVA = 0.32f;             // bloques/s del agua quieta y abierta

struct Mota {
    float x = 0, y = 0, z = 0;
    float vx = 0, vy = 0, vz = 0;
    float vida = 0, vidaMax = 1;
    float tam = 0.3f;
    bool gota = false;
    float ola = 0.0f;           // cuanto oleaje tiene el agua donde nacio (0..1): sube y baja con el
    uint32_t forma = 1u;        // de aqui sale el monton de burbujas de este copo
};

// ⭐ LA ESPUMA TIENE VOLUMEN. PEDIDO: "que la espuma sea 3D y realista".
// Un copo ya no es una mancha plana: es un MONTON DE BURBUJAS, de dos a cinco
// bloquecitos bajos de tamanos distintos, medio hundidos en el agua. Nace
// pequeno, se esponja, y al final las burbujas de fuera revientan una a una
// antes de que se deshaga el centro. Una gota es un cubito.
struct Cubo {
    float x = 0, y = 0, z = 0;      // el centro de la base
    float lado = 0, alto = 0;
};
constexpr int MAX_CUBOS = 5;

// La deriva del agua abierta en un punto: suave, sin saltos, igual siempre.
inline void deriva(float x, float z, float& vx, float& vz) {
    const float ang = 2.4f * std::sin(x * 0.011f + 1.3f) * std::cos(z * 0.013f - 0.4f) +
                      1.7f * std::sin((x + z) * 0.006f) + 0.9f;
    vx = std::cos(ang) * DERIVA;
    vz = std::sin(ang) * DERIVA;
}

struct Sistema {
    std::vector<Mota> motas;
    uint32_t azar = 0x2545F491u;
    float debe = 0.0f;          // muestras que tocan y aun no se han hecho

    float unidad() {            // 0..1
        azar ^= azar << 13; azar ^= azar >> 17; azar ^= azar << 5;
        return (float)(azar & 0xFFFFFFu) / 16777216.0f;
    }
    float entre(float a, float b) { return a + (b - a) * unidad(); }

    int copos() const { int n = 0; for (const Mota& m : motas) if (!m.gota) ++n; return n; }
    int gotas() const { return (int)motas.size() - copos(); }

    float reloj = 0.0f;         // la hora del oleaje (la misma que usa el dibujo del agua)

    void copo(float x, float y, float z, float vx, float vz, float ola = 0.0f) {
        if ((int)motas.size() >= MAX_MOTAS) return;
        Mota m;
        m.x = x; m.y = y; m.z = z;
        m.vx = vx; m.vz = vz;
        m.vidaMax = m.vida = entre(2.6f, 5.5f);
        m.tam = entre(0.16f, 0.46f);
        m.ola = ola;
        m.forma = azar | 1u;
        motas.push_back(m);
    }

    // El monton de burbujas de una mota, ahora. Devuelve cuantos cubos son.
    static int cubos(const Mota& m, Cubo* out) {
        if (m.vida <= 0.0f || m.vidaMax <= 0.0f) return 0;
        const float f = m.vida / m.vidaMax;                     // 1 recien nacida, 0 al morir
        if (m.gota) {
            out[0].x = m.x; out[0].y = m.y; out[0].z = m.z;
            out[0].lado = out[0].alto = m.tam;
            return 1;
        }
        uint32_t a = m.forma;
        auto u = [&a]() {                                       // 0..1, siempre igual para esta mota
            a ^= a << 13; a ^= a >> 17; a ^= a << 5;
            return (float)(a & 0xFFFFu) / 65536.0f;
        };
        const int total = 2 + (int)(u() * 3.999f);              // de 2 a 5
        const float edad = 1.0f - f;                            // nace pequena y se esponja en el primer 15% de su vida
        const float esponja = 0.35f + 0.65f * std::sin(1.5707963f * (edad > 0.15f ? 1.0f : edad / 0.15f));
        int n = 0;
        for (int i = 0; i < total && n < MAX_CUBOS; ++i) {
            const float ang = u() * 6.2831853f, lejos = i == 0 ? 0.0f : (0.35f + 0.65f * u());
            const float lado = m.tam * (i == 0 ? 0.80f : 0.35f + 0.40f * u());
            const float alto = lado * (0.40f + 0.35f * u());
            // Las de fuera revientan antes: la i-esima aguanta hasta que queda
            // un (0.07 * i) de vida. La del centro, hasta el final.
            if (f < 0.07f * (float)i) continue;
            Cubo& q = out[n++];
            q.x = m.x + std::cos(ang) * lejos * m.tam;
            q.z = m.z + std::sin(ang) * lejos * m.tam;
            q.lado = lado * esponja;
            q.alto = alto * esponja;
            q.y = m.y - 0.30f * q.alto;                         // medio hundida
        }
        return n;
    }
    void salpicar(float x, float y, float z, int cuantas, float fuerza) {
        for (int k = 0; k < cuantas && (int)motas.size() < MAX_MOTAS; ++k) {
            Mota m;
            m.gota = true;
            m.x = x; m.y = y; m.z = z;
            m.forma = azar | 1u;
            const float a = entre(0.0f, 6.2831853f), h = entre(0.3f, 1.0f) * fuerza;
            m.vx = std::cos(a) * h * 0.9f;
            m.vz = std::sin(a) * h * 0.9f;
            m.vy = entre(1.6f, 3.4f) * (0.6f + 0.4f * fuerza);
            m.vidaMax = m.vida = entre(0.5f, 1.1f);
            m.tam = entre(0.04f, 0.09f);
            motas.push_back(m);
        }
    }

    // Mira unas cuantas columnas al azar alrededor del jugador y siembra
    // espuma donde el agua se mueve.
    template <class Mundo>
    void sembrar(Mundo& w, float px, float py, float pz, float dt) {
        debe += dt * MUESTRAS_POR_SEG;
        if (debe > 80.0f) debe = 80.0f;         // un tiron largo no lo paga de golpe
        while (debe >= 1.0f) {
            debe -= 1.0f;
            if ((int)motas.size() >= MAX_MOTAS) continue;
            const int x = (int)std::floor(px + entre(-RADIO, RADIO));
            const int z = (int)std::floor(pz + entre(-RADIO, RADIO));
            // La superficie: la primera celda de agua con algo que no es agua encima.
            int y = (int)std::floor(py) + 7;
            bool hay = false;
            for (int k = 0; k < 26; ++k, --y) {
                if (w.esAgua(x, y, z) && !w.esAgua(x, y + 1, z)) { hay = true; break; }
            }
            if (!hay || w.esSolido(x, y + 1, z)) continue;      // sin agua, o agua bajo techo
            const float ys = (float)y + w.altura(x, y, z) + 0.03f;
            const float fx = (float)x + unidad(), fz = (float)z + unidad();

            // EL PIE DE UNA CASCADA: a esta celda le cae agua de una vecina mas alta.
            const bool cascada = w.esAgua(x + 1, y + 1, z) || w.esAgua(x - 1, y + 1, z) ||
                                 w.esAgua(x, y + 1, z + 1) || w.esAgua(x, y + 1, z - 1);
            float vx = 0.0f, vz = 0.0f;
            const bool corre = w.corriente(x, y, z, vx, vz);
            if (cascada) {
                salpicar(fx, ys, fz, 3, 1.0f);
                copo(fx, ys, fz, vx, vz);
                continue;
            }
            // ⭐ EL OLEAJE SACA ESPUMA. PEDIDO: "[que las olas] saquen espuma".
            // Donde el agua tiene oleaje (el mar), la espuma nace en lo alto de
            // la ola y va con ella; y donde la ola llega a la orilla, rompe: mas
            // espuma y gotas. (Un mundo sin oleaje -- el de las pruebas viejas --
            // no tiene el metodo y sigue como estaba.)
            float ola = 0.0f;
            if constexpr (requires { w.oleaje(x, y, z); }) ola = w.oleaje(x, y, z);
            const bool abierta = w.esAgua(x + 1, y, z) && w.esAgua(x - 1, y, z) && w.esAgua(x, y, z + 1) && w.esAgua(x, y, z - 1);
            if (!corre && ola > 0.04f) {
                const float cresta = Oleaje::espumaDeCresta(fx, fz, reloj, 1.0f);       // 0..1, lo alta que va la ola aqui
                if (!abierta) {
                    // La orilla: la ola rompe contra ella.
                    if (cresta > 0.15f && unidad() < 0.75f) {
                        deriva(fx, fz, vx, vz);
                        copo(fx, ys, fz, vx * 0.4f, vz * 0.4f, ola);
                        if (cresta > 0.55f) salpicar(fx, ys, fz, 2, 0.5f + 0.5f * ola);
                    }
                    continue;
                }
                if (cresta > 0.0f && unidad() < 0.9f * cresta * ola) {
                    // Va con la ola (que viaja hacia +X) ademas de con la deriva.
                    deriva(fx, fz, vx, vz);
                    copo(fx, ys, fz, vx + 0.55f * ola, vz, ola);
                    if (cresta > 0.9f && ola > 0.7f && unidad() < 0.25f) salpicar(fx, ys, fz, 1, 0.45f);
                    continue;
                }
            }
            if (!corre) {
                // Agua quieta. Solo la ABIERTA deriva (un charco no): tiene que
                // haber agua a los cuatro lados.
                if (!abierta)
                    continue;
                deriva(fx, fz, vx, vz);
                if (unidad() < 0.10f) copo(fx, ys, fz, vx, vz);     // poca: el agua quieta casi no hace espuma
                continue;
            }
            // Agua que corre: mas espuma cuanto mas deprisa.
            const float v = std::sqrt(vx * vx + vz * vz);
            float prob = 0.10f + 0.45f * v;
            if (prob > 0.9f) prob = 0.9f;
            if (unidad() < prob) copo(fx, ys, fz, vx, vz);
        }
    }

    // Un paso: los copos van con su agua, las gotas caen.
    template <class Mundo>
    void paso(Mundo& w, float dt) {
        if (dt > 0.1f) dt = 0.1f;
        size_t vivo = 0;
        for (size_t i = 0; i < motas.size(); ++i) {
            Mota m = motas[i];
            m.vida -= dt;
            if (m.vida <= 0.0f) continue;
            if (m.gota) {
                m.vy -= 9.8f * dt;
                m.x += m.vx * dt; m.y += m.vy * dt; m.z += m.vz * dt;
                const int cx = (int)std::floor(m.x), cy = (int)std::floor(m.y), cz = (int)std::floor(m.z);
                // Al volver al agua, o dar en algo, se acaba.
                if (m.vy < 0.0f && (w.esSolido(cx, cy, cz) || (w.esAgua(cx, cy, cz) && m.y < (float)cy + w.altura(cx, cy, cz))))
                    continue;
            } else {
                const float nx = m.x + m.vx * dt, nz = m.z + m.vz * dt;
                const int cx = (int)std::floor(nx), cz = (int)std::floor(nz);
                const int cy = (int)std::floor(m.y - 0.06f);
                if (cx != (int)std::floor(m.x) || cz != (int)std::floor(m.z)) {
                    // Cambia de celda: ¿sigue habiendo superficie ahi?
                    if (w.esSolido(cx, cy, cz) || w.esSolido(cx, cy + 1, cz)) {
                        // La orilla o una piedra: rompe en gotas.
                        const float v = std::sqrt(m.vx * m.vx + m.vz * m.vz);
                        if (v > 0.5f) salpicar(m.x, m.y, m.z, 2, v > 1.6f ? 1.0f : v / 1.6f);
                        continue;
                    }
                    if (!w.esAgua(cx, cy, cz)) continue;            // se acabo el agua (un salto): se deshace
                    if (w.esAgua(cx, cy + 1, cz)) continue;         // se mete bajo mas agua
                    // Coge la velocidad del agua nueva, y su altura.
                    float vx = 0.0f, vz = 0.0f;
                    if (w.corriente(cx, cy, cz, vx, vz)) { m.vx = vx; m.vz = vz; }
                    m.y = (float)cy + w.altura(cx, cy, cz) + 0.03f;
                }
                m.x = nx; m.z = nz;
            }
            motas[vivo++] = m;
        }
        // (Las gotas que salpicar() anade al final pasan por el mismo bucle.)
        motas.resize(vivo);
    }

    // Lo opaca que se ve una mota ahora: entra y sale poco a poco.
    static float opacidad(const Mota& m) {
        const float f = m.vida / m.vidaMax;                 // 1 recien nacida, 0 al morir
        if (m.gota) return f < 0.3f ? f / 0.3f : 1.0f;
        const float s = std::sin(3.14159265f * f);
        return 0.85f * s;
    }
};

} // namespace Espuma
