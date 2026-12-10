#pragma once
// ============================================================================
// ⭐⭐ MUSGO Y ENREDADERAS EN 3D: EN TRONCOS, PIEDRAS Y CUEVAS AL AIRE
// ============================================================================
// PEDIDO (2026-12-06): "que pueda crecer por las paredes con nuevos modelos:
// enredaderas, musgo. que estos crezcan en arboles, piedras, y cuevas
// expuestas".
//
// No son bloques: son ADORNO del mallador, como la mata del pasto (MataPasto.h)
// y con su misma textura de hojas (#hoja_pasto) y su misma capa. Eso les da
// gratis el viento y el empuje del shader del terreno: se mecen, y el cuerpo
// del jugador (hueso a hueso) y los animales las apartan al pasar.
//
// Se decide todo con un hash de la posicion: sin estado, sin guardar nada, y
// el mismo bloque lleva siempre el mismo musgo. Solo en las caras de lado
// (N, S, E, O) que dan al aire.
//
//   MUSGO        manchas de 2 a 4 "almohadillas" pegadas a la cara (capas
//                planas solapadas, verde oscuro) erizadas de fibras cortas
//                que salen 1-5 cm. En troncos, mas abajo que arriba (la
//                humedad del suelo); en piedra, en cualquier sitio.
//   ENREDADERA   de 1 a 3 tallos que BAJAN por la pared con hojas alternas. Se
//                decide por COLUMNA (sin la altura), asi que el mismo tallo
//                sigue de un bloque al de abajo: una enredadera continua por
//                toda la pared, hasta donde la pared acaba.
//
// Puro (sin OpenGL ni el motor): lo prueban tests/test_musgo_enredadera.cpp.
// ============================================================================

#include <cmath>
#include <cstdint>

namespace Musgo {

// El vertice es el de la mata (MataPasto::VtxH): x y z, u v, luz, seco. Aqui
// se repite para no depender de ese header en las pruebas.
struct VtxM { float x, y, z, u, v, luz, seco; };

inline uint32_t hash(int x, int y, int z, uint32_t sal) {
    uint32_t h = (uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u ^ (uint32_t)z * 83492791u ^ (sal * 2654435761u);
    h ^= h >> 15; h *= 2246822519u; h ^= h >> 13; h *= 3266489917u; h ^= h >> 16;
    return h;
}
struct Azar {
    uint32_t s;
    explicit Azar(uint32_t semilla) : s(semilla | 1u) {}
    uint32_t u() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float f() { return (float)(u() & 0xFFFFFF) / 16777216.0f; }
    float r(float a, float b) { return a + (b - a) * f(); }
};

// Que lleva una cara. `tronco`: la madera de un arbol; si no, piedra.
// Probabilidades por cara al aire (MEDIDO a ojo en un bosque y un risco: con
// mas, el mundo se ve "enmohecido"; con menos, no se encuentra):
//   tronco: musgo 30 %, enredadera 10 % (por columna)
//   piedra: musgo 16 %, enredadera  6 % (por columna)
struct Cubierta { bool musgo = false, enredadera = false; };
inline Cubierta queLleva(int wx, int wy, int wz, int cara, bool tronco) {
    Cubierta c;
    const uint32_t hm = hash(wx, wy, wz, 0x4D55u + (uint32_t)cara) % 100u;
    const uint32_t he = hash(wx, 0, wz, 0x454Eu + (uint32_t)cara) % 100u;   // por columna
    c.musgo = hm < (tronco ? 30u : 16u);
    c.enredadera = he < (tronco ? 10u : 6u);
    return c;
}

// Ejes de una cara de lado: n (normal, hacia el aire) y t (a lo largo, en
// horizontal). cara: 1 -X, 2 +X, 3 -Z, 4 +Z.
inline void ejes(int cara, float& nx, float& nz, float& tx, float& tz, float& ox, float& oz) {
    switch (cara) {
        case 1:  nx = -1; nz = 0; tx = 0; tz = 1; ox = 0; oz = 0; break;
        case 2:  nx = +1; nz = 0; tx = 0; tz = 1; ox = 1; oz = 0; break;
        case 3:  nx = 0; nz = -1; tx = 1; tz = 0; ox = 0; oz = 0; break;
        default: nx = 0; nz = +1; tx = 1; tz = 0; ox = 0; oz = 1; break;
    }
}

// Emite el musgo y la enredadera de UNA cara. `emitir(const VtxM (&q)[4],
// int que)` recibe cada quad; que = 0 musgo, 1 enredadera (el color lo pone
// quien llama). Devuelve cuantos quads emitio.
template <class F>
inline int construir(int wx, int wy, int wz, int cara, bool tronco, F&& emitir) {
    const Cubierta c = queLleva(wx, wy, wz, cara, tronco);
    if (!c.musgo && !c.enredadera) return 0;
    float nx, nz, tx, tz, ox, oz;
    ejes(cara, nx, nz, tx, tz, ox, oz);
    const float bx = (float)wx + ox, by = (float)wy, bz = (float)wz + oz;   // esquina de la cara
    // Un punto de la cara: (s a lo largo, y hacia arriba, d hacia fuera).
    auto P = [&](float s, float y, float d, float& X, float& Y, float& Z) {
        X = bx + tx * s + nx * d; Y = by + y; Z = bz + tz * s + nz * d;
    };
    int quads = 0;

    if (c.musgo) {
        Azar a(hash(wx, wy, wz, 0x6D75u + (uint32_t)cara));
        const int manchas = 2 + (int)(a.u() % 3u);
        for (int m = 0; m < manchas; ++m) {
            const float cs = a.r(0.15f, 0.85f);
            // En el tronco, mas abajo; en la piedra, donde sea.
            const float cy = tronco ? a.r(0.05f, 0.55f) : a.r(0.10f, 0.90f);
            const float radio = a.r(0.10f, 0.22f);
            // Las almohadillas: capas planas solapadas, cada una un pelo mas
            // fuera que la anterior (no parpadean entre si ni con la cara).
            const int capas = 4 + (int)(a.u() % 3u);
            for (int k = 0; k < capas; ++k) {
                const float s0 = cs + a.r(-radio, radio) * 0.6f, y0 = cy + a.r(-radio, radio) * 0.6f;
                const float hs = a.r(0.04f, 0.09f), hy = a.r(0.035f, 0.08f);
                const float d = 0.006f + 0.002f * (float)k;
                const float luz = a.r(0.72f, 0.95f);
                VtxM q[4];
                const float S[4] = { s0 - hs, s0 + hs, s0 + hs, s0 - hs };
                const float Y[4] = { y0 - hy, y0 - hy, y0 + hy, y0 + hy };
                const float U[4] = { 0.50f, 1.00f, 1.00f, 0.50f };
                for (int i = 0; i < 4; ++i) {
                    float X, YY, Z;
                    P(S[i] < 0.0f ? 0.0f : (S[i] > 1.0f ? 1.0f : S[i]),
                      Y[i] < 0.0f ? 0.0f : (Y[i] > 1.0f ? 1.0f : Y[i]), d, X, YY, Z);
                    q[i] = { X, YY, Z, U[i], 0.0f, luz, 0.0f };     // v = 0: no se mece
                }
                emitir(q, 0); ++quads;
            }
            // Las fibras: cortas, saliendo de la cara y algo hacia arriba.
            const int fibras = 8 + (int)(a.u() % 10u);
            for (int k = 0; k < fibras; ++k) {
                const float s0 = cs + a.r(-radio, radio) * 0.7f, y0 = cy + a.r(-radio, radio) * 0.7f;
                if (s0 < 0.02f || s0 > 0.98f || y0 < 0.02f || y0 > 0.98f) continue;
                const float largo = a.r(0.012f, 0.05f), ancho = a.r(0.006f, 0.012f);
                const float luz = a.r(0.80f, 1.05f);
                float X0, Y0, Z0, X1, Y1, Z1, X2, Y2, Z2, X3, Y3, Z3;
                P(s0 - ancho, y0, 0.008f, X0, Y0, Z0);
                P(s0 + ancho, y0, 0.008f, X1, Y1, Z1);
                P(s0 + ancho * 0.2f, y0 + largo * 0.5f, 0.008f + largo, X2, Y2, Z2);
                P(s0 - ancho * 0.2f, y0 + largo * 0.5f, 0.008f + largo, X3, Y3, Z3);
                const VtxM q[4] = { { X0, Y0, Z0, 0.0f, 0.0f, luz * 0.8f, 0.0f },
                                    { X1, Y1, Z1, 0.5f, 0.0f, luz * 0.8f, 0.0f },
                                    { X2, Y2, Z2, 0.5f, 0.5f, luz, 0.0f },
                                    { X3, Y3, Z3, 0.0f, 0.5f, luz, 0.0f } };
                emitir(q, 0); ++quads;
            }
        }
    }

    if (c.enredadera) {
        // Por COLUMNA: los tallos estan en el mismo sitio en todos los bloques
        // de la pared, y su ondulacion depende de la altura del MUNDO, asi que
        // empalman de un bloque al siguiente.
        Azar a(hash(wx, 0, wz, 0x7461u + (uint32_t)cara));
        const int tallos = 1 + (int)(a.u() % 3u);
        for (int t = 0; t < tallos; ++t) {
            const float s0 = a.r(0.12f, 0.88f);
            const float onda = a.r(0.03f, 0.08f), fase = a.r(0.0f, 6.28f), ancho = a.r(0.010f, 0.016f);
            const float tono = a.r(0.85f, 1.05f);
            auto sEn = [&](float yMundo) { return s0 + onda * std::sin(yMundo * 3.1f + fase); };
            // El tallo: 4 tramos por bloque. v = 0.45: se mece y se aparta, sin
            // que el pie del shader lo hunda tanto como a una brizna.
            for (int k = 0; k < 4; ++k) {
                const float y0 = 0.25f * (float)k, y1 = 0.25f * (float)(k + 1);
                const float sa = sEn(by + y0), sb = sEn(by + y1);
                float X0, Y0, Z0, X1, Y1, Z1, X2, Y2, Z2, X3, Y3, Z3;
                P(sa - ancho, y0, 0.018f, X0, Y0, Z0);
                P(sa + ancho, y0, 0.018f, X1, Y1, Z1);
                P(sb + ancho, y1, 0.018f, X2, Y2, Z2);
                P(sb - ancho, y1, 0.018f, X3, Y3, Z3);
                const VtxM q[4] = { { X0, Y0, Z0, 0.20f, 0.45f, 0.62f * tono, 0.0f },
                                    { X1, Y1, Z1, 0.30f, 0.45f, 0.62f * tono, 0.0f },
                                    { X2, Y2, Z2, 0.30f, 0.45f, 0.62f * tono, 0.0f },
                                    { X3, Y3, Z3, 0.20f, 0.45f, 0.62f * tono, 0.0f } };
                emitir(q, 1); ++quads;
            }
            // Las hojas: alternas cada ~12 cm, saliendo de la pared y de lado.
            Azar h(hash(wx, wy, wz, 0x686Fu + (uint32_t)(cara * 8 + t)));
            for (int k = 0; k < 8; ++k) {
                const float y = 0.06f + 0.125f * (float)k + h.r(-0.02f, 0.02f);
                const float s = sEn(by + y);
                const float lado = (k & 1) ? 1.0f : -1.0f;
                const float largo = h.r(0.05f, 0.09f), ancho2 = h.r(0.022f, 0.035f);
                const float luz = h.r(0.85f, 1.10f) * tono;
                const float sTip = s + lado * largo * 0.8f, yTip = y - largo * 0.25f, dTip = 0.03f + largo * 0.5f;
                float X0, Y0, Z0, X1, Y1, Z1, X2, Y2, Z2, X3, Y3, Z3;
                P(s, y - ancho2, 0.02f, X0, Y0, Z0);
                P(s, y + ancho2, 0.02f, X1, Y1, Z1);
                P(sTip, yTip + ancho2 * 0.3f, dTip, X2, Y2, Z2);
                P(sTip, yTip - ancho2 * 0.3f, dTip, X3, Y3, Z3);
                const VtxM q[4] = { { X0, Y0, Z0, 0.50f, 0.55f, luz * 0.85f, 0.0f },
                                    { X1, Y1, Z1, 0.50f, 0.55f, luz * 0.85f, 0.0f },
                                    { X2, Y2, Z2, 1.00f, 0.55f, luz, 0.0f },
                                    { X3, Y3, Z3, 1.00f, 0.55f, luz, 0.0f } };
                emitir(q, 1); ++quads;
            }
        }
    }
    return quads;
}

} // namespace Musgo
