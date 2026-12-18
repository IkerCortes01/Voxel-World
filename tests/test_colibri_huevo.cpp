// ============================================================================
// LOS HUEVOS DE SPAWN DE LOS COLIBRIES (el generador del creativo)
// ============================================================================
// PEDIDO (2026-12-17): "anade el generador de colibri". Como el huevo del
// pecari: un item del creativo POR ESPECIE (garganta rubi, pico ancho, berilo)
// que no se coloca: al usarlo suelta un colibri de esa especie delante del
// jugador (Colibries::Mundo::soltar), con el sexo al azar de su tabla, sin
// pasar de MAX_VIVOS, y que la IA trata como a uno normal.

#include <doctest/doctest.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include "BlockType.h"
#include "CatalogoCreativo.h"
#include "ui/NombreItem.h"
#include "fauna/Colibri.h"
#include "fauna/ColibriGargantaRubi.h"
#include "fauna/ColibriPicoAncho.h"
#include "fauna/ColibriBerilo.h"

namespace C = Colibries;

namespace {
std::string raizH() {
    std::string r;
#ifdef RAIZ_PROYECTO
    r = RAIZ_PROYECTO;
    if (!r.empty() && r.back() != '/' && r.back() != '\\') r += '/';
#endif
    return r;
}
std::string leerH(const std::string& ruta) {
    std::ifstream f(ruta, std::ios::binary);
    std::stringstream ss; ss << f.rdbuf();
    return ss.str();
}
// Un llano sin flores ni arboles: suelo en y = 0.
struct Llano : C::IMundo {
    BlockType bloque(int, int y, int) const override { return y <= 0 ? BLOCK_GRASS : BLOCK_AIR; }
    int sueloEn(int, int) const override { return 0; }
    bool cargado(int, int) const override { return true; }
};
const BlockType HUEVOS[3] = { BLOCK_HUEVO_COLIBRI_GARGANTA_RUBI, BLOCK_HUEVO_COLIBRI_PICO_ANCHO, BLOCK_HUEVO_COLIBRI_BERILO };
} // namespace

TEST_CASE("Huevo de colibri: ids nuevos al FINAL del enum, sin mover nada") {
    // Los mundos guardados guardan estos numeros: van detras del ultimo que
    // habia (el granizo de nivel 7) y el tope los cubre.
    // (Los comentarios "// 329-335" del enum se quedaron viejos: el granizo
    // de nivel 7 es el 433 y estos, el 434, 435 y 436.)
    CHECK((int)BLOCK_GRANIZO_L7 == 433);
    CHECK((int)BLOCK_HUEVO_COLIBRI_GARGANTA_RUBI == (int)BLOCK_GRANIZO_L7 + 1);
    CHECK((int)BLOCK_HUEVO_COLIBRI_PICO_ANCHO == (int)BLOCK_GRANIZO_L7 + 2);
    CHECK((int)BLOCK_HUEVO_COLIBRI_BERILO == (int)BLOCK_GRANIZO_L7 + 3);
    CHECK((int)BLOCK_TYPE_MAX == (int)BLOCK_HUEVO_COLIBRI_BERILO);
    CHECK((int)BLOCK_HUEVO_PECARI == 286);                    // el del pecari no se movio
    // Fuera del bucle automatico del creativo: entran UNA vez, a mano.
    for (BlockType h : HUEVOS) CHECK((int)h > (int)BLOCK_LAST_PLACEABLE);
}

TEST_CASE("Huevo de colibri: es huevo de spawn, de VARIOS, con nombre y su especie") {
    for (BlockType h : HUEVOS) {
        INFO((int)h);
        CHECK(esHuevoDeSpawn(h));
        CHECK(esHuevoDeColibri(h));
        CHECK(Catalogo::seccionDe(h) == Catalogo::VARIOS);    // junto al del pecari
        const char* n = NombreItem::nombreDeItem(h);
        REQUIRE(n != nullptr);
        CHECK(std::strncmp(n, "HUEVO DE COLIBRI ", 17) == 0);  // el estilo del "HUEVO DE PECARI"
        // Su especie existe en la tabla y es la que dice.
        const int e = C::buscarEspecie(especieDeHuevoColibri(h));
        REQUIRE(e > 0);
        CHECK(std::strcmp(C::especieDe(e).id, especieDeHuevoColibri(h)) == 0);
    }
    CHECK_FALSE(esHuevoDeColibri(BLOCK_HUEVO_PECARI));
    CHECK(especieDeHuevoColibri(BLOCK_HUEVO_PECARI) == nullptr);
    CHECK(C::buscarEspecie(especieDeHuevoColibri(BLOCK_HUEVO_COLIBRI_GARGANTA_RUBI)) == C::ID_GARGANTA_RUBI);
    CHECK(C::buscarEspecie(especieDeHuevoColibri(BLOCK_HUEVO_COLIBRI_PICO_ANCHO)) == C::ID_PICO_ANCHO);
    CHECK(C::buscarEspecie(especieDeHuevoColibri(BLOCK_HUEVO_COLIBRI_BERILO)) == C::ID_BERILO);
    // Tres nombres distintos.
    CHECK(std::strcmp(NombreItem::nombreDeItem(HUEVOS[0]), NombreItem::nombreDeItem(HUEVOS[1])) != 0);
    CHECK(std::strcmp(NombreItem::nombreDeItem(HUEVOS[1]), NombreItem::nombreDeItem(HUEVOS[2])) != 0);
}

TEST_CASE("Huevo de colibri: soltar pone uno de esa especie donde se pide, cerniendo") {
    Llano ll;
    for (int e : { C::ID_GARGANTA_RUBI, C::ID_PICO_ANCHO, C::ID_BERILO }) {
        C::Mundo m;
        const int i = m.soltar(ll, e, 10.5f, 2.5f, 12.5f, 0.7f, 8.5f, 12.5f);
        REQUIRE(i == 0);
        const C::Ave& a = m.aves[0];
        CHECK((int)a.especie == e);
        CHECK(a.x == doctest::Approx(10.5f));
        CHECK(a.y == doctest::Approx(2.5f));
        CHECK(a.z == doctest::Approx(12.5f));
        CHECK(a.yaw == doctest::Approx(0.7f));
        CHECK(a.estado == C::ESTACIONARIO);
        CHECK(a.vivo);
        CHECK(a.ident > 0);
        // Su posadero, en el llano sin nada: a metro y medio sobre el suelo, unos
        // 5 bloques MAS ALLA en la linea jugador->ave (aqui, hacia +X).
        CHECK(a.percheX > 12.0f);
        CHECK(a.percheX < 20.0f);
        CHECK(a.calma > 0.0f);
        CHECK(a.percheY > 0.5f);
    }
    // Especies que no existen: nada.
    C::Mundo m;
    CHECK(m.soltar(ll, 0, 1, 2, 1, 0, 0, 0) == -1);        // el generico (0) no tiene huevo
    CHECK(m.soltar(ll, 999, 1, 2, 1, 0, 0, 0) == -1);
    CHECK(m.aves.empty());
}

TEST_CASE("Huevo de colibri: el sexo sale de la fraccionMachos de la especie") {
    Llano ll;
    for (int e : { C::ID_GARGANTA_RUBI, C::ID_PICO_ANCHO, C::ID_BERILO }) {
        C::Mundo m;
        int machos = 0, total = 0;
        for (int k = 0; k < 400; ++k) {
            if ((int)m.aves.size() >= C::MAX_VIVOS) m.aves.clear();
            const int i = m.soltar(ll, e, 1.5f, 2.5f, 1.5f, 0.0f, 0.0f, 0.0f);
            REQUIRE(i >= 0);
            machos += m.aves[(size_t)i].macho ? 1 : 0;
            ++total;
        }
        const float f = (float)machos / (float)total;
        INFO(e << ": " << f);
        CHECK(std::fabs(f - C::especieDe(e).fraccionMachos) < 0.1f);
    }
}

TEST_CASE("Huevo de colibri: no pasa de MAX_VIVOS") {
    Llano ll;
    C::Mundo m;
    for (int k = 0; k < C::MAX_VIVOS; ++k) CHECK(m.soltar(ll, C::ID_BERILO, 1.5f + k, 2.5f, 1.5f, 0.0f, 0.0f, 0.0f) == k);
    CHECK(m.soltar(ll, C::ID_BERILO, 1.5f, 2.5f, 1.5f, 0.0f, 0.0f, 0.0f) == -1);
    CHECK((int)m.aves.size() == C::MAX_VIVOS);
}

TEST_CASE("Huevo de colibri: sin flores no desaparece; cierne, se posa y sigue su IA") {
    // La regla "sin flor no hay colibri" es del generador natural. A uno soltado
    // a mano en un llano sin flores no lo retira nada: tras un minuto de juego
    // sigue vivo, ya dejo de cernir y anda con su IA (posado, explorando o de
    // caza), cerca de donde lo soltaron.
    Llano ll;
    for (int e : { C::ID_GARGANTA_RUBI, C::ID_PICO_ANCHO, C::ID_BERILO }) {
        C::Mundo m;
                // Soltado a 2 bloques del jugador (como en el juego), que se queda ahi.
        REQUIRE(m.soltar(ll, e, 20.5f, 3.0f, 20.5f, 0.0f, 22.0f, 22.0f) == 0);
        bool dejoDeCernir = false, huyoPronto = false;
        int huidas = 0; C::Estado antes = C::ESTACIONARIO;
        for (int i = 0; i < 60 * 60; ++i) {
            m.actualizar(1.0f / 60.0f, ll, 12.0f, 22.0f, 2.0f, 22.0f);   // de dia, el jugador al lado
            REQUIRE(m.aves.size() == 1);
            const C::Estado e2 = m.aves[0].estado;
            if (e2 != C::ESTACIONARIO) dejoDeCernir = true;
            if (e2 == C::HUIDA && i < 60) huyoPronto = true;      // la calma: cierne sin huir
            if (e2 == C::HUIDA && antes != C::HUIDA) ++huidas;
            antes = e2;
        }
        INFO(e << " huidas " << huidas << " estado final " << (int)m.aves[0].estado);
        CHECK(dejoDeCernir);
        CHECK_FALSE(huyoPronto);
        // No se queda huyendo y volviendo sin fin: su posadero esta lejos del jugador.
        CHECK(huidas <= 2);
        CHECK(m.aves[0].estado != C::HUIDA);
        const C::Ave& a = m.aves[0];
        CHECK(std::fabs(a.x - 20.5f) < 30.0f);
        CHECK(std::fabs(a.z - 20.5f) < 30.0f);
        CHECK(a.y > 0.0f);                       // no atraviesa el suelo
    }
}

TEST_CASE("Huevo de colibri: el juego los pone en el creativo, no los coloca y los suelta") {
    const std::string raiz = raizH();
    REQUIRE_FALSE(raiz.empty());
    const std::string src = leerH(raiz + "src/main.cpp");
    REQUIRE_FALSE(src.empty());
    for (const char* h : { "BLOCK_HUEVO_COLIBRI_GARGANTA_RUBI", "BLOCK_HUEVO_COLIBRI_PICO_ANCHO", "BLOCK_HUEVO_COLIBRI_BERILO" }) {
        INFO(h);
        CHECK(src.find(std::string("ponerEnCreativo(") + h + ")") != std::string::npos);
        CHECK(src.find(std::string("case ") + h + ":") != std::string::npos);   // isPlaceableItem: false
    }
    CHECK(src.find("colibries.soltar(") != std::string::npos);
    CHECK(src.find("dibujarIconoColibri(") != std::string::npos);
    // El del colibri va ANTES del del pecari (que sale si no hay pecaries).
    const size_t c = src.find("if (esHuevoDeColibri(selectedBlock))");
    const size_t p = src.find("if (esHuevoDeSpawn(selectedBlock))");
    REQUIRE(c != std::string::npos);
    REQUIRE(p != std::string::npos);
    CHECK(c < p);
}
