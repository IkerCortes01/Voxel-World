// ⭐ EL GRANIZO EN EL SUELO (src/GranizoSuelo.h). PEDIDO: "que en el granizo,
// el granizo pueda acumularse en el suelo o zonas, pero cuando deja de llover,
// poco a poco se derrita en 10 minutos, y tengan colision etc."
#include <doctest/doctest.h>
#include "FuenteMotor.h"   // el motor ya no es solo main.cpp (2026-12-23)
#include "GranizoSuelo.h"
#include "BlockType.h"

#include <fstream>
#include <iterator>
#include <string>

TEST_CASE("Granizo: se derrite poco a poco y en 10 minutos no queda nada") {
    int quedanA[4] = { 0, 0, 0, 0 };     // a 0, 150, 300 y 450 s
    for (uint32_t c = 0; c < 2000; ++c) {
        const uint32_t h = GranizoSuelo::hashCelda((int)c, 70, (int)(c * 7));
        CHECK(GranizoSuelo::nivelPermitido(0.0f, h) == GranizoSuelo::NIVEL_MAX);
        CHECK(GranizoSuelo::nivelPermitido(600.0f, h) == 0);
        CHECK(GranizoSuelo::nivelPermitido(599.0f, h) <= 1);
        CHECK(GranizoSuelo::nivelPermitido(1.0f, h) >= GranizoSuelo::NIVEL_MAX - 1);
        int antes = GranizoSuelo::NIVEL_MAX;
        for (float t = 0.0f; t <= 600.0f; t += 5.0f) {
            const int n = GranizoSuelo::nivelPermitido(t, h);
            CHECK(n <= antes);                  // nunca vuelve a crecer sola
            antes = n;
        }
        const float T[4] = { 0.0f, 150.0f, 300.0f, 450.0f };
        for (int i = 0; i < 4; ++i) if (GranizoSuelo::nivelPermitido(T[i], h) > 0) ++quedanA[i];
    }
    // Poco a poco: no desaparece todo a la vez, se va a manchas.
    CHECK(quedanA[0] == 2000);
    CHECK(quedanA[1] > quedanA[3]);
    CHECK(quedanA[2] > 0);
    CHECK(quedanA[2] < 2000);
}

TEST_CASE("Granizo: cuaja solo si graniza de verdad, y mas cuanto mas fuerte") {
    CHECK(GranizoSuelo::columnasPorSegundo(0.0f) == 0.0f);
    CHECK(GranizoSuelo::columnasPorSegundo(0.1f) == 0.0f);
    CHECK(GranizoSuelo::columnasPorSegundo(0.5f) > 0.0f);
    CHECK(GranizoSuelo::columnasPorSegundo(1.0f) > GranizoSuelo::columnasPorSegundo(0.5f));
}

TEST_CASE("Granizo: es una capa con niveles (colision de nivel parcial), sin romper la tabla de familias") {
    CHECK(esNivelParcial(BLOCK_GRANIZO_L1));
    CHECK(nivelDe(BLOCK_GRANIZO_L3) == 3);
    CHECK(bloqueBaseDe(BLOCK_GRANIZO_L2) == BLOCK_GRANIZO);
    CHECK(familiasCaben());
    CHECK((int)BLOCK_GRANIZO_L7 <= (int)BLOCK_TYPE_MAX);
    std::string r;
#ifdef RAIZ_PROYECTO
    r = RAIZ_PROYECTO;
    if (!r.empty() && r.back() != '/' && r.back() != '\\') r += '/';
#endif
    std::ifstream fi(r + "resourcepacks/Textures/Blocks/granizo.png", std::ios::binary);
    CHECK(fi.good());
    FuenteMotor::Flujo f{r};
    if (!f.good()) return;
    const std::string m((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    CHECK(m.find("state->world.granizoEnSuelo(state->player.position, granizoAqui(), dt);") != std::string::npos);
    CHECK(m.find("if (bloqueBaseDe(blockType) == BLOCK_GRANIZO) return {};") != std::string::npos);
    CHECK(m.find("return getTexture(\"granizo.png\");") != std::string::npos);
}

TEST_CASE("Granizo: se posa ENCIMA de un nivel de terreno, en la misma celda, y se quita sin tocar lo de abajo") {
    const BlockType BASES[4] = { BLOCK_GRASS, BLOCK_STONE, BLOCK_SAND, BLOCK_DIRT };
    for (BlockType b : BASES)
        for (int nb = 1; nb <= 7; ++nb)
            for (int ng = 1; ng <= GranizoSuelo::NIVEL_MAX && nb + ng <= 8; ++ng) {
                Capas k;
                k.n = 2;
                k.c[0] = { b, nb };
                k.c[1] = { BLOCK_GRANIZO, ng };
                const BlockType celda = celdaDeCapas(k);
                REQUIRE(celda != BLOCK_AIR);
                const Capas l = capasDe(celda);
                REQUIRE(l.n == 2);
                CHECK(materialDeCapa(l.c[0].material) == b);
                CHECK(l.c[0].octavos == nb);
                CHECK(materialDeCapa(l.c[1].material) == BLOCK_GRANIZO);
                CHECK(l.c[1].octavos == ng);
                // Derretido: vuelve a ser el nivel de terreno de antes.
                Capas sin = l;
                sin.c[1].octavos = 0;
                CHECK(celdaDeCapas(sin) == conNivel(b, nb));
            }
}
