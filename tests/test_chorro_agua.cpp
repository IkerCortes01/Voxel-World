// Tests del chorro de agua como pared (src/render/ChorroAgua.h) y de los
// islotes a ras del mar (TerrainGenerator::HundirRasDelMar).
#include "doctest/doctest.h"
#include "../src/render/ChorroAgua.h"
#include <map>
#include <tuple>

namespace {
// Celda de prueba: 0 aire, 1 roca, 10+n agua que corre de nivel n, 20 agua que cae.
struct Mundo {
    std::map<std::tuple<int,int,int>, int> c;
    int get(int x, int y, int z) const { auto it = c.find({x, y, z}); return it == c.end() ? 0 : it->second; }
};
ChorroAgua::Forma formaEn(const Mundo& m, int x, int y, int z) {
    return ChorroAgua::forma(
        [&](int dx, int dy, int dz) { return m.get(x + dx, y + dy, z + dz); },
        [](int b) { return b >= 10; },
        [](int b) { return b == 20; },
        [](int b) { return b == 20 ? 8 : (b >= 10 ? b - 10 : 0); },
        [](int b) { return b == 1; });
}
}

TEST_CASE("Chorro: la cascada se pega al lado de donde viene el agua, con el grosor de su caudal") {
    // Un rio de nivel 5 corre hacia +X y cae por el borde en x=1.
    Mundo m;
    for (int y = 0; y < 10; ++y) m.c[{0, y, 0}] = 1;     // el acantilado
    m.c[{0, 10, 0}] = 1;
    m.c[{-1, 11, 0}] = 16;                               // la corriente que alimenta (6)
    m.c[{0, 11, 0}] = 15;                                // el borde, nivel 5, sobre el vacio
    for (int y = 3; y <= 10; ++y) m.c[{1, y, 0}] = 20;   // cae
    m.c[{1, 11, 0}] = 15;                                // el borde del chorro
    const ChorroAgua::Forma f = formaEn(m, 1, 5, 0);
    CHECK(f.atras == ChorroAgua::X_MENOS);
    CHECK(f.nivel == 5);
    const ChorroAgua::Recorte r = ChorroAgua::recorte(f);
    CHECK(r.xa == doctest::Approx(0.0f));
    CHECK(r.xb == doctest::Approx(1.0f - 5.0f / 8.0f));
    CHECK(r.za == doctest::Approx(0.0f));
    CHECK(r.zb == doctest::Approx(0.0f));
}

TEST_CASE("Chorro: sin agua atras se pega a la pared; sin nada, columna centrada; nivel 1..8") {
    Mundo m;
    m.c[{0, 5, 0}] = 20;
    m.c[{0, 5, 1}] = 1;                                  // pared en +Z
    ChorroAgua::Forma f = formaEn(m, 0, 5, 0);
    CHECK(f.atras == ChorroAgua::Z_MAS);
    CHECK(f.nivel >= 1);
    CHECK(f.nivel <= 8);
    Mundo libre;
    libre.c[{0, 5, 0}] = 20;
    f = formaEn(libre, 0, 5, 0);
    CHECK(f.atras == ChorroAgua::NINGUNO);
    const ChorroAgua::Recorte r = ChorroAgua::recorte(f);
    CHECK(r.xa == doctest::Approx(r.xb));
    CHECK(r.za == doctest::Approx(r.zb));
    for (int n = 1; n <= 8; ++n) {
        ChorroAgua::Forma g; g.nivel = n; g.atras = ChorroAgua::X_MAS;
        const ChorroAgua::Recorte q = ChorroAgua::recorte(g);
        CHECK(1.0f - q.xa == doctest::Approx(n / 8.0f));   // grosor = nivel/8
    }
}

#include "terrain/TerrainGenerator.h"

TEST_CASE("Islotes: la tierra a menos de 2 bloques sobre el mar se hunde; la de 2 o mas no se toca") {
    using TerrainGen::TerrainGenerator;
    const float mar = (float)TerrainGen::TerrainGenerator::SEA_LEVEL;
    for (float h = mar - 6.0f; h < mar + 2.0f; h += 0.05f) {
        const float r = TerrainGenerator::HundirRasDelMar(h);
        CHECK(r < mar);            // bajo el agua: el relleno de mar la cubre
        CHECK(r <= h);             // nunca sube una columna
    }
    for (float h = mar + 2.0f; h < mar + 40.0f; h += 0.5f)
        CHECK(TerrainGenerator::HundirRasDelMar(h) == h);
    // Continua por debajo: sin escalones en el fondo.
    for (float h = mar - 6.0f; h < mar + 1.9f; h += 0.01f)
        CHECK(TerrainGenerator::HundirRasDelMar(h + 0.01f) - TerrainGenerator::HundirRasDelMar(h) < 0.02f);
}

TEST_CASE("Islotes: en el mundo generado no queda tierra seca a ras del mar (fuera de rios y lagos)") {
    TerrainGen::TerrainGenerator terreno(12345);
    const float mar = (float)TerrainGen::TerrainGenerator::SEA_LEVEL;
    int malas = 0, costa = 0;
    for (int x = -2400; x < 2400; x += 16)
        for (int z = -2400; z < 2400; z += 16) {
            const TerrainGen::ColumnData c = terreno.GetColumnData((float)x, (float)z);
            if (c.isRiverBed) continue;
            if (c.surfaceHeightF >= mar - 3.0f && c.surfaceHeightF < mar + 6.0f) ++costa;
            if (c.surfaceHeightF >= mar && c.surfaceHeightF < mar + 2.0f) ++malas;
        }
    MESSAGE("columnas de costa muestreadas: " << costa);
    CHECK(malas == 0);
}

TEST_CASE("Chorro: los paquetes que caen separados por aire toman el caudal del borde, no el suyo") {
    // Borde de nivel 6 en y=12 sobre el vacio; paquetes sueltos (20) en y=9 y y=5, aire entre ellos.
    Mundo m;
    for (int y = 0; y <= 11; ++y) m.c[{-1, y, 0}] = 1;   // la pared
    m.c[{-1, 12, 0}] = 17;                               // la corriente que alimenta (7)
    m.c[{0, 12, 0}] = 16;                                // el borde, nivel 6
    m.c[{0, 9, 0}] = 20;
    m.c[{0, 5, 0}] = 20;
    const ChorroAgua::Forma f = formaEn(m, 0, 5, 0);
    CHECK(f.nivel == 6);                     // cruzo los huecos hasta el borde
    CHECK(f.atras == ChorroAgua::X_MENOS);   // y se pega a donde viene el agua
    // Con un techo macizo encima, la subida se para alli.
    Mundo t = m;
    t.c[{0, 7, 0}] = 1;
    CHECK(formaEn(t, 0, 5, 0).nivel == 8);   // solo ve su propio paquete (lleno)
}

// ⭐ EL PIE DEL CHORRO TOCA EL ESTANQUE (2026-12-17, ver ChorroAgua::puenteAbajo).
TEST_CASE("Chorro: el paquete que cae se estira tapando el aire y baja hasta la superficie del estanque") {
    // La columna bajo el paquete: `aire` celdas de aire y luego `debajo`.
    auto baja = [](int aire, float debajo, bool& pie) {
        return ChorroAgua::puenteAbajo([&](int dy) { return -dy <= aire; },
                                       [&](int dy) { return -dy > aire ? debajo : -1.0f; }, &pie);
    };
    bool pie = true;
    CHECK(baja(0, 0.5f, pie) == 0.0f);        // sin hueco: no se estira (el agua de debajo ya sube a tocarlo)
    CHECK_FALSE(pie);
    CHECK(baja(1, -1.0f, pie) == 1.0f);       // un hueco sobre piedra (o agua que cae): solo el hueco
    CHECK_FALSE(pie);
    CHECK(baja(2, 0.375f, pie) == doctest::Approx(2.625f));   // sobre un estanque a 3/8: hasta su superficie
    CHECK(pie);
    CHECK(baja(3, 1.0f, pie) == 3.0f);        // sobre agua llena: hasta lo alto de su casilla
    CHECK(pie);
    CHECK(baja(40, 0.5f, pie) == (float)ChorroAgua::HUECO_MAX);   // un hueco enorme: como mucho HUECO_MAX
    CHECK_FALSE(pie);
}
