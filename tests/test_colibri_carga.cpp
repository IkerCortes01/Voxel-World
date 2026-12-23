// ============================================================================
// ⭐ FPS (2026-12-22): LA CARGA DE LOS COLIBRIES EN SEGUNDO PLANO
// ============================================================================
// PEDIDO: "mejora la calidad, fps". MEDIDO antes: 167-674 ms de tiron la
// primera vez que aparecia un colibri (todo se cargaba en el dibujo). Ahora
// fauna/ColibriCarga.h lo lee en un hilo de fondo. Estos tests comprueban:
//   * que la carga separada da EXACTAMENTE lo mismo que la de antes (mallas,
//     rigs, alas, nido) y pide los atlas correctos;
//   * que el hilo no bloquea (listo/datos al momento), respeta la prioridad y
//     se puede parar a mitad.
// ============================================================================
#include <doctest/doctest.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <mutex>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <string>
#include <thread>
#include <vector>
#include "fauna/Colibri.h"
#include "fauna/ColibriAnim.h"
#include "fauna/ColibriGargantaRubi.h"
#include "fauna/ColibriPicoAncho.h"
#include "fauna/ColibriBerilo.h"
#include "fauna/ColibriCarga.h"

namespace C = Colibries;

namespace {
std::string raizC() {
    std::string r;
#ifdef RAIZ_PROYECTO
    r = RAIZ_PROYECTO;
    if (!r.empty() && r.back() != '/' && r.back() != '\\') r += '/';
#endif
    return r;
}
std::string baseDe(int id) { return raizC() + "resourcepacks/Modelos/Animales/" + C::especieDe(id).carpeta + "/"; }

// Un decodificador falso: apunta la ruta y da una imagen de 2x2.
struct DecodFalso {
    std::vector<std::string>* rutas;
    bool operator()(const std::string& ruta, C::ImagenRGBA& im) const {
        rutas->push_back(ruta);
        im.w = 2; im.h = 2; im.px.assign(16, 200);
        return std::filesystem::exists(ruta);
    }
};
bool igualesF(const std::vector<float>& a, const std::vector<float>& b) { return a == b; }
} // namespace

TEST_CASE("ColibriCarga: la carga aparte da lo mismo que la de antes en el dibujo (las 4 especies)") {
    for (int id = 0; id < C::numEspecies(); ++id) {
        const C::Especie& E = C::especieDe(id);
        const std::string nombreId = E.id;
        CAPTURE(nombreId);
        const std::string base = baseDe(id);
        if (!std::filesystem::exists(base + E.mallas[C::P_PERCHADO])) { MESSAGE("sin modelo: ", base); continue; }
        std::vector<std::string> rutas;
        C::DatosEspecie D;
        C::cargarDatosEspecie(E, base, DecodFalso{ &rutas }, D);
        REQUIRE(D.mallasOk);
        // Los atlas: el del macho y, si es otro archivo, el de la hembra.
        REQUIRE(!rutas.empty());
        CHECK(rutas[0] == base + E.macho.atlas);
        const bool mismo = std::string(E.macho.atlas) == E.hembra.atlas;
        CHECK(D.mismoAtlas == mismo);
        CHECK(rutas.size() == (mismo ? 1u : 2u));
        if (!mismo) CHECK(rutas[1] == base + E.hembra.atlas);
        CHECK(D.atlas[0].ok());
        // La secuencia de antes, a mano (main.cpp, `preparar`, hasta 2026-12-21).
        C::Malla M[C::N_POSES];
        C::Rig R[C::N_POSES];
        for (int i = 0; i < C::N_POSES; ++i) REQUIRE(C::cargarObj(base + E.mallas[i], M[i]));
        C::Islas islas;
        bool hayIslas = false;
        for (const auto& fe : std::filesystem::directory_iterator(base)) {
            const std::string nom = fe.path().filename().string();
            if (nom.size() > 11 && nom.compare(nom.size() - 11, 11, "_atlas.json") == 0 &&
                C::cargarIslas(fe.path().string(), islas)) { hayIslas = true; break; }
        }
        CHECK(D.hayIslas == hayIslas);
        for (int i = 0; i < C::N_POSES; ++i) C::construirRig(M[i], hayIslas ? &islas : nullptr, R[i]);
        C::ajustarHombros(R, E.anim);
        for (int i = 0; i < C::N_POSES; ++i) {
            CAPTURE(i);
            CHECK(igualesF(D.mallas[i].v, M[i].v));
            CHECK(igualesF(D.mallas[i].n, M[i].n));
            CHECK(D.mallas[i].borron == M[i].borron);
            CHECK(D.rigs[i].pieza == R[i].pieza);
            CHECK(igualesF(D.rigs[i].base, R[i].base));
            CHECK(D.rigs[i].movSopa == R[i].movSopa);
            for (int l = 0; l < 2; ++l)
                for (int e = 0; e < 3; ++e) CHECK(D.rigs[i].hombro[l][e] == R[i].hombro[l][e]);
        }
        if (hayIslas) {
            bool alas = true;
            for (int l = 0; l < 2; ++l) {
                const C::CartaAla c = C::construirCarta(islas, l, E.anim.largoAlaM / C::LADO_BLOQUE_M);
                alas = alas && c.ok;
                CHECK(D.carta[l].ok == c.ok);
                for (int q = 0; q < 4; ++q) { CHECK(D.carta[l].a[q] == c.a[q]); CHECK(D.carta[l].u[q] == c.u[q]); }
            }
            CHECK(D.alas == alas);
        }
        if (E.mallaNido && *E.mallaNido) {
            C::Malla N;
            if (C::cargarObj(base + E.mallaNido, N)) {
                std::vector<uint8_t> tag; float hc[2][3];
                CHECK(D.huevosNido == (C::separarHuevos(N, tag, hc) == 2));
                CHECK(D.tagNido == tag);
            }
        }
        CHECK(D.medioAncho >= 0.0f);
        CHECK(D.msCpu >= 0.0);
        MESSAGE(nombreId, ": disco+CPU ", D.msCpu, " ms (sin decodificar PNG)");
    }
}

TEST_CASE("ColibriCarga: el hilo de fondo no bloquea, respeta la prioridad y termina") {
    std::atomic<int> hechas{ 0 };
    std::vector<int> orden;
    std::mutex mo;
    C::CargaEspecies carga;
    CHECK_FALSE(carga.iniciado());
    CHECK_FALSE(carga.listo(0));
    CHECK(carga.datos(0) == nullptr);
    const auto t0 = std::chrono::steady_clock::now();
    carga.iniciar({ 0, 1, 2, 3, 4 }, [&](int id, C::DatosEspecie& D) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        D.medioAncho = (float)id;
        { std::lock_guard<std::mutex> lk(mo); orden.push_back(id); }
        ++hechas;
    });
    CHECK(carga.iniciado());
    // Preguntar no espera (el trabajo tarda 100 ms por especie).
    const bool l4 = carga.listo(4);
    carga.priorizar(4);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    CHECK_FALSE(l4);
    CHECK(ms < 80.0);
    carga.esperarTodas();
    CHECK(hechas.load() == 5);
    for (int id = 0; id < 5; ++id) {
        REQUIRE(carga.listo(id));
        REQUIRE(carga.datos(id) != nullptr);
        CHECK(carga.datos(id)->medioAncho == (float)id);
    }
    // La 4 se pidio la primera mientras la 0 (o la 1) ya estaba en marcha:
    // sale antes que la 2 y la 3.
    REQUIRE(orden.size() == 5u);
    size_t p4 = 0, p2 = 0, p3 = 0;
    for (size_t i = 0; i < orden.size(); ++i) { if (orden[i] == 4) p4 = i; if (orden[i] == 2) p2 = i; if (orden[i] == 3) p3 = i; }
    CHECK(p4 < p2);
    CHECK(p4 < p3);
    // Iniciar otra vez no hace nada.
    carga.iniciar({ 0 }, [&](int, C::DatosEspecie&) { ++hechas; });
    carga.esperarTodas();
    CHECK(hechas.load() == 5);
    // Fuera de rango: ni lista ni datos.
    CHECK_FALSE(carga.listo(99));
    CHECK_FALSE(carga.listo(-1));
}

TEST_CASE("ColibriCarga: pararlo a mitad termina la que esta cargando y no empieza mas") {
    std::atomic<int> hechas{ 0 };
    {
        C::CargaEspecies carga;
        carga.iniciar({ 0, 1, 2, 3, 4, 5, 6, 7 }, [&](int, C::DatosEspecie&) {
            std::this_thread::sleep_for(std::chrono::milliseconds(30));
            ++hechas;
        });
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        carga.parar();
        CHECK(hechas.load() <= 2);
    }   // (y el destructor no se cuelga)
    CHECK(hechas.load() <= 2);
}

// ⭐ FPS (2026-12-22): el ave de lejos desde su VBO dibuja EXACTAMENTE los
// triangulos que dibujaba el glBegin de siempre (el filtro `oculto` de main:
// ni los marcados de borron ni los de las piezas ocultas), para las 4 especies,
// sus 4 poses y las 128 combinaciones de piezas ocultas.
TEST_CASE("ColibriCarga: el VBO del ave de lejos da los mismos triangulos que el dibujo de antes") {
    using Tri = std::array<float, 15>;
    int probadas = 0;
    for (int id = 0; id < C::numEspecies(); ++id) {
        const C::Especie& E = C::especieDe(id);
        const std::string nombreId = E.id;
        CAPTURE(nombreId);
        const std::string base = baseDe(id);
        if (!std::filesystem::exists(base + E.mallas[C::P_PERCHADO])) continue;
        std::vector<std::string> rutas;
        C::DatosEspecie D;
        C::cargarDatosEspecie(E, base, DecodFalso{ &rutas }, D);
        REQUIRE(D.mallasOk);
        for (int p = 0; p < C::N_POSES; ++p) {
            CAPTURE(p);
            const C::Malla& M = D.mallas[p];
            const C::Rig& RG = D.rigs[p];
            std::vector<float> buf;
            uint32_t ini[C::N_PIEZAS + 2] = {};
            REQUIRE(C::ordenarPorTramo(M, RG, buf, ini));
            const size_t nt = M.triangulos();
            CHECK(buf.size() == nt * 15);   // todos, una vez (con el borron, en su tramo)
            for (int k = 0; k <= C::N_PIEZAS; ++k) CHECK(ini[k] <= ini[k + 1]);
            for (int mascara = 0; mascara < (1 << C::N_PIEZAS); ++mascara) {
                bool ocultar[C::N_PIEZAS];
                for (int k = 0; k < C::N_PIEZAS; ++k) ocultar[k] = (mascara >> k) & 1;
                std::vector<Tri> antes, ahora;
                for (size_t t = 0; t < nt; ++t) {
                    const bool oculto = (!M.borron.empty() && M.borron[t]) || (t < RG.pieza.size() && ocultar[RG.pieza[t]]);
                    if (oculto) continue;
                    Tri q; std::copy(M.v.begin() + (ptrdiff_t)(t * 15), M.v.begin() + (ptrdiff_t)(t * 15 + 15), q.begin());
                    antes.push_back(q);
                }
                int llamadas = 0;
                C::tramosVisibles(ini, ocultar, [&](int primero, int cuantos) {
                    ++llamadas;
                    REQUIRE(cuantos % 3 == 0);
                    for (int v = primero; v < primero + cuantos; v += 3) {
                        Tri q; std::copy(buf.begin() + (ptrdiff_t)v * 5, buf.begin() + (ptrdiff_t)(v + 3) * 5, q.begin());
                        ahora.push_back(q);
                    }
                });
                std::sort(antes.begin(), antes.end());
                std::sort(ahora.begin(), ahora.end());
                CHECK(antes == ahora);
                CHECK(llamadas <= (C::N_PIEZAS + 1) / 2);   // como mucho una por grupo seguido
                ++probadas;
            }
        }
    }
    MESSAGE("combinaciones probadas: ", probadas);
    CHECK(probadas > 0);
}
