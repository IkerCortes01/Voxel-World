#include <doctest/doctest.h>
#include "render/CalidadAdaptativa.h"
#include <algorithm>

// ============================================================================
// ⭐ CALIDAD ADAPTATIVA (src/render/CalidadAdaptativa.h)
// ============================================================================
// PEDIDO: "que el pasto no coma rendimiento [...] crea tecnologia para
// mantener calidad pero no gaste recurso".

using CalidadAdaptativa::Control;

TEST_CASE("Calidad: si el pasto es lo que pesa, baja hasta el objetivo; si va holgado, sube") {
    Control c;
    // Un juego donde el pasto cuesta 15 ms a plena calidad y el resto 3 ms.
    for (int i = 0; i < 3000; ++i) c.cuadro((3.0f + 15.0f * c.q) / 1000.0f, 100.0f);
    CHECK(c.q < 0.6f);
    CHECK(c.msMedio < 10.6f);                      // llego a ~100 FPS
    CHECK(c.q >= CalidadAdaptativa::Q_MIN);
    for (int i = 0; i < 2000; ++i) c.cuadro(1.0f / 200.0f, 100.0f); // 200 FPS
    CHECK(c.q == doctest::Approx(1.0f));
}

TEST_CASE("Calidad: si lo lento NO es el pasto, no lo empeora") {
    Control c;
    // 30 FPS hagas lo que hagas con el pasto (bateria, CPU...).
    float qMin = 1.0f;
    for (int i = 0; i < 5000; ++i) { c.cuadro(1.0f / 30.0f, 100.0f); qMin = (std::min)(qMin, c.q); }
    CHECK(qMin > 0.45f);       // prueba con la mitad, ve que no sirve y vuelve
    CHECK(c.q > 0.45f);
}

TEST_CASE("Calidad: dentro de la zona muerta no se mueve (no oscila)") {
    Control c;
    c.q = 0.5f;
    for (int i = 0; i < 1000; ++i) c.cuadro(1.0f / 105.0f, 100.0f);   // 0.95 del objetivo
    CHECK(c.q == doctest::Approx(0.5f));
}

TEST_CASE("Calidad: los tirones de carga no cuentan") {
    Control c;
    for (int i = 0; i < 50; ++i) c.cuadro(0.9f, 100.0f);
    CHECK(c.q == 1.0f);
}

TEST_CASE("Calidad: menos fibras, mas anchas: la cobertura se mantiene") {
    Control c;
    for (float q : { 1.0f, 0.6f, 0.35f }) {   // mientras el ensanchado no llegue a su tope
        c.q = q;
        const int n = 100000, k = c.fibras(n);
        CHECK(k <= n);
        const float cobertura = (float)k * c.ancho(n, k);
        CHECK(cobertura == doctest::Approx((float)n).epsilon(0.01));
    }
    c.q = 0.2f;                                     // por debajo de 1/3: el ancho se queda en su tope
    CHECK(c.ancho(100000, c.fibras(100000)) == doctest::Approx(CalidadAdaptativa::ANCHO_MAX));
    c.q = 0.01f;
    CHECK(c.fibras(60) >= 8);                       // un anillo lejano nunca se vacia
    CHECK(c.ancho(100000, 100) <= CalidadAdaptativa::ANCHO_MAX);
}

TEST_CASE("Calidad: el pasto nuevo crece desde el suelo, suave y sin pasarse") {
    CHECK(CalidadAdaptativa::crecimiento(0.0f) == 0.0f);
    CHECK(CalidadAdaptativa::crecimiento(CalidadAdaptativa::CRECER_S) == 1.0f);
    CHECK(CalidadAdaptativa::crecimiento(99.0f) == 1.0f);
    float antes = -1.0f;
    for (float t = 0.0f; t < 1.0f; t += 0.02f) {
        const float g = CalidadAdaptativa::crecimiento(t);
        CHECK(g >= antes);
        antes = g;
    }
}
