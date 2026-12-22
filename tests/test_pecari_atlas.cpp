#include <doctest/doctest.h>
#include "fauna/AnimalMallaCache.h"
#include "fauna/PecariTextura.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

// ============================================================================
// ⭐ EL ATLAS DEL PECARI (2026-12-17)
// ============================================================================
// PEDIDO: "has que el pecari tenga este texture map" y "ahora anade otro, el
// Pecari de labios blancos". Se comprueba que:
//   1. los dos atlas existen, son PNG de 1024x1024 y la tabla los describe;
//   2. las islas no se solapan y caben en el atlas;
//   3. TODA esquina de toda malla (especie x etapa x LOD) cae DENTRO de la isla
//      que le toca, y el ojo de la malla cae en el ojo pintado;
//   4. las rutas de "AI simulator/Mamiferos/Pecaris" existen (la documentacion
//      se movio ahi).
// ============================================================================

using namespace Fauna;

namespace {

bool existe(const std::string& ruta);

std::string raizProyecto() {
    // La raiz la da CMake (RAIZ_PROYECTO, como test_texturas_existen); si no,
    // se sube desde donde se lance hasta encontrar src/.
#ifdef RAIZ_PROYECTO
    {
        const std::string rp = std::string(RAIZ_PROYECTO) + "/";
        if (existe(rp + "src/fauna/PecariTextura.h")) return rp;
    }
#endif
    std::string r = "";
    for (int i = 0; i < 6; ++i) {
        std::FILE* f = std::fopen((r + "src/fauna/PecariTextura.h").c_str(), "rb");
        if (f) { std::fclose(f); return r; }
        r += "../";
    }
    return "";
}

bool existe(const std::string& ruta) {
    std::FILE* f = std::fopen(ruta.c_str(), "rb");
    if (!f) return false;
    std::fclose(f);
    return true;
}

// Ancho y alto de un PNG leyendo su cabecera IHDR (sin decodificar).
bool tamPNG(const std::string& ruta, int& w, int& h) {
    std::FILE* f = std::fopen(ruta.c_str(), "rb");
    if (!f) return false;
    unsigned char b[24] = {};
    const size_t n = std::fread(b, 1, 24, f);
    std::fclose(f);
    if (n < 24 || b[0] != 0x89 || b[1] != 'P' || b[2] != 'N' || b[3] != 'G') return false;
    w = (b[16] << 24) | (b[17] << 16) | (b[18] << 8) | b[19];
    h = (b[20] << 24) | (b[21] << 16) | (b[22] << 8) | b[23];
    return true;
}

int islaDe(const IslaAtlasPecari* A, float u, float v) {
    for (int k = 0; k < NUM_ISLAS_PECARI; ++k)
        if (u >= A[k].u0 - 1e-4f && u <= A[k].u1 + 1e-4f && v >= A[k].v0 - 1e-4f && v <= A[k].v1 + 1e-4f) return k;
    return -1;
}

} // namespace

TEST_CASE("Atlas pecari: los dos PNG existen y miden 1024x1024") {
    const std::string r = raizProyecto();
    REQUIRE(!r.empty());
    for (const char* n : { "pecari_collar_atlas.png", "pecari_labios_blancos_atlas.png" }) {
        int w = 0, h = 0;
        INFO(n);
        REQUIRE(tamPNG(r + "resourcepacks/Modelos/Animales/Pecari/" + n, w, h));
        CHECK(w == 1024);
        CHECK(h == 1024);
    }
}

TEST_CASE("Atlas pecari: las islas caben y no se solapan") {
    for (int e = 0; e < 2; ++e) {
        const IslaAtlasPecari* A = AtlasPecariDe(e);
        for (int i = 0; i < NUM_ISLAS_PECARI; ++i) {
            INFO("especie ", e, " isla ", i);
            CHECK(A[i].u0 >= 0.0f); CHECK(A[i].v0 >= 0.0f);
            CHECK(A[i].u1 <= 1.0f); CHECK(A[i].v1 <= 1.0f);
            CHECK(A[i].u1 - A[i].u0 > 0.02f);
            CHECK(A[i].v1 - A[i].v0 > 0.02f);
            for (int j = i + 1; j < NUM_ISLAS_PECARI; ++j) {
                const bool separadas = A[i].u1 <= A[j].u0 || A[j].u1 <= A[i].u0 ||
                                       A[i].v1 <= A[j].v0 || A[j].v1 <= A[i].v0;
                INFO("con la isla ", j);
                CHECK(separadas);
            }
        }
    }
}

TEST_CASE("Atlas pecari: cada esquina cae dentro de la isla de su pieza") {
    // La pieza -> las islas que puede usar.
    auto permitida = [](uint8_t pieza, int isla) {
        switch (pieza) {
            case PIEZA_TRONCO: case PIEZA_CRIN: return isla == ISLA_DORSAL || isla == ISLA_VENTRAL;
            case PIEZA_CABEZA: return isla == ISLA_DORSAL || isla == ISLA_VENTRAL || isla == ISLA_CABEZA || isla == ISLA_DISCO;
            case PIEZA_PATA_DEL_DER: return isla == ISLA_PATA_DD;
            case PIEZA_PATA_DEL_IZQ: return isla == ISLA_PATA_DI;
            case PIEZA_PATA_TRA_DER: return isla == ISLA_PATA_TD;
            case PIEZA_PATA_TRA_IZQ: return isla == ISLA_PATA_TI;
            case PIEZA_PEZUNA: return isla == ISLA_PEZUNA;
            case PIEZA_COLA: return isla == ISLA_COLA;
            case PIEZA_OREJA_DER: return isla == ISLA_OREJA_I;
            case PIEZA_OREJA_IZQ: return isla == ISLA_OREJA_D;
            case PIEZA_OJO: return isla == ISLA_CABEZA;
            case PIEZA_NARIZ: return isla == ISLA_DISCO;
            case PIEZA_BOCA: case PIEZA_COLMILLO: return isla == ISLA_LABIOS;
            default: return false;
        }
    };
    CacheMallas cache;
    const EspecieAnimal especies[2] = { EspecieAnimal::PECARI_COLLAR, EspecieAnimal::PECARI_LABIADO };
    for (int e = 0; e < 2; ++e) {
        const IslaAtlasPecari* A = AtlasPecariDe(e);
        for (int etapa = 0; etapa <= 4; ++etapa)
            for (int lod = 0; lod <= 3; ++lod) {
                const MallaAnimal* m = cache.obtener(especies[e], etapa, lod);
                REQUIRE(m);
                REQUIRE(m->tieneUV());
                REQUIRE(m->uvVertice.size() == m->vertices.size() * 2);
                int fuera = 0, mal = 0;
                for (size_t c = 0; c < m->indices.size(); ++c) {
                    const float u = m->uvEsquina[c * 2], v = m->uvEsquina[c * 2 + 1];
                    const int isla = islaDe(A, u, v);
                    if (isla < 0) { ++fuera; continue; }
                    if (!permitida(m->vertices[m->indices[c]].pieza, isla)) ++mal;
                }
                INFO("especie ", e, " etapa ", etapa, " lod ", lod);
                CHECK(fuera == 0);
                CHECK(mal == 0);
            }
    }
}

TEST_CASE("Atlas pecari: ninguna pieza se queda sin marcar") {
    for (int lod = 0; lod <= 3; ++lod) {
        MallaAnimal m;
        ConstructorPecari::generar(m, Especies::pecariDeCollar(), lod);
        int sin = 0;
        for (const VerticeAnimal& v : m.vertices) if (v.pieza == PIEZA_NINGUNA) ++sin;
        CHECK(sin == 0);
    }
}

TEST_CASE("Atlas pecari: el ojo de la malla cae en el ojo pintado") {
    // El globo ocular (zona OJO) se proyecta sobre el ojo de la cara pintada:
    // la media de sus UV tiene que quedar a menos de un radio de ojo del
    // centro del ojo pintado.
    CacheMallas cache;
    const MallaAnimal* m = cache.obtener(EspecieAnimal::PECARI_COLLAR, 3, 0);
    REQUIRE(m);
    const IslaAtlasPecari& CAB = AtlasPecariDe(0)[ISLA_CABEZA];
    const float rOjo = CAB.marcas[4] * (CAB.u1 - CAB.u0);
    for (int lado = 0; lado < 2; ++lado) {
        double su = 0, sv = 0; int n = 0;
        for (size_t c = 0; c < m->indices.size(); ++c) {
            const VerticeAnimal& v = m->vertices[m->indices[c]];
            if (v.zona != ZonaCuerpo::PUPILA) continue;
            if ((v.pos.x < 0.0f) != (lado == 0)) continue;
            su += m->uvEsquina[c * 2]; sv += m->uvEsquina[c * 2 + 1]; ++n;
        }
        REQUIRE(n > 0);
        float eu, ev;
        TexturaPecari::puntoIsla(CAB, CAB.marcas[lado == 0 ? 0 : 2], CAB.marcas[lado == 0 ? 1 : 3], eu, ev);
        const double d = std::sqrt((su / n - eu) * (su / n - eu) + (sv / n - ev) * (sv / n - ev));
        INFO("lado ", lado, " distancia ", d, " radio ", rOjo);
        CHECK(d < rOjo);
    }
}

TEST_CASE("Atlas pecari: la cara en abanico pone el morro en el centro") {
    // Los vertices de la PUNTA del tubo de la cabeza (justo detras del disco)
    // van al morro pintado: a menos de 1,3 radios de morro de su centro.
    CacheMallas cache;
    const MallaAnimal* m = cache.obtener(EspecieAnimal::PECARI_COLLAR, 3, 0);
    REQUIRE(m);
    const ParametrosPecari p = Especies::pecariDeCollar();
    const TexturaPecari::Cotas C = TexturaPecari::CotasDe(p);
    const IslaAtlasPecari& CAB = AtlasPecariDe(0)[ISLA_CABEZA];
    float cu, cv;
    TexturaPecari::puntoIsla(CAB, CAB.cx, CAB.cy, cu, cv);
    const float rMorro = CAB.marcas[5] * (CAB.u1 - CAB.u0);
    int n = 0, lejos = 0;
    for (size_t c = 0; c < m->indices.size(); ++c) {
        const VerticeAnimal& v = m->vertices[m->indices[c]];
        if (v.pieza != PIEZA_CABEZA || v.anillo < 0.0f || v.pos.z < C.zDiscoAtras - 0.002f) continue;
        const float u = m->uvEsquina[c * 2], w = m->uvEsquina[c * 2 + 1];
        if (islaDe(AtlasPecariDe(0), u, w) != ISLA_CABEZA) continue;
        ++n;
        if (std::sqrt((u - cu) * (u - cu) + (w - cv) * (w - cv)) > rMorro * 1.3f) ++lejos;
    }
    CHECK(n > 0);
    CHECK(lejos == 0);
}

TEST_CASE("AI simulator: la documentacion del pecari vive en Mamiferos/Pecaris") {
    const std::string r = raizProyecto();
    REQUIRE(!r.empty());
    const std::string d = r + "AI simulator/Mamiferos/Pecaris/";
    for (const char* n : { "10_PECARI_BIOLOGIA.json", "11_PECARI_IA.json", "12_PECARI_TRAZABILIDAD.json",
                           "13_PECARI_ANATOMIA.json", "14_PECARI_INVESTIGACION_2026.json", "PecariModelo3D.h",
                           "Pecari tajacu texture map.webp", "00_LEEME_PECARIS.txt" }) {
        INFO(n);
        CHECK(existe(d + n));
    }
    // Y ya no en la carpeta de arriba (se movieron, no se copiaron).
    CHECK(!existe(r + "AI simulator/Mamiferos/10_PECARI_BIOLOGIA.json"));
    CHECK(!existe(r + "AI simulator/Mamiferos/PecariModelo3D.h"));
}

TEST_CASE("Atlas pecari: coste MEDIDO de las UV (memoria y tiempo)") {
    // Para el informe: lo que cuestan las UV por especie (las 20 mallas de la
    // cache: 5 etapas x 4 LOD) y cuanto tarda calcularlas una vez.
    for (int e = 0; e < 2; ++e) {
        CacheMallas cache;
        const EspecieAnimal esp = e ? EspecieAnimal::PECARI_LABIADO : EspecieAnimal::PECARI_COLLAR;
        size_t bytesUV = 0, bytesMalla = 0;
        for (int etapa = 0; etapa <= 4; ++etapa)
            for (int lod = 0; lod <= 3; ++lod) {
                const MallaAnimal* m = cache.obtener(esp, etapa, lod);
                REQUIRE(m);
                bytesUV += m->bytesUV();
                bytesMalla += m->bytes();
            }
        const MallaAnimal* m0 = cache.obtener(esp, 3, 0);
        const MallaAnimal* m3 = cache.obtener(esp, 3, 3);
        MallaAnimal copia = *m0;
        const ParametrosPecari p = Especies::aplicarEdad(CacheMallas::parametrosDe(esp), 3);
        const auto t0 = std::chrono::steady_clock::now();
        constexpr int N = 50;
        for (int i = 0; i < N; ++i) CalcularUVPecari(copia, p, AtlasPecariDe(e));
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / N;
        MESSAGE("especie ", e, ": LOD0 ", m0->triangulos(), " tri / ", m0->vertices.size(), " vert, LOD3 ",
                m3->triangulos(), " tri; UV de las 20 mallas ", bytesUV / 1024, " KB (mallas ", bytesMalla / 1024,
                " KB); CalcularUVPecari LOD0 ", ms, " ms");
        CHECK(ms < 20.0);              // se paga una vez por malla, no por frame
        CHECK(bytesUV < 1024 * 1024);  // menos de 1 MB por especie
    }
}
