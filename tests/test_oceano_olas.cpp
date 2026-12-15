// ============================================================================
// ⭐ EL OCEANO: OLAS, LUNA, MAREA Y MASCARA (OceanoOlas.h, OceanoMundo.h)
// ============================================================================
// PEDIDO (2026-12-15): olas de 1 a 5+ bloques segun clima y fondo ("entre
// menos profundidad menos olas"), luna nueva casi en calma, luna llena hasta
// 8 m, marea, y que la ola de la fisica sea la misma que se dibuja.

#include <doctest/doctest.h>

#include <chrono>
#include <cmath>
#include <string>

#include "OceanoMundo.h"

using namespace Oceano;

TEST_CASE("oceano: la ola crece con el fondo (monotona) y rompe en lo somero") {
    const float hA = alturaMarAbierto(1.0f, 1.0f);
    float antes = -1.0f;
    for (float d = 0.0f; d <= 40.0f; d += 0.25f) {
        const float h = alturaLocal(hA, d);
        CHECK(h >= antes - 1e-6f);
        CHECK(h <= ROMPE * d + 1e-5f);           // nunca mas alta que lo que aguanta el fondo
        antes = h;
    }
    CHECK(alturaLocal(hA, 0.0f) == 0.0f);
    CHECK(alturaLocal(hA, 1.0f) <= 0.8f + 1e-5f); // un bloque de fondo: menos de un bloque de ola
    CHECK(alturaLocal(hA, (float)FONDO_MAX) == doctest::Approx(hA).epsilon(0.001));
}

TEST_CASE("oceano: la luna manda -- nueva casi calma, llena hasta 8 m con temporal") {
    CHECK(alturaMarAbierto(0.0f, 0.0f) <= 0.35f);          // luna nueva, calma
    CHECK(alturaMarAbierto(0.0f, 1.0f) <= 0.5f);           // luna nueva y tormenta: aun poco
    CHECK(alturaMarAbierto(1.0f, 0.0f) == doctest::Approx(5.0f));   // llena y en calma: 5 bloques
    CHECK(alturaMarAbierto(1.0f, 1.0f) == doctest::Approx(8.0f));   // llena + tormenta tropical
    CHECK(alturaMarAbierto(1.0f, 1.0f, 3.0f) <= H_MAX);    // la opcion OLEAJE al 300 % no rompe el tope
    for (float l = 0.0f; l < 1.0f; l += 0.05f)
        CHECK(alturaMarAbierto(l + 0.05f, 0.5f) >= alturaMarAbierto(l, 0.5f));
    CHECK(luzDeLuna(0.0) == doctest::Approx(0.0f).epsilon(1e-6));
    CHECK(luzDeLuna(MES_LUNAR / 2) == doctest::Approx(1.0f));
    // El temporal: despejado (viento 0,15) = 0; tormenta tropical (1, lluvia 1) = 1.
    CHECK(temporal(0.15f, 0.0f) == doctest::Approx(0.0f));
    CHECK(temporal(1.0f, 1.0f) == doctest::Approx(1.0f));
}

TEST_CASE("oceano: la marea va acotada, viva en nueva/llena y muerta en cuartos") {
    float maxViva = 0.0f, maxMuerta = 0.0f;
    for (int i = 0; i < 400; ++i) {
        const double d = i / 400.0;                    // un dia de mundo
        const float mv = marea(100.0 + d, 0.0);        // luna nueva
        const float mm = marea(100.0 + d, MES_LUNAR / 4);
        CHECK(std::fabs(mv) <= MAREA_TOPE + 1e-6f);
        maxViva = std::fmax(maxViva, std::fabs(mv));
        maxMuerta = std::fmax(maxMuerta, std::fabs(mm));
    }
    CHECK(maxViva > 0.5f);
    CHECK(maxMuerta < 0.25f);
}

TEST_CASE("oceano: determinista y el reloj da la vuelta sin salto") {
    Estado a, b;
    a.hAbierto = b.hAbierto = 4.0f;
    fijarCentro(a, 1234.0, -567.0, 12.5f);
    fijarCentro(b, 1234.0, -567.0, 12.5f);
    const Punto pa = evaluar(a, 1240.3, -560.1, 3.0f), pb = evaluar(b, 1240.3, -560.1, 3.0f);
    CHECK(pa.y == pb.y);
    CHECK(pa.vx == pb.vx);
    // Mismo punto de mundo visto desde otro centro: misma ola (salvo redondeo).
    fijarCentro(b, 1240.0, -560.0, 12.5f);
    CHECK(evaluar(b, 1240.3, -560.1, 3.0f).y == doctest::Approx(pa.y).epsilon(1e-3));
    // t = 0 y t = PERIODO_RELOJ: identicos (frecuencias cuantizadas).
    fijarCentro(a, 0.0, 0.0, 0.0f);
    fijarCentro(b, 0.0, 0.0, PERIODO_RELOJ);
    for (int i = 0; i < NUM_OLAS; ++i) {
        const float d = std::fabs(a.faseCentro[i] - b.faseCentro[i]);
        CHECK((d < 1e-3f || std::fabs(d - PI2) < 1e-3f));
    }
}

TEST_CASE("oceano: la cresta no pasa de H/2 y la ola de Gerstner no se da la vuelta") {
    Estado e; fijarCentro(e, 0.0, 0.0, 3.0f);
    const float h = 8.0f;
    float sumaQKA = 0.0f;
    for (int i = 0; i < NUM_OLAS; ++i) {
        const float a = amplitud(i, h);
        sumaQKA += afilado(i, a) * olas()[i].k * a;
    }
    CHECK(sumaQKA <= 1.0f);
    float maxY = -1e9f, minY = 1e9f;
    for (int i = 0; i < 2000; ++i) {
        const Punto p = evaluarReposo(e, (float)(i % 50) * 1.7f, (float)(i / 50) * 2.3f, h);
        maxY = std::fmax(maxY, p.y); minY = std::fmin(minY, p.y);
        CHECK(std::fabs(p.y) <= 0.5f * h + 1e-4f);
    }
    CHECK(maxY - minY > 0.5f * h);            // y de verdad se mueve
}

TEST_CASE("oceano: el shader lleva las mismas cifras que la fisica") {
    const std::string g = fuenteGLSL();
    const Ola* o = olas();
    for (int i = 0; i < NUM_OLAS; ++i) {
        CHECK(g.find(numeroGLSL(o[i].k)) != std::string::npos);
        CHECK(g.find(numeroGLSL(o[i].dx)) != std::string::npos);
        CHECK(g.find(numeroGLSL(o[i].dz)) != std::string::npos);
        CHECK(g.find(numeroGLSL(o[i].peso)) != std::string::npos);
    }
    CHECK(g.find("const float OLA_AFILADO = " + numeroGLSL(AFILADO)) != std::string::npos);
    CHECK(g.find("const float ROMPE = " + numeroGLSL(ROMPE)) != std::string::npos);
    CHECK(g.find("const float FONDO_ESCALA = " + numeroGLSL(FONDO_ESCALA)) != std::string::npos);
    CHECK(g.find("vec3 olaGerstner(") != std::string::npos);
    // Las cifras escritas, leidas de vuelta, son las mismas (sin perder bits).
    CHECK(std::stof(numeroGLSL(o[3].k)) == o[3].k);
}

namespace {
// Un mar de mentira: suelo a 62 - fondo(x) para x >= 0 (fondo = x/2 hasta 30);
// playa a la cota para x de -3 a -1; tierra alta para x < -3.
struct MarDePrueba {
    int fondo(int x) const { return x < 0 ? 0 : (x / 2 > 30 ? 30 : x / 2 + 1); }
    bool cargado(int, int) const { return true; }
    bool agua(int x, int y, int) const { return x >= 0 && y <= 62 && y > 62 - fondo(x); }
    bool aguaDeMar(int x, int y, int z) const { return agua(x, y, z); }
    bool solido(int x, int y, int z) const {
        if (x >= 0) return y <= 62 - fondo(x) && !agua(x, y, z);
        if (x >= -3) return y <= 62;
        return y <= 70;
    }
};
}

TEST_CASE("oceano: la mascara mide mar, playa y tierra, y sigue a la camara") {
    MarDePrueba mar;
    CHECK(medirColumna(mar, 10, 0) == codigoDeMar(6));
    CHECK(medirColumna(mar, 200, 0) == codigoDeMar(FONDO_MAX));
    CHECK(medirColumna(mar, -2, 0) == COD_PLAYA);
    CHECK(medirColumna(mar, -10, 0) == COD_NADA);

    Mascara m;
    m.centrar(0, 0);
    while (m.medir(mar, 100000, 0) > 0) {}
    CHECK(m.en(10, 5) == codigoDeMar(6));
    CHECK(m.en(-2, 5) == COD_PLAYA);
    CHECK(m.en(300, 0) == COD_NADA);              // fuera de la ventana
    // Se mueve: la tira que entra se mide, lo de antes sigue valiendo.
    m.centrar(40, 0);
    CHECK(m.en(10, 5) == codigoDeMar(6));
    CHECK(m.en(160, 5) == COD_NADA);              // aun sin medir: NADA (el mallador sigue ahi)
    while (m.medir(mar, 100000, 0) > 0) {}
    CHECK(m.en(160, 5) == codigoDeMar(FONDO_MAX));
    CHECK(m.fondoSuave(10.5, 5.5) == doctest::Approx(6.0f));
}

TEST_CASE("oceano: la fisica ve la misma lamina y empuja con la ola") {
    MarDePrueba mar;
    Mascara m; m.centrar(40, 0);
    while (m.medir(mar, 100000, 0) > 0) {}
    Region r; r.activa = true; r.cx = 40; r.cz = 0; r.radio = 96.0f;
    Estado e; e.hAbierto = 6.0f; e.marea = 0.3f;
    fijarCentro(e, 40.0, 0.0, 7.0f);
    Agua a;
    CHECK_FALSE(aguaEn(m, r, e, -10.0, 0.0, a));  // tierra
    CHECK_FALSE(aguaEn(m, r, e, 200.0, 0.0, a));  // fuera de la region
    REQUIRE(aguaEn(m, r, e, 70.3, 4.2, a));
    CHECK(std::fabs(a.superficie - (SUPERFICIE + 0.3f)) <= 0.5f * a.hLocal + 1e-4f);
    // Lo somero rompe; lo hondo no.
    Agua s; REQUIRE(aguaEn(m, r, e, 1.5, 0.5, s));
    CHECK(s.rompe > 0.5f);
    CHECK(a.rompe < s.rompe);
    CHECK(nivelCelda(64.4f, 63) == doctest::Approx(1.0f));
    CHECK(nivelCelda(63.4f, 63) == doctest::Approx(0.4f));
    CHECK(nivelCelda(61.5f, 62) == 0.0f);
    // Velocidad orbital acotada por A*w por ola.
    float lim = 0.0f;
    for (int i = 0; i < NUM_OLAS; ++i) lim += amplitud(i, a.hLocal) * olas()[i].w;
    CHECK(std::sqrt(a.vy * a.vy) <= lim + 1e-4f);
    CHECK(seguir(0.0f, 2.0f, 1.0f, 100.0f) == doctest::Approx(2.0f));
}

TEST_CASE("oceano: MEDIDO el coste de una evaluacion de la fisica") {
    MarDePrueba mar;
    Mascara m; m.centrar(40, 0);
    while (m.medir(mar, 100000, 0) > 0) {}
    Region r; r.activa = true; r.cx = 40; r.cz = 0; r.radio = 96.0f;
    Estado e; e.hAbierto = 5.0f; fijarCentro(e, 40.0, 0.0, 1.0f);
    const int N = 200000;
    volatile float suma = 0.0f;
    const auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < N; ++i) {
        Agua a;
        if (aguaEn(m, r, e, 20.0 + (i % 97) * 0.7, (i % 31) * 0.9, a)) suma = suma + a.superficie;
    }
    const double ns = std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - t0).count() / N;
    MESSAGE("aguaEn: " << ns << " ns por evaluacion");
    CHECK(ns < 5000.0);   // holgado (Debug); en Release ronda unos cientos de ns
}
