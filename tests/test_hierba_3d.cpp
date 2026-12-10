#include <doctest/doctest.h>
#include "render/MataPasto.h"
#include <cmath>

// ============================================================================
// ⭐ LA HIERBA 3D (render/MataPasto.h, construir)
// ============================================================================
// PEDIDO: "que sea realmente 3D, no 2.5D o 2D [...] y este por todo el bloque
// de pasto [...] siempre arriba del bloque de pasto".

namespace {
struct Censo {
    int quads = 0, tarjetas = 0;
    float yMin = 1e9f, yMax = -1e9f;
    float xMin = 1e9f, xMax = -1e9f, zMin = 1e9f, zMax = -1e9f;
    int basesEnSuelo = 0;           // vertices con v == 0 (base de brizna)
    bool baseFueraDelSuelo = false;
};
Censo contar(int nivel, float wx, float yBase, float wz) {
    Censo c;
    MataPasto::construir(nivel, wx, yBase, wz, [&](const MataPasto::VtxH (&q)[4], bool tarjeta) {
        ++c.quads; if (tarjeta) ++c.tarjetas;
        for (const auto& v : q) {
            c.yMin = std::fmin(c.yMin, v.y); c.yMax = std::fmax(c.yMax, v.y);
            c.xMin = std::fmin(c.xMin, v.x); c.xMax = std::fmax(c.xMax, v.x);
            c.zMin = std::fmin(c.zMin, v.z); c.zMax = std::fmax(c.zMax, v.z);
            if (v.v == 0.0f) {
                ++c.basesEnSuelo;
                if (std::fabs(v.y - yBase) > 1e-4f) c.baseFueraDelSuelo = true;
            }
        }
    });
    return c;
}
}

TEST_CASE("Hierba 3D: cerca son briznas de verdad, con volumen, no planos") {
    for (int i = 0; i < 50; ++i) {
        const Censo c = contar(3, 100.0f + i * 3, 64.0f, -40.0f + i);
        CHECK(c.tarjetas == 0);                 // nada de planos con foto
        CHECK(c.quads >= 24);                   // 6-10 briznas en V (+ helecho)
        CHECK(c.yMax > 64.25f);                 // tiene altura
    }
}

TEST_CASE("Hierba 3D: siempre nace en la cara de arriba del bloque, sea cual sea su altura") {
    for (float yBase : { 65.0f - 0.015f, 64.0f + 3.0f / 8.0f - 0.015f, 12.0f + 7.0f / 8.0f }) {
        const Censo c = contar(3, 7.0f, yBase, 9.0f);
        CHECK_FALSE(c.baseFueraDelSuelo);
        CHECK(c.basesEnSuelo > 0);
        // Las pinnas del helecho bajan un poco desde el raquis, pero nunca por
        // debajo del suelo mas de lo que se hunde la base.
        CHECK(c.yMin >= yBase - 0.08f);
    }
}

TEST_CASE("Hierba 3D: cubre todo el bloque, no un mechon en el centro") {
    int cubiertos = 0;
    for (int i = 0; i < 40; ++i) {
        const Censo c = contar(3, (float)i, 70.0f, (float)(i * 7));
        if (c.xMin < (float)i + 0.3f && c.xMax > (float)i + 0.7f &&
            c.zMin < (float)(i * 7) + 0.3f && c.zMax > (float)(i * 7) + 0.7f) ++cubiertos;
    }
    CHECK(cubiertos == 40);
}

TEST_CASE("Hierba 3D: el detalle baja con la distancia y lejos no cuesta nada") {
    const Censo c3 = contar(3, 5, 64, 5), c2 = contar(2, 5, 64, 5), c1 = contar(1, 5, 64, 5), c0 = contar(0, 5, 64, 5);
    CHECK(c3.quads > c2.quads);
    CHECK(c2.quads > c1.quads);
    CHECK(c1.tarjetas == c1.quads);
    CHECK(c0.quads == 0);
    CHECK(MataPasto::nivelPorDistancia(10) == 3);
    CHECK(MataPasto::nivelPorDistancia(40) == 2);
    CHECK(MataPasto::nivelPorDistancia(80) == 1);
    CHECK(MataPasto::nivelPorDistancia(200) == 0);
    // Histeresis: subir pide acercarse mas de lo que bajar pide alejarse.
    CHECK(MataPasto::nivelPorDistancia(26, -4) == 2);
    CHECK(MataPasto::nivelPorDistancia(30, +8) == 3);
}

TEST_CASE("Hierba 3D: la misma columna da siempre la misma mata") {
    const Censo a = contar(3, 12, 64, 34), b = contar(3, 12, 64, 34);
    CHECK(a.quads == b.quads);
    CHECK(a.yMax == b.yMax);
}

TEST_CASE("Hierba 3D: la llevan todos los pastos (entero, mojado y laderas)") {
    CHECK(MataPasto::llevaMata(1, 1, 171, 72));
    CHECK(MataPasto::llevaMata(171, 1, 171, 72));
    for (int t = 72; t < 79; ++t) CHECK(MataPasto::llevaMata(t, 1, 171, 72));
    CHECK_FALSE(MataPasto::llevaMata(79, 1, 171, 72));
    CHECK_FALSE(MataPasto::llevaMata(2, 1, 171, 72));
}
