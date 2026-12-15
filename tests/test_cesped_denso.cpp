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

TEST_CASE("Cesped: 600 fibras arriba y 200 en cada pared, triangulo y hoja con tramos") {
    // PEDIDO 2026-12-15: "quiero que mejores el detalle de las fibras y que sean mas
    // detalladas pero en el sentido de mas". El doble de fibras; el parche trae
    // cada fibra como triangulo (lejos) y como hoja de 3 tramos (cerca).
    // PEDIDO (2026-12-06): las paredes "igual de masivas" que arriba. El parche trae
    // UNA pared (la -X) y el shader la gira a las otras tres (uCara).
    const auto v = Cesped::construirParche();
    CHECK(Cesped::FIBRAS == 600);
    CHECK(Cesped::FIBRAS_PARED == 200);
    const size_t total = (size_t)(600 + 200);
    REQUIRE(v.size() == total * 3u + total * (size_t)Cesped::VTX_DET);
    REQUIRE(Cesped::primeroDetalle() == (int)total * 3);
    CHECK(v.size() * sizeof(Cesped::Vtx) < 512 * 1024);   // el parche entero, menos de 512 KB
    int porCara[5] = {};
    for (size_t i = 0; i < total * 3; i += 3) ++porCara[(int)v[i].cara];
    CHECK(porCara[0] == 600);
    CHECK(porCara[1] == 200);
    for (int a = 0; a < Cesped::NUM_ANILLOS; ++a) CHECK(Cesped::ANILLOS[a].pared < Cesped::ANILLOS[a].fibras);
}

TEST_CASE("Cesped: la hoja con tramos es la MISMA fibra que el triangulo, afilada") {
    const auto v = Cesped::construirParche();
    const int total = Cesped::FIBRAS + Cesped::FIBRAS_PARED;
    for (int f = 0; f < total; ++f) {
        const Cesped::Vtx* t = &v[(size_t)f * 3];
        const Cesped::Vtx* d = &v[(size_t)Cesped::primeroDetalle() + (size_t)f * Cesped::VTX_DET];
        // Misma raiz, misma punta, mismo color de raiz y de punta, misma cara.
        REQUIRE(d[0].x == t[0].x); REQUIRE(d[0].y == t[0].y); REQUIRE(d[0].z == t[0].z);
        REQUIRE(d[6].lx == t[2].lx); REQUIRE(d[6].ry == t[2].ry); REQUIRE(d[6].lz == t[2].lz);
        REQUIRE(d[6].h == 1.0f); REQUIRE(d[6].g == t[2].g); REQUIRE(d[0].g == t[0].g);
        REQUIRE(d[0].cara == t[0].cara);
        REQUIRE(d[0].ax == t[0].ax); REQUIRE(d[1].ax == t[1].ax);
        // Se afila: cada nivel mas estrecho que el anterior, la punta sin anchura.
        float antes = 1e9f;
        for (int j = 0; j < Cesped::NIVELES_DET; ++j) {
            const Cesped::Vtx& l = d[j * 2];
            const Cesped::Vtx& r = d[j * 2 + 1];
            REQUIRE(l.lado == -1.0f); REQUIRE(r.lado == 1.0f);
            REQUIRE(l.ax == doctest::Approx(-r.ax)); REQUIRE(l.az == doctest::Approx(-r.az));
            const float w = std::sqrt(r.ax * r.ax + r.az * r.az);
            REQUIRE(w < antes + 1e-7f);
            antes = w;
            if (j > 0) REQUIRE(l.h > d[(j - 1) * 2].h);
        }
        REQUIRE(d[6].ax == 0.0f); REQUIRE(d[6].az == 0.0f); REQUIRE(d[6].lado == 0.0f);
    }
}

TEST_CASE("Cesped: los indices de las hojas apuntan a su fibra y caben en 16 bits") {
    const auto v = Cesped::construirParche();
    const auto ix = Cesped::construirIndices();
    const int total = Cesped::FIBRAS + Cesped::FIBRAS_PARED;
    CHECK(Cesped::indicesPorFibra(1) == 3);
    CHECK(Cesped::indicesPorFibra(2) == 9);
    CHECK(Cesped::indicesPorFibra(3) == 15);
    REQUIRE(ix.size() == (size_t)total * (15 + 9));
    REQUIRE(v.size() < 65536);
    for (int seg = 2; seg <= 3; ++seg)
        for (int pared = 0; pared <= 1; ++pared) {
            const int ini = Cesped::primerIndice(seg, pared != 0);
            const int n = pared ? Cesped::FIBRAS_PARED : Cesped::FIBRAS;
            const int k = Cesped::indicesPorFibra(seg);
            REQUIRE(ini + n * k <= (int)ix.size());
            for (int f = 0; f < n; ++f) {
                const int fibra = (pared ? Cesped::FIBRAS : 0) + f;
                const int b = Cesped::primeroDetalle() + fibra * Cesped::VTX_DET;
                bool punta = false;
                for (int i = 0; i < k; ++i) {
                    const int vi = ix[(size_t)(ini + f * k + i)];
                    REQUIRE(vi >= b); REQUIRE(vi < b + Cesped::VTX_DET);   // los de SU fibra
                    punta |= vi == b + Cesped::VTX_DET - 1;
                }
                REQUIRE(punta);
                REQUIRE((int)v[(size_t)b].cara == (pared ? 1 : 0));
            }
        }
}

TEST_CASE("Cesped: la calidad baja primero la forma de la hoja") {
    CHECK(Cesped::segmentosConCalidad(3, 1.0f) == 3);
    CHECK(Cesped::segmentosConCalidad(3, 0.6f) == 2);
    CHECK(Cesped::segmentosConCalidad(2, 0.6f) == 2);
    CHECK(Cesped::segmentosConCalidad(3, 0.4f) == 1);
    CHECK(Cesped::segmentosConCalidad(1, 1.0f) == 1);
    CHECK(Cesped::segmentosConCalidad(3, 1.0f, 1) == 1);   // VW_CESPED_SEG=1: como antes
    CHECK(Cesped::segmentosConCalidad(3, 1.0f, 0) == 1);
    for (int a = 0; a < Cesped::NUM_ANILLOS; ++a) {
        CHECK(Cesped::ANILLOS[a].seg >= 1); CHECK(Cesped::ANILLOS[a].seg <= 3);
        if (a > 0) CHECK(Cesped::ANILLOS[a].seg <= Cesped::ANILLOS[a - 1].seg);   // lejos, mas simple
    }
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
        // 2026-12-15: todos los vertices llevan la raiz y punta - raiz.
        REQUIRE(v[i + 2].x == v[i].x);
        REQUIRE(v[i + 2].y == 0.0f);
        REQUIRE(v[i + 1].lx == v[i + 2].lx);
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
    for (size_t i = (size_t)Cesped::FIBRAS * 3; i < (size_t)Cesped::primeroDetalle(); i += 3) {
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
    CHECK(Cesped::hierbasPorDistancia(1.0f) == 600);
    CHECK(Cesped::hierbasPorDistancia(2.0f) == 600);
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
