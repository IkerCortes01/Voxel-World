#include <doctest/doctest.h>
#include "FuenteMotor.h"   // el motor ya no es solo main.cpp (2026-12-23)
#include "stb/stb_image.h"          // solo declaraciones: la implementacion esta en test_items_sueltos.cpp
#include "render/StbVolteo.h"
#include "BlockType.h"
#include "fauna/AnimalMallaCache.h"
#include "fauna/PecariTextura.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

// ============================================================================
// ⭐ CALIDAD (2026-12-22). PEDIDO: "mejora la calidad, fps"
// ============================================================================
//   1. El pecari salia casi negro: la lamina se ACLARA al cargarla (gamma) y,
//      con atlas, la sombra del mundo va a la mitad (PecariTextura.h).
//   2. stb: el volteo se pone SIEMPRE en el hilo que carga (render/StbVolteo.h);
//      con el global, en un hilo que ya puso el suyo, el `false` no hacia nada.
//   3. Los huevos y cadaveres se dibujan como el animal 3D tambien sueltos y en
//      la mano (dibujarAnimalComoItem), y el log ya no los da por "sin imagen".
// ============================================================================

namespace {

std::string raiz() {
#ifdef RAIZ_PROYECTO
    std::string r = RAIZ_PROYECTO;
    if (!r.empty() && r.back() != '/' && r.back() != '\\') r += '/';
    return r;
#else
    return {};
#endif
}

std::string leer(const std::string& ruta) {
    std::FILE* f = std::fopen(ruta.c_str(), "rb");
    if (!f) return {};
    std::string s;
    char buf[1 << 16];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0) s.append(buf, n);
    std::fclose(f);
    return s;
}

size_t cuenta(const std::string& s, const char* que) {
    size_t n = 0;
    for (size_t p = s.find(que); p != std::string::npos; p = s.find(que, p + 1)) ++n;
    return n;
}

const char* ATLAS_COLLAR = "resourcepacks/Modelos/Animales/Pecari/pecari_collar_atlas.png";

// Media de luma (0..255) del centro de una isla (la mitad central de su caja,
// para no leer el canal entre islas).
double lumaIsla(const unsigned char* px, int w, int h, const Fauna::IslaAtlasPecari& I) {
    const int x0 = (int)((I.u0 + (I.u1 - I.u0) * 0.25f) * w), x1 = (int)((I.u0 + (I.u1 - I.u0) * 0.75f) * w);
    const int y0 = (int)((I.v0 + (I.v1 - I.v0) * 0.25f) * h), y1 = (int)((I.v0 + (I.v1 - I.v0) * 0.75f) * h);
    double s = 0.0; long n = 0;
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x) {
            const unsigned char* p = px + ((size_t)y * w + x) * 4;
            s += 0.299 * p[0] + 0.587 * p[1] + 0.114 * p[2];
            ++n;
        }
    return n ? s / (double)n : 0.0;
}

} // namespace

TEST_CASE("Calidad pecari: la curva de aclarado sube las sombras sin quemar los blancos") {
    uint8_t t[256];
    Fauna::TablaAclaradoPecari(Fauna::GAMMA_ATLAS_PECARI, t);
    CHECK(t[0] == 0);
    CHECK(t[255] == 255);
    for (int v = 1; v < 256; ++v) CHECK(t[v] >= t[v - 1]);      // monotona: no invierte nada
    // MEDIDO en la lamina: lomo 61, panza 89, collar ~200.
    CHECK(t[61] >= 78);  CHECK(t[61] <= 85);
    CHECK(t[89] >= 106); CHECK(t[89] <= 114);
    CHECK(t[200] >= 205); CHECK(t[200] <= 215);
    // Con gamma 1, la identidad (el banco A/B "sin aclarar").
    Fauna::TablaAclaradoPecari(1.0f, t);
    for (int v = 0; v < 256; ++v) CHECK(t[v] == v);
}

TEST_CASE("Calidad pecari: aclarar el atlas toca RGB y deja el alfa") {
    std::vector<uint8_t> px = { 61, 57, 51, 255,   0, 0, 0, 0,   200, 190, 170, 128 };
    Fauna::AclararAtlasPecari(px.data(), 3);
    CHECK(px[0] > 61);  CHECK(px[1] > 57);  CHECK(px[2] > 51);
    CHECK(px[3] == 255);
    CHECK(px[4] == 0);  CHECK(px[7] == 0);                       // el negro y su alfa, igual
    CHECK(px[8] > 200); CHECK(px[11] == 128);
    // El orden de los canales se conserva (no cambia el tono, solo el brillo).
    CHECK(px[0] >= px[1]); CHECK(px[1] >= px[2]);
}

TEST_CASE("Calidad pecari: el lomo del atlas real pasa de casi negro a gris pardo") {
    int w = 0, h = 0, c = 0;
    unsigned char* px = StbVolteo::cargar((raiz() + ATLAS_COLLAR).c_str(), &w, &h, &c, 4, false);
    REQUIRE(px != nullptr);
    REQUIRE(w == 1024);
    const Fauna::IslaAtlasPecari& DOR = Fauna::ATLAS_PECARI_COLLAR[Fauna::ISLA_DORSAL];
    const double antes = lumaIsla(px, w, h, DOR);
    Fauna::AclararAtlasPecari(px, (size_t)w * h);
    const double despues = lumaIsla(px, w, h, DOR);
    stbi_image_free(px);
    MESSAGE("luma del lomo (collar): " << antes << " -> " << despues);
    CHECK(antes < 75.0);                    // lo MEDIDO: la lamina es oscura
    CHECK(despues > antes * 1.25);
    CHECK(despues > 75.0);
    CHECK(despues < 130.0);                 // sigue siendo un animal oscuro, no gris claro
}

TEST_CASE("Calidad pecari: con atlas la sombra del mundo baja a dos tercios; sin atlas, igual") {
    CHECK(Fauna::ContrasteDibujoPecari(0.85f, false) == doctest::Approx(0.85f));
    CHECK(Fauna::ContrasteDibujoPecari(0.85f, true) == doctest::Approx(0.85f * Fauna::CONTRASTE_ATLAS_PECARI));
    CHECK(Fauna::ContrasteDibujoPecari(0.85f, true, 1.0f) == doctest::Approx(0.85f));   // el banco A/B
    // El costado a mediodia (n.l = 0.35, contraste 0.85): antes 0.45 de luz,
    // y con la ganancia 0.63 de la lamina; ahora casi la lamina entera.
    const float d = 0.35f;
    const float antes = (1.0f - 0.85f * (1.0f - d)) * Fauna::GANANCIA_ATLAS_PECARI;
    const float ahora = (1.0f - Fauna::ContrasteDibujoPecari(0.85f, true) * (1.0f - d)) * Fauna::GANANCIA_ATLAS_PECARI;
    CHECK(antes < 0.65f);
    CHECK(ahora > 0.85f);
    // La panza (n.l = 0): de 0.21 a ~0.63: el blanco de los labios y del collar
    // de abajo deja de salir negro.
    const float panza = (1.0f - Fauna::ContrasteDibujoPecari(0.85f, true)) * Fauna::GANANCIA_ATLAS_PECARI;
    CHECK(panza > 0.60f);
}

TEST_CASE("stb: el volteo del hilo manda; el global no hace nada en un hilo que ya puso el suyo") {
    const std::string ruta = raiz() + ATLAS_COLLAR;
    bool ok = false, bugReproducido = false, alDerecho = false, reposoVolteado = false;
    // En un hilo NUEVO, para no depender de lo que hayan puesto otras pruebas.
    std::thread hilo([&] {
        int w = 0, h = 0, c = 0;
        unsigned char* vol = StbVolteo::cargar(ruta.c_str(), &w, &h, &c, 4, true);
        unsigned char* der = StbVolteo::cargar(ruta.c_str(), &w, &h, &c, 4, false);
        if (!vol || !der || w <= 0 || h <= 1) return;
        const size_t fila = (size_t)w * 4;
        ok = true;
        // Las dos son la misma imagen al reves: la fila k de una es la h-1-k de la
        // otra (k = h/4: las filas del borde son fondo liso y no distinguen nada).
        const size_t k = (size_t)h / 4;
        alDerecho = std::memcmp(der + fila * k, vol + fila * (h - 1 - k), fila) == 0 &&
                    std::memcmp(der + fila * k, vol + fila * k, fila) != 0;
        // El reposo del hilo (1) tras cargar: un stbi_load suelto sale volteado.
        unsigned char* suelto = stbi_load(ruta.c_str(), &w, &h, &c, 4);
        reposoVolteado = suelto && std::memcmp(suelto + fila * k, vol + fila * k, fila) == 0;
        // EL BUG DE ANTES: con el valor del hilo ya puesto, el global no cuenta.
        stbi_set_flip_vertically_on_load(false);
        unsigned char* conGlobal = stbi_load(ruta.c_str(), &w, &h, &c, 4);
        bugReproducido = conGlobal && std::memcmp(conGlobal + fila * k, vol + fila * k, fila) == 0;   // salio VOLTEADA
        stbi_set_flip_vertically_on_load(false);   // el global, como lo dejan las pruebas
        stbi_image_free(conGlobal);
        stbi_image_free(suelto);
        stbi_image_free(vol);
        stbi_image_free(der);
    });
    hilo.join();
    REQUIRE(ok);
    CHECK(alDerecho);
    CHECK(reposoVolteado);
    CHECK(bugReproducido);
}

TEST_CASE("stb: ningun cargador del juego usa ya el volteo GLOBAL") {
    const std::string src = FuenteMotor::con([&](const std::string& r_) { return leer(raiz() + r_); });
    REQUIRE_FALSE(src.empty());
    // Ni el setter global (salvo dentro de comentarios que lo explican) ni el par false/true.
    CHECK(cuenta(src, "        stbi_set_flip_vertically_on_load(") == 0);
    CHECK(cuenta(src, "    stbi_set_flip_vertically_on_load(false);") == 0);
    CHECK(cuenta(src, "stbi_set_flip_vertically_on_load(true);    // dejarlo como estaba") == 0);
    CHECK(src.find("StbVolteo::iniciarGlobal();") != std::string::npos);
    CHECK(cuenta(src, "StbVolteo::cargar(") >= 10);
    CHECK(cuenta(src, "StbVolteo::cargarGif(") == 2);
    const std::string sil = leer(raiz() + "src/SiluetaItem.h");
    REQUIRE_FALSE(sil.empty());
    CHECK(sil.find("StbVolteo::cargar(ruta, &w, &h, &canales, 4, false)") != std::string::npos);
    CHECK(sil.find("stbi_set_flip_vertically_on_load(false);") == std::string::npos);
}

TEST_CASE("Iconos: los huevos y cadaveres de animal son items con el animal en 3D") {
    const BlockType conAnimal[] = {
        BLOCK_HUEVO_PECARI, BLOCK_CADAVER_PECARI,
        BLOCK_HUEVO_COLIBRI_GARGANTA_RUBI, BLOCK_HUEVO_COLIBRI_PICO_ANCHO, BLOCK_HUEVO_COLIBRI_BERILO,
        BLOCK_CADAVER_COLIBRI_GARGANTA_RUBI, BLOCK_CADAVER_COLIBRI_PICO_ANCHO, BLOCK_CADAVER_COLIBRI_BERILO,
        BLOCK_HUEVO_PECARI_LABIOS, BLOCK_CADAVER_PECARI_LABIOS };
    for (BlockType t : conAnimal) CHECK(esItemConAnimal3D(t));
    // Los ids del pedido: 434-441.
    for (int id = 434; id <= 441; ++id) CHECK(esItemConAnimal3D((BlockType)id));
    CHECK_FALSE(esItemConAnimal3D(BLOCK_STONE));
    CHECK_FALSE(esItemConAnimal3D(BLOCK_DIRT));
    CHECK_FALSE(esItemConAnimal3D(BLOCK_AIR));

    const std::string src = FuenteMotor::con([&](const std::string& r_) { return leer(raiz() + r_); });
    REQUIRE_FALSE(src.empty());
    // El log ya no los cuenta como "sin imagen propia"...
    const size_t audit = src.find("[MODELO3D] sin imagen propia: ");
    REQUIRE(audit != std::string::npos);
    const size_t salta = src.rfind("if (esItemConAnimal3D(bt)) { ++animales; continue; }", audit);
    CHECK(salta != std::string::npos);
    CHECK(audit - salta < 600);
    // ...y suelto o en la mano se dibuja el animal antes que cualquier cubo.
    const size_t directo = src.find("void dibujarItem3DDirecto(BlockType tipoItem, float luzIt, bool enMano) {");
    REQUIRE(directo != std::string::npos);
    const size_t llama = src.find("if (dibujarAnimalComoItem(tipoItem, luzIt, enMano)) return;", directo);
    CHECK(llama != std::string::npos);
    CHECK(llama < src.find("esTazon(tipoItem)", directo));
    // Nunca crea una textura grabando una lista (glTexImage2D se grabaria).
    const size_t def = src.find("bool dibujarAnimalComoItem(BlockType t, float luzIt, bool enMano) {");
    REQUIRE(def != std::string::npos);
    CHECK(src.find("glGetIntegerv(GL_LIST_INDEX, &grabando);", def) != std::string::npos);
}

TEST_CASE("Calidad pecari: la crin no estira la glandula sobre la grupa") {
    using namespace Fauna;
    CacheMallas cache;
    const EspecieAnimal especies[2] = { EspecieAnimal::PECARI_COLLAR, EspecieAnimal::PECARI_LABIADO };
    int crines = 0, enGlandula = 0;
    for (int e = 0; e < 2; ++e) {
        const IslaAtlasPecari& DOR = AtlasPecariDe(e)[ISLA_DORSAL];
        const float xG = DOR.marcas[6];
        for (int etapa = 0; etapa <= 4; ++etapa)
        for (int lod = 0; lod <= 3; ++lod) {
            const MallaAnimal* m = cache.obtener(especies[e], etapa, lod);
            REQUIRE(m);
            REQUIRE(m->tieneUV());
            for (size_t c = 0; c < m->indices.size(); ++c) {
                if (m->vertices[m->indices[c]].pieza != PIEZA_CRIN) continue;
                ++crines;
                const float nx = (m->uvEsquina[c * 2] - DOR.u0) / (DOR.u1 - DOR.u0);
                if (std::fabs(nx - xG) < 0.055f) ++enGlandula;
            }
        }
    }
    CHECK(crines > 0);
    CHECK(enGlandula == 0);
}

TEST_CASE("Calidad pecari: la costura lomo/vientre ya no cae en el ecuador del costado") {
    using namespace Fauna;
    CacheMallas cache;
    const IslaAtlasPecari& DOR = AtlasPecariDe(0)[ISLA_DORSAL];
    auto enDorsal = [&](float u, float v) { return u >= DOR.u0 && u <= DOR.u1 && v >= DOR.v0 && v <= DOR.v1; };
    const MallaAnimal* m = cache.obtener(EspecieAnimal::PECARI_COLLAR, 3, 0);
    REQUIRE(m);
    REQUIRE(m->tieneUV());
    // Las esquinas del tronco algo por DEBAJO del ecuador (el costado que se ve
    // de lado): ahora son del lomo. Las de la panza (abajo del todo), del vientre.
    // Por TRIANGULO (como CalcularUVPecari): el angulo medio de sus esquinas.
    int costado = 0, costadoDorsal = 0, panza = 0, panzaDorsal = 0;
    for (size_t t = 0; t + 2 < m->indices.size(); t += 3) {
        float an[3]; bool ok = true;
        for (int k = 0; k < 3; ++k) {
            const VerticeAnimal& v = m->vertices[m->indices[t + k]];
            if (v.pieza != PIEZA_TRONCO || v.anillo < 0.0f) ok = false;
            an[k] = v.anillo;
        }
        if (!ok) continue;
        const float mn = (std::min)(an[0], (std::min)(an[1], an[2]));
        const float mx = (std::max)(an[0], (std::max)(an[1], an[2]));
        if (mx - mn > 0.5f) for (float& a : an) if (a < 0.5f) a += 1.0f;
        const float s = std::sin((an[0] + an[1] + an[2]) / 3.0f * 6.28318531f);
        bool dor = true;
        for (int k = 0; k < 3; ++k)
            dor = dor && enDorsal(m->uvEsquina[(t + k) * 2], m->uvEsquina[(t + k) * 2 + 1]);
        if (s < -0.02f && s > -0.30f) { ++costado; if (dor) ++costadoDorsal; }
        if (s < -0.60f) { ++panza; if (dor) ++panzaDorsal; }
    }
    REQUIRE(costado > 0);
    REQUIRE(panza > 0);
    CHECK(costadoDorsal > costado * 8 / 10);
    CHECK(panzaDorsal == 0);
}
