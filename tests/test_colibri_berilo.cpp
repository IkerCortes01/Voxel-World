// ============================================================================
// ⭐ EL COLIBRI BERILO (Saucerottia beryllina): SU FILA EN LA TABLA
// ============================================================================
// PEDIDO (2026-12-16): "ahora implementa este" -- la ficha del colibri berilo
// y su lamina de textura. Lo que fijan estos tests:
//   1. La FILA de la tabla dice lo que dicen la ficha y la literatura
//      (residente, anida aqui, mas territorial, generalista, dimorfismo leve).
//   2. DONDE APARECE: en su habitat (bosque, ocotales, laderas, matorral), en
//      cualquier estacion, de los dos sexos; nunca en playa, desierto ni picos.
//   3. LOS ARCHIVOS: las mallas cargan con Colibries::cargarObj con normales,
//      pesos de iridiscencia y el grupo "borron" en las de vuelo; los atlas
//      de macho y hembra existen, iguales de tamano y distintos.
//   4. main.cpp la incluye (el dibujo es el comun de la tabla).
// ============================================================================
#include "doctest/doctest.h"
#include "FuenteMotor.h"   // el motor ya no es solo main.cpp (2026-12-23)

#include "fauna/Colibri.h"
#include "fauna/ColibriGargantaRubi.h"
#include "fauna/ColibriBerilo.h"
#include "../AI simulator/Mamiferos/Colibris/BeriloModelo3D.h"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <string>

namespace C = Colibries;
namespace FB = Fauna::ColibriBerilo;

namespace {
std::string raizB() {
    std::string r;
#ifdef RAIZ_PROYECTO
    r = RAIZ_PROYECTO;
    if (!r.empty() && r.back() != '/' && r.back() != '\\') r += '/';
#endif
    return r;
}
std::string leerB(const std::string& relativo) {
    std::ifstream f(raizB() + relativo, std::ios::binary);
    if (!f.good()) return {};
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}
const std::string DIR_B = "resourcepacks/Modelos/Animales/ColibriBerilo/";

// Ancho y alto de un PNG, de su cabecera IHDR (sin decodificar).
bool tamPngB(const std::string& relativo, int& w, int& h) {
    const std::string d = leerB(relativo);
    if (d.size() < 24 || d.compare(1, 3, "PNG") != 0) return false;
    auto be = [&](size_t o) { return ((unsigned)(unsigned char)d[o] << 24) | ((unsigned)(unsigned char)d[o + 1] << 16) |
                                     ((unsigned)(unsigned char)d[o + 2] << 8) | (unsigned)(unsigned char)d[o + 3]; };
    w = (int)be(16); h = (int)be(20);
    return true;
}

// Pasto plano en y=10 con un prado de flores a 18-38 bloques del origen
// (donde mira el generador), y bioma fijo.
struct MundoB : C::IMundo {
    std::map<long long, BlockType> extra;
    int biomaFijo = -1;
    static long long clave(int x, int y, int z) { return ((long long)(x + 50000) << 40) ^ ((long long)(y + 512) << 20) ^ (long long)(z + 50000); }
    BlockType bloque(int x, int y, int z) const override {
        auto it = extra.find(clave(x, y, z));
        if (it != extra.end()) return it->second;
        return y <= 10 ? BLOCK_GRASS : BLOCK_AIR;
    }
    int sueloEn(int x, int z) const override {
        for (int y = 20; y > 0; --y) if (C::solido(bloque(x, y, z))) return y;
        return -1;
    }
    bool cargado(int, int) const override { return true; }
    int bioma(int, int) const override { return biomaFijo; }
    void prado(uint16_t especie) {
        for (int x = -40; x <= 40; x += 2)
            for (int z = -40; z <= 40; z += 2) {
                const int d2 = x * x + z * z;
                if (d2 >= 18 * 18 && d2 <= 38 * 38) extra[clave(x, 11, z)] = Compuesto::Flor::crear(especie, Compuesto::Flor::ABIERTA, 0);
            }
    }
};

struct Cuenta { int berilo = 0, rubi = 0, otros = 0, machos = 0, hembras = 0; };
Cuenta censo(float dia, int bioma) {
    // La poblacion sembrada de 12 mundos nuevos (2026-12-17: ya no hay generador
    // que aparezca y quite aves alrededor del jugador).
    MundoB m; m.biomaFijo = bioma; m.prado(Compuesto::Flor::DALIA);
    Cuenta c;
    for (int k = 0; k < 12; ++k) {
        C::Mundo w; w.diaDelAno = dia; w.rng = (0x9E3779B9u * (uint32_t)(k + 1)) | 1u;
        for (int i = 0; i < 150; ++i) w.actualizar(0.1f, m, 10.0f, 0.0f, 11.0f, 0.0f);
        for (const std::vector<C::Ave>* v : { &w.aves, &w.lejos })
            for (const C::Ave& a : *v) {
                if (a.especie == (uint8_t)C::ID_BERILO) { ++c.berilo; (a.macho ? c.machos : c.hembras)++; }
                else if (a.especie == (uint8_t)C::ID_GARGANTA_RUBI) ++c.rubi;
                else ++c.otros;
            }
    }
    return c;
}
} // namespace

TEST_CASE("Berilo: su fila en la tabla de especies") {
    REQUIRE(C::ID_BERILO > 0);
    CHECK(C::ID_BERILO != C::ID_GARGANTA_RUBI);
    CHECK(C::buscarEspecie("berilo") == C::ID_BERILO);
    const C::Especie& e = C::especieDe(C::ID_BERILO);
    const C::Especie& g = C::especieDe(0);
    CHECK(std::strcmp(e.cientifico, "Saucerottia beryllina") == 0);
    CHECK(std::strcmp(e.carpeta, "ColibriBerilo") == 0);
    // Residente en Mexico: no migra y AQUI anida (MEDIDO).
    CHECK_FALSE(e.migratoria);
    CHECK(e.anidaEnMexico);
    // "bastante territorial; ahuyenta con agresividad a otros colibries": mas
    // radio de territorio que el generico.
    CHECK(e.radioTerritorio > g.radioTerritorio);
    // Caza artropodos desde la percha (MEDIDO).
    CHECK(e.cazaPorMinuto > 0.0f);
    // Generalista de nectar: ninguna flor pesa distinto.
    for (int i = 0; i < Compuesto::Flor::N_ESPECIES; ++i) CHECK(e.preferenciaFlor[i] == doctest::Approx(1.0f));
    // "muy comun en Mexico": pesa mas que el generico al sortear.
    CHECK(e.abundancia > g.abundancia);
    // Aleteo imposible de dibujar: borron en la malla, y sombreado.
    CHECK(e.aleteo == C::Aleteo::BORRON);
    CHECK(e.sombreado);
    CHECK(e.aleteoRealMinHz > 0.0f);
    CHECK(e.aleteoRealMaxHz > e.aleteoRealMinHz);
    // Dimorfismo LEVE: atlas propio por sexo, la hembra algo menor (4,0 g
    // frente a 4,4 g) y con la garganta menos encendida.
    CHECK(std::strcmp(e.macho.atlas, e.hembra.atlas) != 0);
    CHECK(e.hembra.escala < e.macho.escala);
    CHECK(e.hembra.escala > 0.9f);
    CHECK(e.macho.gorguera.activa);
    CHECK(e.macho.gorguera.sol[1] > e.hembra.gorguera.sol[1]);
    CHECK(e.macho.gorguera.sol[1] > e.macho.gorguera.sol[0]);   // destello VERDE
    CHECK(e.macho.dorso.activa);
    CHECK(e.macho.dorso.sol[0] > e.macho.dorso.sol[2]);         // reflejo cobrizo
    CHECK(C::Berilo::MASA_HEMBRA_G < C::Berilo::MASA_MACHO_G);
    CHECK(C::Berilo::HUEVOS_POR_PUESTA == 2);
    // El modelo mide lo que dice la ficha (8-10 cm, 10-13 cm de envergadura).
    CHECK(FB::Externo::LARGO_TOTAL_M >= C::Berilo::LARGO_MIN_M);
    CHECK(FB::Externo::LARGO_TOTAL_M <= C::Berilo::LARGO_MAX_M);
    CHECK(FB::Externo::ENVERGADURA_MODELO_M >= C::Berilo::ENVERGADURA_MIN_M);
    CHECK(FB::Externo::ENVERGADURA_MODELO_M <= C::Berilo::ENVERGADURA_MAX_M);
}

TEST_CASE("Berilo: habitat por bioma (bits de la tabla)") {
    const C::Especie& e = C::especieDe(C::ID_BERILO);
    using namespace TerrainGen;
    for (int b : { BIOME_FOREST, BIOME_OCOTAL_MIXTO, BIOME_OCOTAL_CHINO, BIOME_OCOTAL_BLANCO, BIOME_MOUNTAINS, BIOME_PLAINS }) {
        CAPTURE(b); CHECK(C::habitatAdmite(e, b));
    }
    for (int b : { BIOME_BEACH, BIOME_DESERT, BIOME_OCEAN, BIOME_OCEAN_DEEP, BIOME_MOUNTAIN_PEAKS }) {
        CAPTURE(b); CHECK_FALSE(C::habitatAdmite(e, b));
    }
}

TEST_CASE("Berilo: aparece en su habitat todo el ano, de los dos sexos, y no en la playa") {
    // Bosque en invierno: berilos (y tambien otras especies).
    const Cuenta inv = censo(14.0f, TerrainGen::BIOME_FOREST);
    CHECK(inv.berilo > 0);
    CHECK(inv.otros + inv.rubi > 0);
    CHECK(inv.machos > 0);
    CHECK(inv.hembras > 0);
    // Verano: residente, sigue ahi (el garganta rubi no).
    const Cuenta ver = censo(181.0f, TerrainGen::BIOME_FOREST);
    CHECK(ver.berilo > 0);
    CHECK(ver.rubi == 0);
    // Pinar alto (ocotal blanco): el berilo si, el garganta rubi no.
    const Cuenta pin = censo(14.0f, TerrainGen::BIOME_OCOTAL_BLANCO);
    CHECK(pin.berilo > 0);
    CHECK(pin.rubi == 0);
    // Playa: nunca.
    const Cuenta pla = censo(14.0f, TerrainGen::BIOME_BEACH);
    CHECK(pla.berilo == 0);
}

TEST_CASE("Berilo: las mallas cargan con normales, pesos de iridiscencia y borron") {
    const C::Especie& e = C::especieDe(C::ID_BERILO);
    const int opacos[C::N_POSES] = { FB::TRIANGULOS_PERCHADO, FB::TRIANGULOS_ESTACIONARIO, FB::TRIANGULOS_DIRECCIONAL, FB::TRIANGULOS_TORPOR };
    for (int p = 0; p < C::N_POSES; ++p) {
        const std::string ruta = raizB() + DIR_B + e.mallas[p];
        CAPTURE(ruta);
        C::Malla m;
        REQUIRE(C::cargarObj(ruta, m));
        const bool vuela = p == C::P_ESTACIONARIO || p == C::P_DIRECCIONAL;
        const size_t nb = (size_t)std::count(m.borron.begin(), m.borron.end(), (uint8_t)1);
        CHECK(nb == (vuela ? (size_t)FB::TRIANGULOS_BORRON : 0u));
        CHECK(m.triangulos() == (size_t)opacos[p] + nb);
        CHECK(m.n.size() == m.triangulos() * 9);
        CHECK(m.w.size() == m.triangulos() * 6);
        // UV dentro del atlas; pesos en [0,1]; algo de gorguera y de dorso.
        int conGorguera = 0, conDorso = 0;
        float minZ = 1e9f, maxZ = -1e9f;
        bool uvOk = true, wOk = true;
        for (size_t i = 0; i < m.v.size(); i += 5) {
            if (m.v[i + 3] < 0.0f || m.v[i + 3] > 1.0f || m.v[i + 4] < 0.0f || m.v[i + 4] > 1.0f) uvOk = false;
            minZ = (std::min)(minZ, m.v[i + 2]); maxZ = (std::max)(maxZ, m.v[i + 2]);
        }
        for (size_t i = 0; i < m.w.size(); i += 2) {
            if (m.w[i] < 0.0f || m.w[i] > 1.0f || m.w[i + 1] < 0.0f || m.w[i + 1] > 1.0f) wOk = false;
            if (m.w[i] > 0.3f) ++conGorguera;
            if (m.w[i + 1] > 0.3f) ++conDorso;
        }
        CHECK(uvOk);
        CHECK(wOk);
        CHECK(conGorguera > 20);
        CHECK(conDorso > 100);
        // El borron no brilla.
        bool borronApagado = true;
        for (size_t t = 0; t < m.triangulos(); ++t)
            if (m.borron[t]) for (int k = 0; k < 6; ++k) if (m.w[t * 6 + k] != 0.0f) borronApagado = false;
        CHECK(borronApagado);
        // Del pico (+Z) a la cola: unos 8-10 cm en bloques (1 bloque = 0,60 m).
        if (p == C::P_PERCHADO) {
            CHECK(maxZ - minZ > 0.06f / C::LADO_BLOQUE_M);
            CHECK(maxZ - minZ < 0.11f / C::LADO_BLOQUE_M);
            CHECK(maxZ > 0.0f);   // yaw 0 = el pico hacia +Z
        }
    }
    C::Malla nido;
    REQUIRE(C::cargarObj(raizB() + DIR_B + e.mallaNido, nido));
    CHECK(nido.triangulos() == (size_t)FB::TRIANGULOS_NIDO);
}

TEST_CASE("Berilo: atlas de macho y hembra") {
    const C::Especie& e = C::especieDe(C::ID_BERILO);
    int w = 0, h = 0, w2 = 0, h2 = 0;
    REQUIRE(tamPngB(DIR_B + e.macho.atlas, w, h));
    REQUIRE(tamPngB(DIR_B + e.hembra.atlas, w2, h2));
    CHECK(w == FB::ATLAS_LADO_PX); CHECK(h == FB::ATLAS_LADO_PX);
    CHECK(w2 == w); CHECK(h2 == h);   // mismas UV: mismo tamano
    CHECK(leerB(DIR_B + e.macho.atlas) != leerB(DIR_B + e.hembra.atlas));
    CHECK(FB::BYTES_VIDEO_TOTAL < 12LL * 1024 * 1024);   // GPU integrada
}

TEST_CASE("Berilo: main.cpp incluye su fila (el dibujo y el banco son los comunes de la tabla)") {
    const std::string src = FuenteMotor::con(leerB);
    REQUIRE_FALSE(src.empty());
    CHECK(src.find("#include \"fauna/ColibriBerilo.h\"") != std::string::npos);
    // el banco de colibries (VOXELWORLD_BENCH_PIEZAS=H) elige especie por su id
    CHECK(src.find("VOXELWORLD_BENCH_ESPECIE") != std::string::npos);
}
