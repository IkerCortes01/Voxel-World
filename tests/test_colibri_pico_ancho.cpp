// ============================================================================
// ⭐ COLIBRI PICO ANCHO NORTENO (Cynanthus latirostris)
// ============================================================================
// PEDIDO (2026-12-16): "ahora el [colibri pico ancho norteno]" con su lamina.
// Comprueba su FILA en la tabla de especies (fauna/ColibriPicoAncho.h), el
// modelo (AI simulator/ColibriPicoAnchoModelo3D.h: sus static_assert corren al
// compilar este archivo), los dos atlas, el dimorfismo medido en los PNG
// (macho azul y rojo; hembra gris con pico oscuro) y las mallas del disco
// (normales, pesos de iridiscencia, borron de las alas).
// ============================================================================
#include <doctest/doctest.h>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
#include "fauna/Colibri.h"
#include "fauna/ColibriPicoAncho.h"
#include "../AI simulator/ColibriPicoAnchoModelo3D.h"
#include "stb/stb_image.h"   // la implementacion esta en test_items_sueltos.cpp
#include "render/StbVolteo.h"

namespace {
namespace C = Colibries;
std::string raizPA() {
#ifdef RAIZ_PROYECTO
    std::string r = RAIZ_PROYECTO;
    if (!r.empty() && r.back() != '/' && r.back() != '\\') r += '/';
    return r;
#else
    return "../";
#endif
}
std::string carpetaPA() {
    return raizPA() + "resourcepacks/Modelos/Animales/" + C::especieDe(C::ID_PICO_ANCHO).carpeta + "/";
}
struct Img { int w = 0, h = 0; std::vector<unsigned char> px; bool ok() const { return w > 0; } };
Img leer(const std::string& ruta) {
    Img im; int c = 0;
    unsigned char* d = StbVolteo::cargar(ruta.c_str(), &im.w, &im.h, &c, 4, false);   // al derecho (2026-12-22)
    if (!d) { im.w = 0; return im; }
    im.px.assign(d, d + (size_t)im.w * im.h * 4);
    stbi_image_free(d);
    return im;
}
// Color medio de lo OPACO en un rectangulo de UV (fracciones del rect de la pieza).
struct Col { double r = 0, g = 0, b = 0; int n = 0; };
Col medio(const Img& im, Fauna::ColibriPicoAncho::Atlas::Pieza p, float a0, float b0, float a1, float b1) {
    const auto& R = Fauna::ColibriPicoAncho::Atlas::UV[(int)p];
    Col c;
    const int x0 = (int)((R.u0 + (R.u1 - R.u0) * a0) * im.w), x1 = (int)((R.u0 + (R.u1 - R.u0) * a1) * im.w);
    const int y0 = (int)((R.v0 + (R.v1 - R.v0) * b0) * im.h), y1 = (int)((R.v0 + (R.v1 - R.v0) * b1) * im.h);
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x) {
            const unsigned char* q = &im.px[((size_t)y * im.w + x) * 4];
            if (q[3] < 128) continue;
            c.r += q[0]; c.g += q[1]; c.b += q[2]; ++c.n;
        }
    if (c.n) { c.r /= c.n; c.g /= c.n; c.b /= c.n; }
    return c;
}
}

TEST_CASE("Pico ancho: registrado en la tabla de especies, una sola vez") {
    REQUIRE(C::ID_PICO_ANCHO > 0);
    CHECK(C::buscarEspecie("pico_ancho") == C::ID_PICO_ANCHO);
    const int n = C::numEspecies();
    CHECK(C::registrarEspecie(C::especiePicoAncho()) == C::ID_PICO_ANCHO);   // re-registrar reemplaza
    CHECK(C::numEspecies() == n);
    const C::Especie& e = C::especieDe(C::ID_PICO_ANCHO);
    CHECK(std::string(e.cientifico) == "Cynanthus latirostris");
    CHECK(std::string(e.carpeta) == "ColibriPicoAncho");
}

TEST_CASE("Pico ancho: main.cpp lo registra y la escena H del banco lo puede poner") {
    std::FILE* fp = std::fopen((raizPA() + "src/main.cpp").c_str(), "rb");
    REQUIRE(fp != nullptr);
    std::string src;
    char buf[65536];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof(buf), fp)) > 0) src.append(buf, n);
    std::fclose(fp);
    CHECK(src.find("#include \"fauna/ColibriPicoAncho.h\"") != std::string::npos);
    CHECK(src.find("VOXELWORLD_BENCH_ESPECIE") != std::string::npos);
    // sin dibujo aparte: lo dibuja el motor comun de la tabla
    CHECK(src.find("VOXELWORLD_BENCH_PICOANCHO") == std::string::npos);
}

TEST_CASE("Pico ancho: residente, solitario y territorial, nido sencillo (ficha)") {
    const C::Especie& e = C::especieDe(C::ID_PICO_ANCHO);
    CHECK_FALSE(e.migratoria);                                  // residente en Mexico
    CHECK(e.anidaEnMexico);
    CHECK(std::string(e.mallaNido) == "pico_ancho_nido.obj");
    CHECK(e.radioTerritorio > 0.0f);
    CHECK(e.cazaPorMinuto > 0.0f);                              // caza al vuelo
    // presente todo el ano
    for (float dia = 0; dia < 365; dia += 30) CHECK(C::presencia(e, dia) == 1.0f);
    CHECK_FALSE(C::PicoAncho::NIDO_CON_LIQUEN);
    CHECK(C::PicoAncho::HUEVOS == 2);
    CHECK(C::PicoAncho::temporadaDeNido(3));
    CHECK_FALSE(C::PicoAncho::temporadaDeNido(11));
    CHECK(C::PicoAncho::CAZA_AL_VUELO + C::PicoAncho::CAZA_EN_FOLLAJE + C::PicoAncho::CAZA_TELARANA == doctest::Approx(1.0f));
}

TEST_CASE("Pico ancho: habitat en los biomas del juego") {
    const C::Especie& e = C::especieDe(C::ID_PICO_ANCHO);
    using namespace TerrainGen;
    CHECK(C::habitatAdmite(e, BIOME_DESERT));
    CHECK(C::habitatAdmite(e, BIOME_PLAINS));
    CHECK(C::habitatAdmite(e, BIOME_FOREST));
    CHECK(C::habitatAdmite(e, BIOME_MOUNTAINS));
    CHECK_FALSE(C::habitatAdmite(e, BIOME_OCOTAL_BLANCO));
    CHECK_FALSE(C::habitatAdmite(e, BIOME_MOUNTAIN_PEAKS));
    CHECK_FALSE(C::habitatAdmite(e, BIOME_OCEAN));
    CHECK_FALSE(C::habitatAdmite(e, BIOME_BEACH));
}

TEST_CASE("Pico ancho: prefiere las flores rojas y naranjas") {
    const C::Especie& e = C::especieDe(C::ID_PICO_ANCHO);
    namespace F = Compuesto::Flor;
    const BlockType noche = F::crear(F::NOCHEBUENA, F::ABIERTA, 0);
    const BlockType cempa = F::crear(F::CEMPASUCHIL, F::ABIERTA, 0);
    const BlockType cosmos = F::crear(F::COSMOS, F::ABIERTA, 0);
    CHECK(C::calidadPara(e, noche) > C::calidadPara(e, cosmos));
    CHECK(C::calidadPara(e, cempa) > C::calidadPara(e, cosmos));
    CHECK(C::calidadPara(e, BLOCK_IXTLE_CON_FLOR) > 0.0f);
}

TEST_CASE("Pico ancho: aparece en el desierto con flores, y en verano tambien (residente)") {
    // Mundo plano de prueba: suelo en y=10 y flores en y=11 por todas partes.
    struct MundoPA : C::IMundo {
        BlockType flor = Compuesto::Flor::crear(Compuesto::Flor::NOCHEBUENA, Compuesto::Flor::ABIERTA, 0);
        int b = TerrainGen::BIOME_DESERT;
        BlockType bloque(int, int y, int) const override { return y <= 10 ? BLOCK_GRASS : (y == 11 ? flor : BLOCK_AIR); }
        int sueloEn(int, int) const override { return 10; }
        bool cargado(int, int) const override { return true; }
        int bioma(int, int) const override { return b; }
    };
    auto contar = [](float dia, int bioma) {
        MundoPA m; m.b = bioma;
        int pa = 0;
        // La poblacion sembrada de 12 mundos nuevos (2026-12-17).
        for (int k = 0; k < 12; ++k) {
            C::Mundo w; w.diaDelAno = dia; w.rng = (0x9E3779B9u * (uint32_t)(k + 1)) | 1u;
            for (int i = 0; i < 150; ++i) w.actualizar(0.1f, m, 10.0f, 0.0f, 11.0f, 0.0f);
            for (const C::Ave& a : w.aves) if (a.especie == (uint8_t)C::ID_PICO_ANCHO) ++pa;
            for (const C::Ave& a : w.lejos) if (a.especie == (uint8_t)C::ID_PICO_ANCHO) ++pa;
        }
        return pa;
    };
    CHECK(contar(181.0f, TerrainGen::BIOME_DESERT) > 0);      // verano: sigue aqui
    CHECK(contar(14.0f, TerrainGen::BIOME_DESERT) > 0);       // invierno
    CHECK(contar(14.0f, TerrainGen::BIOME_OCOTAL_BLANCO) == 0);
}

TEST_CASE("Pico ancho: dimorfismo en la tabla (atlas, escala e iridiscencia por sexo)") {
    const C::Especie& e = C::especieDe(C::ID_PICO_ANCHO);
    CHECK(std::string(e.macho.atlas) != std::string(e.hembra.atlas));
    CHECK(e.hembra.escala < e.macho.escala);
    CHECK(e.macho.gorguera.activa);
    CHECK_FALSE(e.hembra.gorguera.activa);                     // garganta gris: no brilla
    CHECK(e.hembra.dorso.activa);                              // el dorso verde si
    // gorguera azul zafiro al sol (azul > rojo) y casi negra a contraluz
    CHECK(e.macho.gorguera.sol[2] > e.macho.gorguera.sol[0]);
    CHECK(e.macho.gorguera.sombra[0] < 0.3f);
    CHECK(e.macho.gorguera.sombra[2] < 0.3f);
    // el macho se oscurece mas que la hembra sin sol directo
    CHECK(e.macho.dorso.sombra[1] < e.hembra.dorso.sombra[1]);
    CHECK(e.aleteo == C::Aleteo::BORRON);
    CHECK(e.sombreado);
}

TEST_CASE("Pico ancho: los dos atlas existen, son de 1024 y tienen la MISMA silueta") {
    const C::Especie& e = C::especieDe(C::ID_PICO_ANCHO);
    const Img m = leer(carpetaPA() + e.macho.atlas);
    const Img f = leer(carpetaPA() + e.hembra.atlas);
    REQUIRE(m.ok());
    REQUIRE(f.ok());
    CHECK(m.w == Fauna::ColibriPicoAncho::Atlas::ATLAS_LADO_PX);
    CHECK(m.h == Fauna::ColibriPicoAncho::Atlas::ATLAS_LADO_PX);
    CHECK(f.w == m.w);
    CHECK(f.h == m.h);
    // mismas UV: el alfa (lo que ve la prueba de alfa) es identico
    size_t distintos = 0, opacos = 0;
    for (size_t i = 3; i < m.px.size(); i += 4) {
        if ((m.px[i] >= 128) != (f.px[i] >= 128)) ++distintos;
        if (m.px[i] >= 128) ++opacos;
    }
    CHECK(distintos == 0);
    using P = Fauna::ColibriPicoAncho::Atlas::Pieza;
    for (int p = 0; p < (int)P::CUENTA; ++p) {
        CAPTURE(p);
        CHECK(medio(m, (P)p, 0.0f, 0.0f, 1.0f, 1.0f).n > 200);
    }
    CHECK(opacos > (size_t)(m.w * m.h) / 3);   // ~66 % ocupado
}

TEST_CASE("Pico ancho: dimorfismo en el atlas -- macho gorguera azul y pico rojo; hembra gris y pico oscuro") {
    using P = Fauna::ColibriPicoAncho::Atlas::Pieza;
    const C::Especie& e = C::especieDe(C::ID_PICO_ANCHO);
    const Img m = leer(carpetaPA() + e.macho.atlas);
    const Img f = leer(carpetaPA() + e.hembra.atlas);
    REQUIRE(m.ok());
    REQUIRE(f.ok());
    // gorguera: centro-abajo de la cabeza desdoblada
    const Col gm = medio(m, P::CABEZA, 0.35f, 0.70f, 0.65f, 0.95f);
    const Col gf = medio(f, P::CABEZA, 0.35f, 0.70f, 0.65f, 0.95f);
    REQUIRE(gm.n > 100);
    CHECK(gm.b > gm.r + 40.0);                         // azul zafiro
    CHECK(std::fabs(gf.b - gf.r) < 20.0);              // gris
    CHECK(gf.r > 110.0);                               // gris palido...
    CHECK(gf.r < 200.0);                               // ...no blanco
    // mejilla oscura de la hembra bajo el ojo (antifaz): mas oscura que la garganta
    // (ojo derecho de la lamina a ~0,30 del ancho y ~0,33 del alto; el antifaz,
    // elipse de 63_, centrada 55 px detras y 70 px debajo)
    const Col mf = medio(f, P::CABEZA, 0.14f, 0.42f, 0.30f, 0.56f);
    CHECK(mf.r < gf.r - 40.0);
    // vientre (mitad ventral de la tira del cuerpo): verde-azul en el macho, gris en la hembra
    const Col vm = medio(m, P::CUERPO, 0.62f, 0.25f, 0.80f, 0.75f);
    const Col vf = medio(f, P::CUERPO, 0.62f, 0.25f, 0.80f, 0.75f);
    CHECK(vm.g > vm.r + 15.0);
    CHECK(std::fabs(vf.g - vf.r) < 15.0);
    // dorso: verdoso en los dos
    const Col df = medio(f, P::CUERPO, 0.15f, 0.30f, 0.40f, 0.70f);
    CHECK(df.g > df.b);
    // pico: base roja en el macho (mitad de arriba = mandibula superior)
    const Col pm = medio(m, P::PICO, 0.55f, 0.10f, 0.80f, 0.45f);
    const Col pf = medio(f, P::PICO, 0.55f, 0.10f, 0.80f, 0.45f);
    CHECK(pm.r > pm.g + 60.0);
    CHECK(pf.r < pm.r - 60.0);                         // la superior de la hembra, oscura
    // punta negra
    const Col tm = medio(m, P::PICO, 0.02f, 0.30f, 0.15f, 0.70f);
    CHECK(tm.r < 110.0);
}

TEST_CASE("Pico ancho: las mallas cargan con normales, pesos de iridiscencia y borron en vuelo") {
    using namespace Fauna::ColibriPicoAncho;
    const C::Especie& e = C::especieDe(C::ID_PICO_ANCHO);
    for (int i = 0; i < C::N_POSES; ++i) {
        CAPTURE(i);
        C::Malla mm;
        REQUIRE(C::cargarObj(carpetaPA() + e.mallas[i], mm));
        const size_t tris = mm.triangulos();
        CHECK(tris >= 700);
        CHECK(tris < 1000);
        REQUIRE(mm.n.size() == mm.v.size() / 5 * 3);           // normales por vertice
        REQUIRE(mm.w.size() == mm.v.size() / 5 * 2);
        size_t gorguera = 0, dorso = 0, borron = 0;
        for (size_t k = 0; k < mm.w.size(); k += 2) { if (mm.w[k] > 0.05f) ++gorguera; if (mm.w[k + 1] > 0.05f) ++dorso; }
        for (uint8_t b : mm.borron) borron += b;
        CHECK(gorguera > 100);
        CHECK(dorso > 100);
        const bool vuelo = i == C::P_ESTACIONARIO || i == C::P_DIRECCIONAL;
        if (vuelo) CHECK(borron > 0); else CHECK(borron == 0);
        // la gorguera esta DELANTE y ABAJO del centro (garganta y pecho), el dorso arriba
        double gy = 0, dy = 0;
        for (size_t t = 0; t < mm.v.size() / 5; ++t) {
            if (mm.w[t * 2] > 0.05f) gy += mm.v[t * 5 + 1];
            if (mm.w[t * 2 + 1] > 0.05f) dy += mm.v[t * 5 + 1];
        }
        CHECK(gy / (double)gorguera < dy / (double)dorso);
        // tamano: menos de un bloque, mas de 0.1 (10 cm / 0.6 m); UV en sus piezas
        float mnz = 1e9f, mxz = -1e9f, mnx = 1e9f, mxx = -1e9f;
        size_t fuera = 0;
        for (size_t k = 0; k + 14 < mm.v.size(); k += 15) {
            float cu = 0, cv = 0;
            for (int j = 0; j < 3; ++j) {
                const float* q = &mm.v[k + j * 5];
                mnz = std::fmin(mnz, q[2]); mxz = std::fmax(mxz, q[2]);
                mnx = std::fmin(mnx, q[0]); mxx = std::fmax(mxx, q[0]);
                cu += q[3] / 3.0f; cv += (1.0f - q[4]) / 3.0f;
            }
            bool dentro = false;
            for (const auto& r : Atlas::UV) if (cu >= r.u0 - 0.002f && cu <= r.u1 + 0.002f && cv >= r.v0 - 0.002f && cv <= r.v1 + 0.002f) dentro = true;
            if (!dentro) ++fuera;
        }
        CHECK(fuera == 0);
        CHECK(mxz - mnz < 1.0f);
        CHECK(mxx - mnx < 1.0f);
        CHECK(std::fmax(mxz - mnz, mxx - mnx) > 0.1f);
        // el pico hacia +Z (convenio de la tabla: yaw 0 = pico hacia +Z): los
        // vertices con UV en la pieza del pico estan todos delante del centro
        const auto& rp = Atlas::UV[(int)Atlas::Pieza::PICO];
        size_t enPico = 0, delante = 0;
        for (size_t k = 0; k + 4 < mm.v.size(); k += 5) {
            const float u = mm.v[k + 3], v = 1.0f - mm.v[k + 4];
            if (u < rp.u0 || u > rp.u1 || v < rp.v0 || v > rp.v1) continue;
            ++enPico;
            if (mm.v[k + 2] > 0.0f) ++delante;
        }
        CHECK(enPico > 20);
        CHECK(delante == enPico);
    }
    C::Malla nido;
    REQUIRE(C::cargarObj(carpetaPA() + e.mallaNido, nido));
    CHECK(nido.triangulos() == (size_t)Motor::TRIANGULOS_NIDO);
}
