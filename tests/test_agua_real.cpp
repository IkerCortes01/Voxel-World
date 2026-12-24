// ============================================================================
// EL AGUA, COMO AGUA
// ============================================================================
// PEDIDO: "mejora el agua, para que ya no sea un bloque como tal y se comporte
// mas como agua de la realidad".
//
// Para el jugador el agua era un interruptor: tocar una casilla con agua lo
// ponia a nadar, fuese un charco o el mar. Aqui se comprueba que ahora cuenta
// CUANTA agua le cubre: un charco no hace nada, con agua a la rodilla vadea,
// con agua por encima del pecho nada, flota en su linea de flotacion y la
// corriente lo arrastra.

#include <doctest/doctest.h>
#include "FuenteMotor.h"   // el motor ya no es solo main.cpp (2026-12-23)

#include <cmath>
#include <fstream>
#include <iterator>
#include <string>

#include "player/PhysicsSystem.h"

namespace {

using namespace PlayerSys;

// Suelo macizo en y < 10. Agua desde y = 10: `hondo` casillas enteras y, encima,
// una mas llena solo hasta `resto` (0 = no la hay).
struct Charca : IWorldQuery {
    int hondo = 0;
    float resto = 0.0f;
    float flujoX = 0.0f;
    bool isSolid(int, int y, int) const override { return y < 10; }
    bool isLiquid(int x, int y, int z) const override { return liquidLevel(x, y, z) > 0.0f; }
    bool isClimbable(int, int, int) const override { return false; }
    float liquidLevel(int, int y, int) const override {
        if (y < 10) return 0.0f;
        if (y < 10 + hondo) return 1.0f;
        if (y == 10 + hondo) return resto;
        return 0.0f;
    }
    bool liquidFlow(int, int, int, float& vx, float& vz) const override {
        vx = flujoX; vz = 0.0f;
        return flujoX != 0.0f;
    }
};

struct Prueba {
    Charca w;
    MovementConfig cfg;
    PhysicsSystem fis{ &w, &cfg };
    MovementState s;
    Prueba(int hondo, float resto, float y = 10.0f) {
        w.hondo = hondo; w.resto = resto;
        s.position = MoveVec3(0.5f, y, 0.5f);
    }
    void pasos(int n, const InputCommand& in = InputCommand{}) {
        for (int i = 0; i < n; ++i) fis.fixedUpdate(s, in, 1.0f / 120.0f);
    }
    float recorrido() const {
        const float dx = s.position.x - 0.5f, dz = s.position.z - 0.5f;
        return std::sqrt(dx * dx + dz * dz);
    }
};

std::string leerFuente(const char* rel) {
#ifdef RAIZ_PROYECTO
    std::string r = RAIZ_PROYECTO;
    if (!r.empty() && r.back() != '/' && r.back() != '\\') r += '/';
    std::ifstream f(r + rel, std::ios::binary);
    if (!f) return {};
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
#else
    (void)rel;
    return {};
#endif
}

}  // namespace

TEST_CASE("Agua real: un charco no pone a nadar, ni frena") {
    Prueba seco(0, 0.0f), charco(0, 0.10f);
    InputCommand anda;
    anda.moveForward = 1.0f;
    seco.pasos(240, anda);
    charco.pasos(240, anda);
    CHECK(charco.s.inmersion < 0.08f);
    CHECK(charco.s.inmersion > 0.0f);
    CHECK_FALSE(charco.s.isInWater);
    CHECK_FALSE(charco.s.vadeando);
    CHECK(charco.s.onGround);
    CHECK(seco.recorrido() > 3.0f);
    CHECK(charco.recorrido() == doctest::Approx(seco.recorrido()).epsilon(0.001));
}

TEST_CASE("Agua real: con agua a la rodilla se vadea -- mas despacio y saltando menos") {
    Prueba seco(0, 0.0f), rodilla(0, 0.60f), cintura(1, 0.0f);
    InputCommand anda;
    anda.moveForward = 1.0f;
    seco.pasos(240, anda);
    rodilla.pasos(240, anda);
    cintura.pasos(240, anda);
    // 0.6 de agua sobre 1.8 de alto: un tercio del cuerpo.
    CHECK(rodilla.s.inmersion == doctest::Approx(0.6f / 1.8f).epsilon(0.02));
    CHECK(rodilla.s.vadeando);
    CHECK_FALSE(rodilla.s.isInWater);
    CHECK(rodilla.s.onGround);                                  // hace pie: no flota
    CHECK(rodilla.recorrido() < seco.recorrido() * 0.85f);
    CHECK(rodilla.recorrido() > seco.recorrido() * 0.50f);
    // Un bloque entero de agua (a la cintura) sigue siendo vadear, y frena mas.
    CHECK(cintura.s.vadeando);
    CHECK(cintura.recorrido() < rodilla.recorrido());

    // El salto: en seco llega mas alto que con agua a la cintura.
    auto alturaDeSalto = [](int hondo, float resto) {
        Prueba p(hondo, resto);
        p.pasos(30);
        InputCommand salta;
        salta.jump = true;
        float tope = p.s.position.y;
        p.s.timeSinceJumpPressed = 0.0f;       // la pulsacion (el motor la lleva por frame)
        p.pasos(1, salta);
        for (int i = 0; i < 200; ++i) { p.pasos(1); tope = std::max(tope, p.s.position.y); }
        return tope - 10.0f;
    };
    const float enSeco = alturaDeSalto(0, 0.0f), enAgua = alturaDeSalto(1, 0.0f);
    CHECK(enSeco > 1.0f);
    CHECK(enAgua < enSeco * 0.8f);
    CHECK(enAgua > 0.2f);
}

TEST_CASE("Agua real: en agua honda se nada y se flota con la cabeza fuera") {
    // Seis de fondo; se le suelta bien hundido y quieto.
    Prueba p(6, 0.0f, 11.0f);
    p.pasos(1);
    CHECK(p.s.inmersion == doctest::Approx(1.0f));
    CHECK(p.s.isInWater);
    CHECK_FALSE(p.s.vadeando);
    p.pasos(120 * 25);
    // Sube hasta su linea de flotacion y ahi se queda: ni se hunde ni sale.
    CHECK(p.s.isInWater);
    CHECK(p.s.inmersion == doctest::Approx(p.cfg.floatLine).epsilon(0.04));
    CHECK(std::fabs(p.s.velocity.y) < 0.05f);
    CHECK_FALSE(p.s.onGround);
    const float cabeza = p.s.position.y + p.cfg.height;
    CHECK(cabeza > 16.0f);                                      // asoma por encima de la superficie (y = 16)
    // Y desde arriba, igual: cae al agua, se hunde un poco y vuelve a la misma linea.
    Prueba q(6, 0.0f, 19.0f);
    q.pasos(120 * 25);
    CHECK(q.s.inmersion == doctest::Approx(p.s.inmersion).epsilon(0.03));
    // Agacharse es bucear: se hunde.
    InputCommand bucea;
    bucea.crouch = true;
    const float antes = p.s.position.y;
    p.pasos(240, bucea);
    CHECK(p.s.position.y < antes - 0.5f);
}

TEST_CASE("Agua real: la corriente arrastra, mas cuanto mas hundido se va") {
    Prueba tobillo(0, 0.25f), cintura(1, 0.0f), nadando(6, 0.0f, 14.0f), seco(0, 0.0f);
    for (Prueba* p : { &tobillo, &cintura, &nadando, &seco }) {
        p->w.flujoX = 1.3f;
        p->pasos(120 * 4);
    }
    const float dT = tobillo.s.position.x - 0.5f, dC = cintura.s.position.x - 0.5f, dN = nadando.s.position.x - 0.5f;
    CHECK(seco.s.position.x == doctest::Approx(0.5f));          // sin agua no hay corriente que valga
    CHECK(dT > 0.2f);
    CHECK(dC > dT * 1.5f);
    CHECK(dN > dC);
    CHECK(dN < 1.3f * 4.0f);                                    // nunca mas deprisa que el rio
    // Y en el agua quieta nadie se mueve solo.
    Prueba quieta(1, 0.0f);
    quieta.pasos(120 * 4);
    CHECK(quieta.recorrido() < 0.001f);
}

TEST_CASE("Agua real: el motor le da al jugador el nivel y la corriente de verdad") {
    const std::string m = FuenteMotor::con(leerFuente);
    const std::string a = leerFuente("src/player/EngineAdapter.h");
    REQUIRE_FALSE(m.empty());
    REQUIRE_FALSE(a.empty());
    CHECK(m.find("g_worldQuery->setLiquidProviders(&nivelDeLiquidoMundo, &corrienteDeLiquidoMundo);") != std::string::npos);
    const size_t fn = m.find("float nivelDeLiquidoMundo(World* w, int x, int y, int z) {");   // ya no es static: main.cpp la registra desde otro modulo (2026-12-23)
    REQUIRE(fn != std::string::npos);
    const std::string cuerpo = m.substr(fn, 1100);
    CHECK(cuerpo.find("Compuesto::Agua::alturaVisual(b)") != std::string::npos);     // una lamina es una lamina
    CHECK(cuerpo.find("Oleaje::altura(") != std::string::npos);                       // y la ola lo mece
    // Toda el agua cuenta, no solo el bloque de agua de los mundos viejos.
    CHECK(cuerpo.find("esAguaCualquiera(b)") != std::string::npos);
    CHECK(a.find("if (nivelFn) return nivelFn(world, x, y, z) > 0.0f;") != std::string::npos);
}
