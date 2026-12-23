// ============================================================================
// ⭐ NADAR Y SUMERGIRSE
// ============================================================================
// PEDIDO: "has nuevas funciones al jugador, que seran nadar,sumerguirse etc,
// al meterse a nadar en el agua, pero solo se activara cuando este el jugador
// en agua de 2 bloques minimo, no 1".
//
// Se prueba la fisica de verdad (player/PhysicsSystem.h) en charcas de prueba:
// con 1 bloque (o bloque y medio) se vadea, agachado tambien; con 2 se nada,
// se flota, se bucea hacia donde se mira, se nada rapido y se sale por la
// orilla saltando contra ella.

#include <doctest/doctest.h>

#include <cmath>

#include "player/PhysicsSystem.h"

namespace {

using namespace PlayerSys;

// Suelo macizo en y < 10. Agua desde y = 10: `hondo` casillas enteras y, encima,
// una mas llena solo hasta `resto`. Con `orilla`, desde x >= 3 hay tierra hasta
// la superficie (su techo en y = 10 + hondo).
struct Poza : IWorldQuery {
    int hondo = 0;
    float resto = 0.0f;
    bool orilla = false;
    bool tierra(int x, int y) const { return y < 10 || (orilla && x >= 3 && y < 10 + hondo); }
    bool isSolid(int x, int y, int) const override { return tierra(x, y); }
    bool isLiquid(int x, int y, int z) const override { return liquidLevel(x, y, z) > 0.0f; }
    bool isClimbable(int, int, int) const override { return false; }
    float liquidLevel(int x, int y, int) const override {
        if (tierra(x, y) || y < 10) return 0.0f;
        if (y < 10 + hondo) return 1.0f;
        if (y == 10 + hondo) return resto;
        return 0.0f;
    }
    bool liquidFlow(int, int, int, float& vx, float& vz) const override { vx = vz = 0.0f; return false; }
};

struct Prueba {
    Poza w;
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
};

}  // namespace

TEST_CASE("Nado: con 1 bloque de agua no se nada, ni agachado ni tumbado; se vadea") {
    Prueba p(1, 0.0f);
    p.pasos(240);
    CHECK_FALSE(p.s.isInWater);
    CHECK(p.s.vadeando);
    CHECK(p.s.profundidad == doctest::Approx(1.0f));
    // Agachado la caja es mas baja y el agua le cubre mas de lo que hacia
    // nadar antes (1 / 1,5): ahora sigue vadeando, porque la poza es de 1.
    InputCommand agacha;
    agacha.crouch = true;
    p.pasos(240, agacha);
    CHECK(p.s.isCrouching);
    CHECK(p.s.inmersion >= p.cfg.swimEnter);
    CHECK_FALSE(p.s.isInWater);
    CHECK(p.s.onGround);
}

TEST_CASE("Nado: bloque y medio de agua tampoco: hace pie, aunque le llegue al cuello") {
    Prueba p(1, 0.5f);
    InputCommand anda;
    anda.moveForward = 1.0f;
    p.pasos(240, anda);
    CHECK(p.s.inmersion > p.cfg.swimEnter);          // antes, con esto ya nadaba
    CHECK_FALSE(p.s.isInWater);
    CHECK(p.s.vadeando);
    CHECK(p.s.onGround);
}

TEST_CASE("Nado: con 2 bloques si se nada, y quieto flota con la cabeza fuera") {
    Prueba p(2, 0.0f);
    p.pasos(120 * 15);
    CHECK(p.s.isInWater);
    CHECK_FALSE(p.s.vadeando);
    CHECK_FALSE(p.s.onGround);
    CHECK(p.s.profundidad == doctest::Approx(2.0f));
    CHECK(p.s.inmersion == doctest::Approx(p.cfg.floatLine).epsilon(0.05));
    CHECK_FALSE(p.s.isSubmerged);                     // la cabeza fuera: respira
    // Y una poza de 2 con la de arriba casi llena (1,8) tambien es de nadar.
    Prueba q(1, 0.8f);
    q.pasos(120 * 15);
    CHECK(q.s.isInWater);
}

TEST_CASE("Nado: sumergirse con SHIFT, subir con el salto, y bucear hacia donde se mira") {
    Prueba p(10, 0.0f, 18.3f);                         // superficie en y = 20: flotando
    p.pasos(120 * 10);
    REQUIRE(p.s.isInWater);
    const float flota = p.s.position.y;
    InputCommand baja;
    baja.crouch = true;
    p.pasos(120 * 2, baja);
    CHECK(p.s.position.y < flota - 2.0f);
    CHECK(p.s.isSubmerged);
    // Bajo el agua, avanzando: hacia abajo si mira abajo...
    InputCommand avanza;                               // nadando: doble toque de W
    avanza.moveForward = 1.0f;
    avanza.sprint = true;
    p.s.pitch = -45.0f;
    float y0 = p.s.position.y;
    p.pasos(60, avanza);
    CHECK(p.s.position.y < y0 - 0.4f);
    // ...recto si mira al frente (mantiene la profundidad: control fino)...
    p.s.pitch = 0.0f;
    p.pasos(30, avanza);
    y0 = p.s.position.y;
    p.pasos(120, avanza);
    CHECK(std::fabs(p.s.position.y - y0) < 0.25f);
    // ...y hacia arriba si mira arriba.
    p.s.pitch = 50.0f;
    y0 = p.s.position.y;
    p.pasos(60, avanza);
    CHECK(p.s.position.y > y0 + 0.4f);
    // El salto sube a la superficie.
    p.s.pitch = 0.0f;
    InputCommand sube;
    sube.jump = true;
    p.pasos(120 * 4, sube);
    CHECK_FALSE(p.s.isSubmerged);
}

TEST_CASE("Nado: en la superficie, chapoteando, mirar abajo no lo hunde; nadando, si (y mirando arriba vuelve a salir)") {
    Prueba p(10, 0.0f, 18.3f);                         // superficie en y = 20: flotando
    p.pasos(120 * 10);
    const float flota = p.s.position.y;
    InputCommand avanza;
    avanza.moveForward = 1.0f;
    p.s.pitch = -30.0f;
    for (int i = 0; i < 4 * 120; ++i) {
        p.pasos(1, avanza);
        REQUIRE(p.s.position.y > flota - 0.15f);       // (los ojos van a ras: la linea de flotacion)
    }
    // ⭐ 2026-12-22, PEDIDO: "si presionas W dos veces, empiezas a nadar [...] y si
    // miras abajo te hundes y si miras arriba subes a la superficie".
    avanza.sprint = true;                              // nadando: mirando abajo, se mete
    p.pasos(120 * 3, avanza);
    CHECK(p.s.isSwimming);
    CHECK(p.s.inmersion > 0.999f);
    CHECK(p.s.position.y < flota - 1.5f);
    const float hondo = p.s.position.y;
    p.s.pitch = 50.0f;                                 // mirando arriba, sube...
    p.pasos(120 * 2, avanza);
    CHECK(p.s.position.y > hondo + 1.0f);
    p.pasos(120 * 4, avanza);                          // ...y la flotacion lo deja en la superficie
    CHECK(p.s.position.y > flota - 0.4f);
    CHECK(p.s.inmersion < 0.999f);
}

TEST_CASE("Nado: con doble toque de W se nada; sin el, chapotea a flote y despacio") {
    // PEDIDO: "cambia que para nadar tienes presionar 2 veces W como correr y
    // empieza a nadar". El doble toque llega a la fisica como cmd.sprint (ver
    // InputManager): el mismo que hace correr en tierra.
    auto recorrido = [](bool dobleToque, bool* nadaba) {
        Prueba p(4, 0.0f, 11.0f);
        p.pasos(120 * 6);
        InputCommand in;
        in.moveForward = 1.0f;
        in.sprint = dobleToque;
        const float z0 = p.s.position.z;
        p.pasos(120 * 3, in);
        *nadaba = p.s.isSwimming;
        CHECK(p.s.isInWater);
        CHECK_FALSE(p.s.isSubmerged);                  // nadando o chapoteando, a flote
        return std::fabs(p.s.position.z - z0);
    };
    bool nadaA = true, nadaB = false;
    const float chapotea = recorrido(false, &nadaA), nada = recorrido(true, &nadaB);
    CHECK_FALSE(nadaA);
    CHECK(nadaB);
    CHECK(chapotea > 2.5f);
    CHECK(chapotea < 4.0f);
    CHECK(nada > 5.5f);
    CHECK(nada > chapotea * 1.6f);
    // Soltar W deja de nadar, y sigue un poco (el agua frena, no para en seco).
    Prueba p(4, 0.0f, 11.0f);
    p.pasos(120 * 6);
    InputCommand in;
    in.moveForward = 1.0f;
    in.sprint = true;
    p.pasos(120 * 2, in);
    CHECK(p.s.isSwimming);
    p.pasos(1);
    CHECK_FALSE(p.s.isSwimming);
    const float z0 = p.s.position.z;
    p.pasos(120);
    const float sigue = std::fabs(p.s.position.z - z0);
    CHECK(sigue > 0.15f);
    CHECK(sigue < 1.0f);
}

TEST_CASE("Nado: se sale por la orilla saltando contra ella") {
    Prueba p(6, 0.0f, 13.0f);                          // superficie en y = 16
    p.w.orilla = true;                                  // tierra en x >= 3, a ras del agua
    p.s.yaw = 270.0f;                                   // mirando a +X (ver getForwardXZ)
    p.pasos(120 * 8);
    REQUIRE(p.s.isInWater);
    InputCommand sale;
    sale.moveForward = 1.0f;
    sale.jump = true;
    bool fuera = false;
    for (int i = 0; i < 120 * 4 && !fuera; ++i) {
        p.pasos(1, sale);
        fuera = p.s.onGround && p.s.position.y >= 16.0f - 0.01f && p.s.position.x > 3.0f;
    }
    CHECK(fuera);
    CHECK_FALSE(p.s.isInWater);
}

TEST_CASE("Nado: el doble toque en agua de 1 bloque no nada: corre vadeando") {
    Prueba p(1, 0.0f);
    InputCommand in;
    in.moveForward = 1.0f;
    in.sprint = true;
    p.pasos(240, in);
    CHECK_FALSE(p.s.isInWater);
    CHECK_FALSE(p.s.isSwimming);
    CHECK(p.s.isSprinting);
    CHECK(p.s.vadeando);
    // Y agotado (sin energia) tampoco nada en agua honda: chapotea.
    Prueba q(4, 0.0f, 11.0f);
    q.pasos(120 * 6);
    q.s.sinEnergia = true;
    q.pasos(60, in);
    CHECK(q.s.isInWater);
    CHECK_FALSE(q.s.isSwimming);
}
