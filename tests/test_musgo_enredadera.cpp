#include <doctest/doctest.h>
#include "render/MusgoEnredadera.h"
#include <vector>

// ============================================================================
// ⭐ MUSGO Y ENREDADERAS (src/render/MusgoEnredadera.h)
// ============================================================================
// PEDIDO: "que pueda crecer por las paredes con nuevos modelos: enredaderas,
// musgo. que estos crezcan en arboles, piedras, y cuevas expuestas".

namespace {
struct Quad { Musgo::VtxM v[4]; int que; };
std::vector<Quad> generar(int x, int y, int z, int cara, bool tronco) {
    std::vector<Quad> q;
    Musgo::construir(x, y, z, cara, tronco, [&](const Musgo::VtxM (&v)[4], int que) {
        Quad k; for (int i = 0; i < 4; ++i) k.v[i] = v[i]; k.que = que; q.push_back(k);
    });
    return q;
}
}

TEST_CASE("Musgo: se ve a menudo pero no en todas partes, mas en troncos que en piedra") {
    int musgoT = 0, musgoP = 0, enrT = 0, enrP = 0, n = 0;
    for (int x = -60; x < 60; ++x)
        for (int y = 40; y < 50; ++y)
            for (int cara = 1; cara <= 4; ++cara) {
                ++n;
                const Musgo::Cubierta t = Musgo::queLleva(x, y, x * 3, cara, true);
                const Musgo::Cubierta p = Musgo::queLleva(x, y, x * 3, cara, false);
                musgoT += t.musgo; musgoP += p.musgo; enrT += t.enredadera; enrP += p.enredadera;
            }
    CHECK(musgoT > n / 5);  CHECK(musgoT < n * 2 / 5);   // ~30 %
    CHECK(musgoP > n / 10); CHECK(musgoP < n / 4);       // ~16 %
    CHECK(enrT > enrP);
    CHECK(musgoT > musgoP);
}

TEST_CASE("Musgo: todo pegado a SU cara y por fuera del bloque") {
    for (int cara = 1; cara <= 4; ++cara)
        for (int i = 0; i < 300; ++i) {
            const int x = i * 7, y = 60 + (i % 5), z = -i * 3;
            for (const Quad& q : generar(x, y, z, cara, i % 2 == 0))
                for (const Musgo::VtxM& v : q.v) {
                    // Fuera de la cara (hacia el aire) y a menos de 15 cm de ella.
                    float d = 0.0f;
                    switch (cara) {
                        case 1: d = (float)x - v.x; break;
                        case 2: d = v.x - (float)(x + 1); break;
                        case 3: d = (float)z - v.z; break;
                        default: d = v.z - (float)(z + 1); break;
                    }
                    REQUIRE(d > 0.0f);
                    REQUIRE(d < 0.15f);
                    // Y dentro del alto del bloque (con un margen para las hojas).
                    REQUIRE(v.y >= (float)y - 0.1f);
                    REQUIRE(v.y <= (float)y + 1.1f);
                }
        }
}

TEST_CASE("Enredadera: el tallo empalma con el del bloque de abajo") {
    // Se busca una columna con enredadera y se comparan los extremos del tallo.
    int probadas = 0;
    for (int x = 0; x < 400 && probadas < 20; ++x) {
        const int z = x * 5 + 1, cara = 1 + (x % 4);
        if (!Musgo::queLleva(x, 70, z, cara, true).enredadera) continue;
        ++probadas;
        auto arriba = generar(x, 71, z, cara, true), abajo = generar(x, 70, z, cara, true);
        // El primer tramo del tallo del bloque de arriba (y = 71) empieza donde
        // acaba el ultimo del de abajo (y = 71).
        std::vector<Quad> ta, tb;
        for (auto& q : arriba) if (q.que == 1) ta.push_back(q);
        for (auto& q : abajo)  if (q.que == 1) tb.push_back(q);
        REQUIRE(!ta.empty());
        REQUIRE(ta.size() == tb.size());
        // Tramo 0 del de arriba (v[0], v[1] a y=71) == tramo 3 del de abajo (v[3], v[2] a y=71).
        const Quad& qa = ta[0];
        const Quad& qb = tb[3];
        CHECK(qa.v[0].y == doctest::Approx(qb.v[3].y));
        CHECK(qa.v[0].x == doctest::Approx(qb.v[3].x).epsilon(0.001));
        CHECK(qa.v[0].z == doctest::Approx(qb.v[3].z).epsilon(0.001));
    }
    CHECK(probadas > 5);
}

TEST_CASE("Musgo: el mismo bloque, siempre el mismo musgo") {
    const auto a = generar(12, 64, -7, 3, false), b = generar(12, 64, -7, 3, false);
    REQUIRE(a.size() == b.size());
    for (size_t i = 0; i < a.size(); ++i) CHECK(a[i].v[2].x == b[i].v[2].x);
}
