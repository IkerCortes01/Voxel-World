#include <doctest/doctest.h>
#include "audio/PisadaPasto.h"
#include "render/CespedDenso.h"
#include <cmath>
#include <algorithm>

// ============================================================================
// ⭐ LA PISADA EN EL PASTO, CON FISICA (src/audio/PisadaPasto.h)
// ============================================================================
// PEDIDO: "que el sonido de este pasto al ser pisado sea super realista y
// fisicamente correcto". Se comprueban las consecuencias fisicas del modelo.

namespace {
using Audio::PisadaPasto::Entrada;
using Audio::PisadaPasto::generar;
// Energia en una ventana [t0, t1) en segundos.
float energia(const std::vector<float>& s, float t0, float t1, int sr = 22050) {
    float e = 0.0f;
    for (int i = (int)(t0 * sr); i < (int)(t1 * sr) && i < (int)s.size(); ++i) e += s[(size_t)i] * s[(size_t)i];
    return e;
}
// Cuanto agudo: energia de la diferencia entre muestras (paso alto crudo).
float agudo(const std::vector<float>& s) {
    float e = 0.0f, t = 0.0f;
    for (size_t i = 1; i < s.size(); ++i) { const float d = s[i] - s[i - 1]; e += d * d; t += s[i] * s[i]; }
    return e / (t + 1e-9f);
}
}

TEST_CASE("PisadaPasto: misma semilla, misma pisada; otra semilla, otra") {
    Entrada e;
    const auto a = generar(e, 7), b = generar(e, 7), c = generar(e, 8);
    REQUIRE(a.size() == b.size());
    for (size_t i = 0; i < a.size(); i += 101) REQUIRE(a[i] == b[i]);
    bool distinta = a.size() != c.size();
    for (size_t i = 0; !distinta && i < a.size(); i += 101) distinta = a[i] != c[i];
    CHECK(distinta);
}

TEST_CASE("PisadaPasto: el pasto alto suena mas largo (el pie tarda mas en llegar al suelo)") {
    Entrada corto, largo;
    corto.alto = 0.4f; largo.alto = 1.85f;
    float dc = 0, dl = 0;
    for (uint32_t s = 1; s <= 10; ++s) { dc += (float)generar(corto, s).size(); dl += (float)generar(largo, s).size(); }
    CHECK(dl > dc * 1.3f);
}

TEST_CASE("PisadaPasto: mojado, mas apagado (el agua amortigua las hojas)") {
    Entrada seco, mojado;
    mojado.humedad = 1.0f;
    float as = 0, am = 0;
    for (uint32_t s = 1; s <= 10; ++s) { as += agudo(generar(seco, s)); am += agudo(generar(mojado, s)); }
    CHECK(am < as);
}

TEST_CASE("PisadaPasto: nunca satura y empieza y acaba en silencio") {
    for (float f : { 0.3f, 0.6f, 0.85f, 1.0f })
        for (float alto : { 0.4f, 1.0f, 1.85f }) {
            Entrada e; e.fuerza = f; e.alto = alto;
            const auto s = generar(e, 3, 22050, 0.8f);
            float pico = 0.0f;
            for (float x : s) pico = (std::max)(pico, std::fabs(x));
            CHECK(pico == doctest::Approx(0.8f).epsilon(0.01));
            CHECK(std::fabs(s.back()) < 0.01f);
            CHECK(energia(s, 0.0f, 0.002f) < energia(s, 0.0f, 0.5f) * 0.2f);
        }
}

TEST_CASE("Cesped: las zonas de alto tienen las cuatro clases y cambian sin escalones") {
    int clases[4] = {};
    for (int x = -600; x < 600; x += 3)
        for (int z = -600; z < 600; z += 7) {
            const float a = Cesped::altoZona(x, z);
            CHECK(a >= Cesped::ALTOS_ZONA[0] - 1e-4f);
            CHECK(a <= Cesped::ALTOS_ZONA[3] + 1e-4f);
            int cerca = 0;
            for (int k = 1; k < 4; ++k) if (std::fabs(a - Cesped::ALTOS_ZONA[k]) < std::fabs(a - Cesped::ALTOS_ZONA[cerca])) cerca = k;
            ++clases[cerca];
            // De un bloque al de al lado, nunca un salto de clase entera.
            CHECK(std::fabs(a - Cesped::altoZona(x + 1, z)) < 0.45f);   // menos de un cuarto del rango por bloque
        }
    for (int k = 0; k < 4; ++k) { INFO("clase ", k); CHECK(clases[k] > 100); }
}

