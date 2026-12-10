// ============================================================================
// PHWE — la capa de consulta y registro hidrografico (terrain/Hidrografia.h)
// ============================================================================
// Los escenarios del pedido que esta primera entrega cubre: 1 (oceano lleno
// desde su fondo), 5 (playa con profundidad progresiva), 12 (lago profundo),
// 13 (lago de montana por encima del mar), 26 (continuidad entre cientos de
// chunks), 27 (da igual el orden de carga), 29 (sin aire artificial: la
// profundidad es superficie menos fondo) y 30 (memoria que no crece).

#include <doctest/doctest.h>

#include <cmath>
#include <vector>

#include "terrain/Hidrografia.h"

using TerrainGen::TerrainGenerator;

TEST_CASE("PHWE: todo cuerpo de agua va de su fondo real a su superficie") {
    const TerrainGenerator g(12345);
    int oceano = 0, lago = 0, rio = 0, tierra = 0;
    for (int x = -6000; x <= 6000; x += 37)
        for (int z = -6000; z <= 6000; z += 41) {
            const PHWE::Consulta q = PHWE::consultar(g, (float)x, (float)z);
            const TerrainGen::ColumnData c = g.GetColumnData((float)x, (float)z);
            // El fondo es SIEMPRE lo alto del terreno: no hay un limite inferior aparte.
            CHECK(q.fondo == (float)c.surfaceHeight + 1.0f);
            CHECK(q.profundidad >= 0.0f);
            if (!q.hayAgua()) { ++tierra; CHECK(q.profundidad == 0.0f); continue; }
            CHECK(q.profundidad == doctest::Approx(q.superficie - q.fondo));
            CHECK(q.profundidad >= 1.0f);
            CHECK(q.id != 0);
            // Hay agua justo encima del fondo y justo debajo de la superficie, y no fuera.
            CHECK(PHWE::hayAguaEn(q, q.fondo));
            CHECK(PHWE::hayAguaEn(q, q.superficie - 0.01f));
            CHECK_FALSE(PHWE::hayAguaEn(q, q.superficie));
            CHECK_FALSE(PHWE::hayAguaEn(q, q.fondo - 0.01f));
            CHECK(PHWE::profundidadEn(q, q.fondo) == doctest::Approx(q.profundidad));
            if (q.tipo == PHWE::Tipo::OCEANO) {
                ++oceano;
                CHECK(q.id == PHWE::ID_OCEANO);
                CHECK(q.superficie == (float)TerrainGenerator::SEA_LEVEL + 1.0f);       // el mar, a la cota del mar
            } else if (q.tipo == PHWE::Tipo::LAGO) {
                ++lago;
                CHECK(q.superficie > (float)TerrainGenerator::SEA_LEVEL + 1.0f);        // cada lago, la suya, mas alta
            } else {
                ++rio;
                CHECK(std::sqrt(q.flujoX * q.flujoX + q.flujoZ * q.flujoZ) == doctest::Approx(1.0f).epsilon(0.01));
            }
        }
    MESSAGE("columnas: oceano ", oceano, ", lago ", lago, ", rio ", rio, ", tierra ", tierra);
    CHECK(oceano > 100);
    CHECK(rio > 100);
    CHECK(tierra > 100);
}

TEST_CASE("PHWE: el mar gana fondo poco a poco desde la playa") {
    const TerrainGenerator g(12345);
    // Se busca una costa andando en linea recta y se sigue mar adentro.
    int saltosBruscos = 0, pasos = 0;
    float masHondo = 0.0f;
    for (int z = -8000; z <= 8000; z += 400) {
        float antes = -1.0f;
        for (int x = -8000; x <= 8000; x += 4) {
            const PHWE::Consulta q = PHWE::consultar(g, (float)x, (float)z);
            if (q.tipo != PHWE::Tipo::OCEANO) { antes = -1.0f; continue; }
            if (q.profundidad > masHondo) masHondo = q.profundidad;
            if (antes >= 0.0f) { ++pasos; if (std::fabs(q.profundidad - antes) > 8.0f) ++saltosBruscos; }
            antes = q.profundidad;
        }
    }
    MESSAGE("pasos de mar: ", pasos, "; saltos de mas de 8 bloques en 4 de avance: ", saltosBruscos, "; lo mas hondo: ", masHondo);
    REQUIRE(pasos > 1000);
    CHECK(saltosBruscos * 200 < pasos);         // menos del 0,5%: el fondo no es un escalon
    CHECK(masHondo > 20.0f);                    // y hay mar hondo de verdad
}

TEST_CASE("PHWE: cada lago tiene su ficha, su nivel propio y es el mismo lago en toda su extension") {
    const TerrainGenerator g(12345);
    int vistos = 0;
    for (int gx = -8; gx <= 8 && vistos < 12; ++gx)
        for (int gz = -8; gz <= 8 && vistos < 12; ++gz) {
            const PHWE::WaterBodyDefinition d = PHWE::definirLago(g, gx, gz);
            if (d.type != PHWE::Tipo::LAGO) continue;
            ++vistos;
            const TerrainGenerator::Lake l = g.LakeOfCell(gx, gz);
            CHECK(d.id == PHWE::idDeLago(gx, gz));
            CHECK(d.referenceSurface == (double)l.nivel + 1.0);
            CHECK(d.referenceSurface > (double)TerrainGenerator::SEA_LEVEL + 1.0);      // por encima del mar
            CHECK(d.volume > 0.0);
            CHECK(d.surfaceArea > 1500.0);                                              // grandes
            CHECK(d.maxDepth >= 5.0);
            CHECK(d.meanDepth > 1.0);
            CHECK(d.meanDepth <= d.maxDepth);            // (igual si el fondo es plano: un rio lo cruza)
            CHECK(d.minBedElevation == doctest::Approx(d.referenceSurface - d.maxDepth));
            CHECK(d.volume == doctest::Approx(d.meanDepth * d.surfaceArea));
            // Recorrido a traves de muchos bordes de chunk: mismo id y misma superficie.
            for (int a = 0; a < 12; ++a) {
                const float ang = (float)a * 0.5235988f;
                for (float r = 0.0f; r < l.radio * 0.6f; r += 7.0f) {
                    const PHWE::Consulta q = PHWE::consultar(g, l.cx + std::cos(ang) * r, l.cz + std::sin(ang) * r);
                    if (q.tipo != PHWE::Tipo::LAGO) continue;
                    CHECK(q.id == d.id);
                    CHECK(q.superficie == (float)d.referenceSurface);
                }
            }
            // Y la ficha se llega a ella desde cualquier punto del lago.
            const PHWE::WaterBodyDefinition e = PHWE::definir(g, l.cx, l.cz);
            CHECK(e.id == d.id);
            CHECK(e.volume == d.volume);
        }
    CHECK(vistos >= 8);
    // Dos lagos distintos no comparten nivel por obligacion: los hay a cotas distintas.
    std::vector<double> niveles;
    for (int gx = -12; gx <= 12; ++gx)
        for (int gz = -12; gz <= 12; ++gz) {
            const TerrainGenerator::Lake l = g.LakeOfCell(gx, gz);
            if (l.hay) niveles.push_back((double)l.nivel);
        }
    REQUIRE(niveles.size() > 20);
    double lo = niveles[0], hi = niveles[0];
    for (double n : niveles) { if (n < lo) lo = n; if (n > hi) hi = n; }
    CHECK(hi - lo >= 5.0);
}

TEST_CASE("PHWE: da lo mismo el orden en que se pregunte, y no guarda nada por columna") {
    // Dos generadores de la misma semilla, recorridos al derecho y al reves.
    const TerrainGenerator a(777), b(777);
    std::vector<PHWE::Consulta> ida;
    for (int k = 0; k < 4000; ++k) ida.push_back(PHWE::consultar(a, (float)(k * 53 - 90000), (float)(k * 31 - 40000)));
    for (int k = 3999; k >= 0; --k) {
        const PHWE::Consulta q = PHWE::consultar(b, (float)(k * 53 - 90000), (float)(k * 31 - 40000));
        CHECK(q.tipo == ida[(size_t)k].tipo);
        CHECK(q.id == ida[(size_t)k].id);
        CHECK(q.superficie == ida[(size_t)k].superficie);
        CHECK(q.fondo == ida[(size_t)k].fondo);
    }
    // Otra semilla, otro mundo.
    const TerrainGenerator otro(778);
    int distintas = 0;
    for (int k = 0; k < 4000; ++k)
        if (PHWE::consultar(otro, (float)(k * 53 - 90000), (float)(k * 31 - 40000)).fondo != ida[(size_t)k].fondo) ++distintas;
    CHECK(distintas > 2000);
    // Volumen implicito: la consulta es un valor, no una referencia a una tabla.
    CHECK(sizeof(PHWE::Consulta) <= 48);
}

TEST_CASE("PHWE: zonas, presion y luz salen de la profundidad") {
    using namespace PHWE;
    CHECK(zonaDe(0.0f) == Zona::EPIPELAGICA);
    CHECK(zonaDe(7.9f) == Zona::EPIPELAGICA);
    CHECK(zonaDe(8.0f) == Zona::MESOPELAGICA);
    CHECK(zonaDe(25.0f) == Zona::BATIPELAGICA);
    CHECK(zonaDe(40.0f) == Zona::ABISOPELAGICA);
    CHECK(zonaDe(200.0f) == Zona::HADOPELAGICA);
    // La escala es configurable.
    Batimetria b;
    b.limite[0] = 2.0f;
    CHECK(zonaDe(3.0f, b) == Zona::MESOPELAGICA);
    // presion = superficie + densidad x gravedad x profundidad.
    CHECK(presionEn(0.0f, 1000.0f) == doctest::Approx(101325.0f));
    CHECK(presionEn(10.0f, 1000.0f) == doctest::Approx(101325.0f + 98100.0f));
    CHECK(presionEn(10.0f, densidadDe(salinidadDe(Tipo::OCEANO))) > presionEn(10.0f, densidadDe(salinidadDe(Tipo::LAGO))));
    CHECK(presionEn(-5.0f, 1000.0f) == doctest::Approx(101325.0f));        // fuera del agua, la del aire
    // El mar es salado y el lago y el rio no.
    CHECK(salinidadDe(Tipo::OCEANO) == doctest::Approx(35.0f));
    CHECK(salinidadDe(Tipo::RIO) < 0.5f);
    // La luz se apaga con la hondura, y antes en agua turbia.
    CHECK(luzEn(0.0f) == doctest::Approx(1.0f));
    CHECK(luzEn(10.0f) < luzEn(5.0f));
    CHECK(luzEn(36.0f) == doctest::Approx(0.05f).epsilon(0.1));
    CHECK(luzEn(10.0f, 0.5f) < luzEn(10.0f, 0.0f));
}
