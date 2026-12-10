#include <doctest/doctest.h>
#include "render/CespedDenso.h"
#include <vector>
#include <algorithm>
#include <cmath>

// ============================================================================
// ⭐ EL CESPED DENSO (src/render/CespedDenso.h)
// ============================================================================
// PEDIDO: "que el modelo de pasto suba todos los pixeles verdes del bloque de
// pasto desde arriba [...] y que el pasto ahora sean 100,000 fibras, 1000 en
// cada cara norte, sur, este, oeste".

namespace {
// Una textura de prueba: verde a la izquierda, tierra (roja) a la derecha.
std::vector<uint8_t> mitadVerde(int w, int h) {
    std::vector<uint8_t> px((size_t)w * h * 4);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            uint8_t* p = &px[((size_t)y * w + x) * 4];
            const bool verde = x < w / 2;
            p[0] = verde ? 70 : 120; p[1] = verde ? 150 : 80; p[2] = verde ? 40 : 50; p[3] = 255;
        }
    return px;
}
// El costado: verde solo en la franja de arriba (las 3 primeras filas de 16).
std::vector<uint8_t> costadoConFranja(int w, int h) {
    std::vector<uint8_t> px((size_t)w * h * 4);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            uint8_t* p = &px[((size_t)y * w + x) * 4];
            const bool verde = y < h * 3 / 16;
            p[0] = verde ? 60 : 110; p[1] = verde ? 140 : 75; p[2] = verde ? 35 : 45; p[3] = 255;
        }
    return px;
}
}

TEST_CASE("Cesped: 300 fibras arriba y 120 en cada pared, un triangulo cada una") {
    // PEDIDO 2026-12-09: "simplifica el modelo 3D del pasto y no coma ram y fps".
    // PEDIDO (2026-12-06): las paredes "igual de masivas" que arriba. El parche trae
    // UNA pared (la -X) y el shader la gira a las otras tres (uCara).
    const auto v = Cesped::construirParche();
    CHECK(Cesped::FIBRAS == 300);
    CHECK(Cesped::FIBRAS_PARED == 120);
    REQUIRE(v.size() == (size_t)(300 + 120) * 3u);
    CHECK(v.size() * sizeof(Cesped::Vtx) < 64 * 1024);   // el parche entero, menos de 64 KB
    int porCara[5] = {};
    for (size_t i = 0; i < v.size(); i += 3) ++porCara[(int)v[i].cara];
    CHECK(porCara[0] == 300);
    CHECK(porCara[1] == 120);
    for (int a = 0; a < Cesped::NUM_ANILLOS; ++a) CHECK(Cesped::ANILLOS[a].pared < Cesped::ANILLOS[a].fibras);
}

TEST_CASE("Cesped: arriba nacen en la cara de arriba, dentro del bloque") {
    const auto v = Cesped::construirParche();
    for (size_t i = 0; i < (size_t)Cesped::FIBRAS * 3; i += 3) {
        REQUIRE(v[i].y == 0.0f);     REQUIRE(v[i].h == 0.0f);
        REQUIRE(v[i + 1].y == 0.0f); REQUIRE(v[i + 1].h == 0.0f);
        REQUIRE(v[i + 2].h == 1.0f);
        // PEDIDO: "el pasto debe cubrir la mitad del bloque": de 5 a 9 px (0.32 a 0.56).
        REQUIRE(v[i + 2].ry >= 0.24f);   // las hojas anchas, mas bajas
        REQUIRE(v[i + 2].ry <= Cesped::ALTO_MAX + 1e-4f);
        REQUIRE(v[i].x >= 0.0f); REQUIRE(v[i].x <= 1.0f);
        REQUIRE(v[i].z >= 0.0f); REQUIRE(v[i].z <= 1.0f);
        // La punta guarda donde esta su raiz (punta - raiz).
        REQUIRE(v[i + 2].x - v[i + 2].lx == doctest::Approx(v[i].x));
        REQUIRE(v[i + 2].y - v[i + 2].ry == doctest::Approx(0.0f));
    }
}

TEST_CASE("Cesped: las fibras nacen SOLO en los pixeles verdes y llevan su color") {
    const int W = 64, H = 64;
    const auto px = mitadVerde(W, H);
    Cesped::Imagen im; im.w = W; im.h = H; im.pixels = px.data();
    CHECK(Cesped::fraccionVerde(im) == doctest::Approx(0.5f).epsilon(0.02));
    const auto v = Cesped::construirParche(im, im);
    int conSuColor = 0;
    for (size_t i = 0; i < (size_t)Cesped::FIBRAS * 3; i += 3) {
        REQUIRE(v[i].x < 0.5f + 1.0f / W);                  // la mitad verde
        conSuColor += v[i].g == doctest::Approx(150.0f / 255.0f);
    }
    // Todas con el color de su pixel, salvo las secas (~5 %, color paja).
    CHECK(conSuColor > Cesped::FIBRAS * 92 / 100);
    CHECK(conSuColor < Cesped::FIBRAS * 98 / 100);
}

TEST_CASE("Cesped: las paredes salen de la franja verde del costado, hacia fuera") {
    const int W = 32, H = 32;
    const auto px = costadoConFranja(W, H);
    Cesped::Imagen arriba, costado; costado.w = W; costado.h = H; costado.pixels = px.data();
    const auto v = Cesped::construirParche(arriba, costado);
    for (size_t i = (size_t)Cesped::FIBRAS * 3; i < v.size(); i += 3) {
        const int cara = (int)v[i].cara;
        REQUIRE(cara >= 1); REQUIRE(cara <= 4);
        // Raiz en cualquier punto de la pared (la cubren entera).
        REQUIRE(v[i].y <= 0.0f);
        REQUIRE(v[i].y >= -1.0f);
        // La punta sale hacia fuera de su pared y sube.
        const Cesped::Vtx& t = v[i + 2];
        REQUIRE(t.ry > 0.0f);
        if (cara == 1) REQUIRE(t.lx < 0.0f);
        if (cara == 2) REQUIRE(t.lx > 0.0f);
        if (cara == 3) REQUIRE(t.lz < 0.0f);
        if (cara == 4) REQUIRE(t.lz > 0.0f);
    }
}

TEST_CASE("Cesped: cubre todo el bloque, tambien con las fibras de cada anillo") {
    const auto v = Cesped::construirParche();
    for (int a = 0; a < Cesped::NUM_ANILLOS; ++a) {
        const int n = Cesped::ANILLOS[a].fibras;
        int celdas[4][4] = {};
        for (int b = 0; b < n; ++b) {
            const int cx = (std::min)(3, (int)(v[b * 3].x * 4.0f));
            const int cz = (std::min)(3, (int)(v[b * 3].z * 4.0f));
            ++celdas[cx][cz];
        }
        for (int i = 0; i < 4; ++i)
            for (int k = 0; k < 4; ++k) {
                INFO("anillo ", a, " (", n, " fibras), celda ", i, ",", k, " = ", celdas[i][k]);
                // Con pocas fibras (anillos lejanos) el azar deja huecos de un
                // pelo: alli los tapa el ensanchado. Se exige desde 200.
                if (n >= 200) {
                    CHECK(celdas[i][k] > n / 32);
                    CHECK(celdas[i][k] < n / 8);
                } else {
                    CHECK(celdas[i][k] < n / 4);   // y nunca un grumo
                }
            }
    }
}

TEST_CASE("Cesped: los anillos bajan el detalle con la distancia y llegan a 24 m") {
    CHECK(Cesped::hierbasPorDistancia(1.0f) == 300);
    CHECK(Cesped::hierbasPorDistancia(2.0f) == 300);
    CHECK(Cesped::hierbasPorDistancia(20.0f) == 30);
    CHECK(Cesped::hierbasPorDistancia(30.0f) == 0);   // mas alla, el suelo horneado
    CHECK(Cesped::RADIO == 24.0f);
    CHECK(Cesped::hierbasPorDistancia(Cesped::RADIO + 0.1f) == 0);
    for (int a = 1; a < Cesped::NUM_ANILLOS; ++a) {
        CHECK(Cesped::ANILLOS[a].hasta > Cesped::ANILLOS[a - 1].hasta);
        CHECK(Cesped::ANILLOS[a].fibras <= Cesped::ANILLOS[a - 1].fibras);
        CHECK(Cesped::ANILLOS[a].pared <= Cesped::ANILLOS[a - 1].pared);
        CHECK(Cesped::ANILLOS[a].ancho > Cesped::ANILLOS[a - 1].ancho);
        CHECK(Cesped::ANILLOS[a].pared <= Cesped::FIBRAS_PARED);
    }
    CHECK(Cesped::ANILLOS[Cesped::NUM_ANILLOS - 1].hasta == Cesped::RADIO);
}

TEST_CASE("Cesped: el parche es siempre el mismo") {
    const auto a = Cesped::construirParche(), b = Cesped::construirParche();
    REQUIRE(a.size() == b.size());
    for (size_t i = 0; i < a.size(); i += 997) { CHECK(a[i].x == b[i].x); CHECK(a[i].y == b[i].y); }
}

TEST_CASE("Cesped: cada pared va junta, para dibujar solo la que se ve") {
    const auto v = Cesped::construirParche();
    for (int cara = 1; cara <= 1; ++cara) {   // la unica pared del parche (el shader la gira)
        const int p0 = Cesped::primeroDePared(cara);
        for (int k = 0; k < Cesped::FIBRAS_PARED * 3; ++k) REQUIRE((int)v[(size_t)(p0 + k)].cara == cara);
        // Y cualquier principio del tramo (los anillos lejanos) cubre la pared entera.
        int arriba = 0, abajo = 0;
        for (int n = 0; n < 120; ++n) (v[(size_t)(p0 + n * 3)].y > -0.5f ? arriba : abajo)++;
        CHECK(arriba > 35); CHECK(abajo > 35);
    }
}

TEST_CASE("Cesped: las manchas del campo cambian despacio y sin cortes") {
    float minG = 9.0f, maxG = 0.0f;
    for (int x = -200; x < 200; ++x) {
        float r = 1, g = 1, b = 1, r2 = 1, g2 = 1, b2 = 1;
        Cesped::manchaCampo(x, 37, r, g, b);
        Cesped::manchaCampo(x + 1, 37, r2, g2, b2);
        CHECK(std::fabs(g - g2) < 0.08f);          // de un bloque al de al lado, poco
        minG = (std::min)(minG, g); maxG = (std::max)(maxG, g);
        CHECK(r > 0.6f); CHECK(r < 1.3f);
    }
    CHECK(maxG - minG > 0.12f);                    // pero en el campo, se nota
}


// ============================================================================
// ⭐ EL SUELO HORNEADO DESDE LAS FIBRAS (sustituye a los PNG de pasto)
// ============================================================================
TEST_CASE("Cesped: la cara de arriba horneada es el cesped 3D visto desde arriba") {
    const auto parche = Cesped::construirParche();
    float cub = 0.0f;
    const auto img = Cesped::hornearArriba(parche, Cesped::Imagen(), 64, 24000, &cub);
    REQUIRE(img.size() == (size_t)64 * 64 * 4);
    CHECK(cub > 0.80f);                        // casi no se ve la tierra
    int verdes = 0;
    for (size_t i = 0; i < img.size(); i += 4) {
        CHECK(img[i + 3] == 255);              // opaca: es la cara de un bloque
        if (img[i + 1] > img[i] && img[i + 1] > img[i + 2]) ++verdes;
    }
    CHECK(verdes > 64 * 64 * 0.75f);
    // Misma entrada, misma textura (el mundo se ve igual cada vez).
    CHECK(Cesped::hornearArriba(parche, Cesped::Imagen(), 64, 24000) == img);
}

TEST_CASE("Cesped: la pared horneada lleva las fibras de pared sobre la tierra") {
    const auto parche = Cesped::construirParche();
    float cub = 0.0f;
    const auto img = Cesped::hornearCostado(parche, Cesped::Imagen(), 64, &cub);
    REQUIRE(img.size() == (size_t)64 * 64 * 4);
    CHECK(cub > 0.6f);
    // Arriba (fila 63, OpenGL) mas verde que la media: ahi asoma el cesped de encima.
    int verdesArriba = 0;
    for (int x = 0; x < 64; ++x) {
        const uint8_t* p = &img[((size_t)63 * 64 + x) * 4];
        if (p[1] > p[0] && p[1] > p[2]) ++verdesArriba;
    }
    CHECK(verdesArriba > 48);
}

TEST_CASE("Cesped: las fibras de pared estan plantadas, no flotando") {
    // PEDIDO: "que el modelo de pasto este incrustado en el bloque [...] y no quede
    // flotando". La raiz nace DENTRO del bloque y la fibra va pegada a la pared.
    const auto v = Cesped::construirParche();
    for (int cara = 1; cara <= 1; ++cara) {
        const int p0 = Cesped::primeroDePared(cara);
        for (int n = 0; n < Cesped::FIBRAS_PARED; ++n) {
            const Cesped::Vtx& r = v[(size_t)(p0 + n * 3)];
            const Cesped::Vtx& t = v[(size_t)(p0 + n * 3 + 2)];
            REQUIRE(r.x >= 0.0f); REQUIRE(r.x <= 1.0f);     // dentro del bloque
            REQUIRE(r.z >= 0.0f); REQUIRE(r.z <= 1.0f);
            const float fuera = (cara <= 2) ? std::fabs(t.lx) : std::fabs(t.lz);
            REQUIRE(fuera < t.ry);                           // mas sube que se aparta
        }
    }
}
