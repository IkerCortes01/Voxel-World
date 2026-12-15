#include <doctest/doctest.h>
#include "render/MusgoGPU.h"
#include <algorithm>

// ============================================================================
// ⭐ MUSGO Y ENREDADERAS EN LA GPU (src/render/MusgoGPU.h)
// ============================================================================
// PEDIDO: "el musgo y enredadera sea de 9000 fibras y formas infinitamente
// aleatorias y realistas y que crezcan poco a poco".

TEST_CASE("MusgoGPU: 9000 fibras por cara, un triangulo cada una, dentro de la cara") {
    const auto v = MusgoGPU::construirParche();
    REQUIRE(v.size() == (size_t)MusgoGPU::FIBRAS * 3);
    CHECK(MusgoGPU::FIBRAS == 9000);
    for (size_t i = 0; i < v.size(); i += 3) {
        REQUIRE(v[i].h == 0.0f); REQUIRE(v[i + 1].h == 0.0f); REQUIRE(v[i + 2].h == 1.0f);
        REQUIRE(v[i].lado == -1.0f); REQUIRE(v[i + 1].lado == 1.0f);
        REQUIRE(v[i].s >= 0.0f); REQUIRE(v[i].s <= 1.0f);
        REQUIRE(v[i].y >= 0.0f); REQUIRE(v[i].y <= 1.0f);
        REQUIRE(v[i].a == v[i + 2].a); REQUIRE(v[i].b == v[i + 2].b);
    }
}

TEST_CASE("MusgoGPU: cada anillo cubre la cara entera (el parche va barajado)") {
    const auto v = MusgoGPU::construirParche();
    for (int a = 0; a < MusgoGPU::NUM_ANILLOS; ++a) {
        const int n = MusgoGPU::ANILLOS[a].fibras;
        int celdas[3][3] = {};
        for (int f = 0; f < n; ++f)
            ++celdas[(std::min)(2, (int)(v[f * 3].s * 3))][(std::min)(2, (int)(v[f * 3].y * 3))];
        for (auto& fila : celdas) for (int c : fila) { CHECK(c > n / 18); CHECK(c < n / 5); }
    }
    for (int a = 1; a < MusgoGPU::NUM_ANILLOS; ++a) CHECK(MusgoGPU::ANILLOS[a].fibras < MusgoGPU::ANILLOS[a - 1].fibras);
    CHECK(MusgoGPU::ANILLOS[0].fibras == MusgoGPU::FIBRAS);
}

TEST_CASE("MusgoGPU: crece poco a poco y nunca hacia atras") {
    const float nace = 2.0f;
    CHECK(MusgoGPU::crecimientoMusgo(1.0f, nace) == 0.0f);
    float antes = 0.0f;
    for (float d = 2.0f; d < 8.0f; d += 0.25f) {
        const float c = MusgoGPU::crecimientoMusgo(d, nace);
        CHECK(c >= antes);
        antes = c;
    }
    CHECK(MusgoGPU::crecimientoMusgo(3.5f, nace) > 0.0f);
    CHECK(MusgoGPU::crecimientoMusgo(3.5f, nace) < 1.0f);
    CHECK(MusgoGPU::crecimientoMusgo(5.0f, nace) == 1.0f);
    CHECK(MusgoGPU::bloquesEnredadera(4.5f, nace) == doctest::Approx(2.5f));
}

TEST_CASE("MusgoGPU: la mitad ya crecido al empezar, el resto nace despues") {
    int antes = 0, n = 0;
    for (uint32_t s = 0; s < 4000; ++s) {
        const float d = MusgoGPU::diaDeNacer(MusgoGPU::mezclar(s));
        CHECK(d >= -6.0f); CHECK(d <= 6.0f);
        antes += d < 0.0f; ++n;
    }
    CHECK(antes > n * 2 / 5); CHECK(antes < n * 3 / 5);
}


// ⭐ PEDIDO: "y el musgo y enredaderas se propaguen" (MusgoGPU::propagado).
TEST_CASE("Musgo y enredadera: se propagan por la pared desde sus semillas, con retraso") {
    int conSemilla = 0, heredadas = 0, limpiasAntes = 0;
    for (int x = -40; x <= 40; ++x)
        for (int y = 60; y <= 80; ++y) {
            const int cara = 1 + ((x + y) & 3);
            const Musgo::Cubierta antes = Musgo::queLleva(x, y, x * 3, cara, true);
            const MusgoGPU::Propagado p = MusgoGPU::propagado(x, y, x * 3, cara, true);
            if (antes.musgo) {
                // Con semilla propia: exactamente como antes.
                ++conSemilla;
                CHECK(p.musgo);
                CHECK(p.distMusgo == 0);
                CHECK(p.naceMusgo == MusgoGPU::naceSemilla(x, y, x * 3, cara, 0));
            } else {
                ++limpiasAntes;
                if (p.musgo) {
                    ++heredadas;
                    CHECK(p.distMusgo >= 1);
                    CHECK(p.distMusgo <= MusgoGPU::ALCANCE_MUSGO);
                    // Nace despues de que su semilla cubrio lo suyo (3 dias).
                    CHECK(p.naceMusgo >= -6.0f + 3.0f);
                }
            }
            if (antes.enredadera) { CHECK(p.enredadera); CHECK(p.distEnredadera == 0); }
        }
    CHECK(conSemilla > 0);
    // Con los dias, la mayor parte de la pared limpia se acaba cubriendo.
    CHECK(heredadas * 2 > limpiasAntes);
    // Mas lejos, mas tarde: en una fila de la pared, la cara a 3 de su semilla
    // nace despues que la de 1.
    int ordenadas = 0, pares = 0;
    for (int x = -200; x <= 200; ++x) {
        const MusgoGPU::Propagado a = MusgoGPU::propagado(x, 70, 0, 4, false);
        if (!a.musgo || a.distMusgo != 1) continue;
        for (int dx = -3; dx <= 3; ++dx) {
            const MusgoGPU::Propagado b = MusgoGPU::propagado(x + dx, 70, 0, 4, false);
            if (!b.musgo || b.distMusgo != 3) continue;
            ++pares;
            if (b.naceMusgo > a.naceMusgo - 2.5f) ++ordenadas;
        }
    }
    CHECK(pares > 0);
    CHECK(ordenadas * 10 >= pares * 8);
}
