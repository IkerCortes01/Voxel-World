#include <doctest/doctest.h>
#include "fauna/PecariMundo.h"
#include "fauna/PecariEspecies.h"
#include "BlockType.h"
#include "CatalogoCreativo.h"
#include "ui/NombreItem.h"
#include "../AI simulator/Mamiferos/Pecaris/TayassuModelo3D.h"
#include <cmath>
#include <cstring>
#include <vector>

// ============================================================================
// ⭐ EL PECARI DE LABIOS BLANCOS (Tayassu pecari), 2026-12-17
// ============================================================================
// PEDIDO: "ahora anade otro, el Pecari de labios blancos" ... "como SEGUNDA
// ESPECIE sobre el mismo motor de pecari, sin duplicar codigo". Se comprueba:
//   1. la tabla cae dentro de la ficha y el de collar no cambia;
//   2. la malla es la MISMA generada con otros parametros, y mas grande;
//   3. solo nace en bosque, en manadas de 18-30, y es MUY escaso;
//   4. el agente, el cadaver y el dibujo llevan su especie de punta a punta;
//   5. sus dos ids van al FINAL del enum y entran en el creativo (VARIOS).
// ============================================================================

using namespace Fauna;
using namespace TerrainGen;

namespace {
class LlanoLabios : public IPecariMundo {
public:
    BiomeType bioma = BIOME_FOREST;
    float alturaSuelo(int, int) const override { return 64.0f; }
    BiomeType biomaEn(int, int) const override { return bioma; }
    float pendienteEn(int, int) const override { return 0.0f; }
    bool esSolido(int, int y, int) const override { return y < 64; }
};
}

TEST_CASE("Labios blancos: la tabla cae dentro de la ficha") {
    const EspeciePecari& l = EspeciePecariDe(ESPECIE_PECARI_LABIOS);
    const EspeciePecari& c = EspeciePecariDe(ESPECIE_PECARI_COLLAR);
    CHECK(std::strcmp(l.cientifico, "Tayassu pecari") == 0);
    CHECK(l.atlas == 1);
    CHECK(c.atlas == 0);
    CHECK(l.largoMinM == doctest::Approx(0.90f));
    CHECK(l.largoMaxM == doctest::Approx(1.30f));
    CHECK(l.masaMinKg == doctest::Approx(25.0f));
    CHECK(l.masaMaxKg == doctest::Approx(45.0f));
    CHECK(l.diurno);                                  // la ficha: DIURNO (no nocturno)
    CHECK(l.manadaJuegoMin >= 18);
    CHECK(l.manadaJuegoMax <= 30);                    // tope de rendimiento
    CHECK(l.manadaJuegoMax > c.manadaJuegoMax);       // manada mayor que la del de collar
    CHECK(l.dispersionBloques < c.dispersionBloques); // y mas compacta
    CHECK(l.sesgoAudacia > 0.0f);                     // mas defensivo
    CHECK(c.sesgoAudacia == 0.0f);                    // el de collar NO cambia
    CHECK(l.defensaEnGrupo);
    CHECK(l.vocalizacionGrupo);
    // Un id fuera de rango no lee fuera de la tabla.
    CHECK(&EspeciePecariDe(200) == &EspeciePecariDe(ESPECIE_PECARI_COLLAR));
}

TEST_CASE("Labios blancos: misma malla, otros parametros, mas grande") {
    const ParametrosPecari l = Especies::pecariLabiado();
    CHECK(l.largoCuerpo >= Tayassu::LARGO_MIN_M);
    CHECK(l.largoCuerpo <= Tayassu::LARGO_MAX_M);
    CHECK(l.alturaCruz >= Tayassu::CRUZ_MIN_M);
    CHECK(l.alturaCruz <= Tayassu::CRUZ_MAX_M);
    CHECK(l.largoCuerpo == doctest::Approx(Tayassu::LARGO_CUERPO_M));
    CHECK(l.largoCola == doctest::Approx(Tayassu::LARGO_COLA_M));

    CacheMallas cache;
    const MallaAnimal* a = cache.obtener(EspecieAnimal::PECARI_COLLAR, 3, 0);
    const MallaAnimal* b = cache.obtener(EspecieAnimal::PECARI_LABIADO, 3, 0);
    REQUIRE(a); REQUIRE(b);
    CHECK(b->maximo.z - b->minimo.z > a->maximo.z - a->minimo.z);
    CHECK(b->maximo.y > a->maximo.y);
    // Mismo generador: misma topologia de piezas (solo cambian medidas).
    CHECK(b->vertices.size() == a->vertices.size());
    CHECK(b->indices.size() == a->indices.size());
    CHECK(b->tieneUV());
}

TEST_CASE("Labios blancos: solo en bosque, en manadas de 18-30, y muy escaso") {
    PecariSpawn s(12345);
    int labios = 0, collar = 0, fueraDeRango = 0;
    for (int x = 0; x < 3072; ++x)
        for (int z = 0; z < 3072; ++z) {
            const ManadaSpawn ml = s.ConsultarManadaLabios(x, z, BIOME_FOREST, 64.0f, 0.0f);
            if (ml.existe) {
                ++labios;
                if (ml.miembros < 18 || ml.miembros > 30) ++fueraDeRango;
                CHECK(ml.especie == ESPECIE_PECARI_LABIOS);
            }
            if (s.ConsultarManada(x, z, BIOME_FOREST, 64.0f, 0.0f).existe) ++collar;
        }
    MESSAGE("manadas en 3072x3072 bloques de bosque: collar ", collar, ", labios ", labios);
    CHECK(labios > 0);                  // escaso, pero existe
    CHECK(labios * 10 < collar);        // al menos 10 veces menos manadas
    CHECK(fueraDeRango == 0);

    // Fuera del bosque no nace nunca: ni en ocotal, ni en desierto, ni en llano.
    int fuera = 0;
    for (BiomeType b : { BIOME_DESERT, BIOME_PLAINS, BIOME_MOUNTAINS, BIOME_OCOTAL_MIXTO, BIOME_BEACH })
        for (int x = 0; x < 1536; ++x)
            for (int z = 0; z < 1536; ++z)
                if (s.ConsultarManadaLabios(x, z, b, 64.0f, 0.0f).existe) ++fuera;
    CHECK(fuera == 0);
}

TEST_CASE("Labios blancos: el huevo, el cadaver y el dibujo llevan su especie") {
    MundoPecaries m(7);
    LlanoLabios mundo;
    const int id = m.soltarUno(0.5f, 0.5f, EtapaPecari::ADULTO, mundo, -1,
                               std::numeric_limits<float>::quiet_NaN(), ESPECIE_PECARI_LABIOS);
    REQUIRE(id >= 0);
    const int idC = m.soltarUno(3.5f, 0.5f, EtapaPecari::ADULTO, mundo);   // el de siempre
    REQUIRE(idC >= 0);
    int vistosL = 0, vistosC = 0;
    for (const PecariAgente& a : m.agentes()) {
        if (a.id == id) { CHECK(a.especie == ESPECIE_PECARI_LABIOS); ++vistosL; }
        if (a.id == idC) {
            CHECK(a.especie == ESPECIE_PECARI_COLLAR);
            CHECK(a.audacia == doctest::Approx(AudaciaDeSemilla(a.semilla)));   // IA del de collar intacta
            ++vistosC;
        }
    }
    CHECK(vistosL == 1); CHECK(vistosC == 1);

    m.soltarCadaver(6.5f, 64.0f, 0.5f, 0.0f, 0.0f, 0.0f, 99u, ESPECIE_PECARI_LABIOS);
    CHECK(m.especieDeCadaver(0) == ESPECIE_PECARI_LABIOS);
    CHECK(m.especieDeCadaver(-1) == ESPECIE_PECARI_COLLAR);

    CacheMallas cache;
    std::vector<MundoPecaries::InstanciaDibujo> inst;
    m.prepararDibujo(inst, cache, 0.0f, -10.0f, 0.0f, 1.0f, 200.0f);
    int atlasL = 0, atlasC = 0;
    for (const auto& d : inst) {
        if (d.especieAtlas == 1) { ++atlasL; CHECK(d.especie == ESPECIE_PECARI_LABIOS); }
        else ++atlasC;
    }
    CHECK(atlasL == 2);   // el vivo y el cadaver
    CHECK(atlasC == 1);

    // La manada con SHIFT del huevo: todos de su especie.
    const int puestos = m.soltarManada(40.0f, 40.0f, 18, mundo,
                                       std::numeric_limits<float>::quiet_NaN(), ESPECIE_PECARI_LABIOS);
    CHECK(puestos == 18);
    int deLabios = 0;
    for (const PecariAgente& a : m.agentes()) if (a.especie == ESPECIE_PECARI_LABIOS) ++deLabios;
    CHECK(deLabios == 19);
}

TEST_CASE("Labios blancos: sus ids van al final del enum y al creativo") {
    // Detras de los cadaveres de colibri (437-439), que entraron antes: 440 y 441.
    CHECK((int)BLOCK_HUEVO_PECARI_LABIOS == (int)BLOCK_CADAVER_COLIBRI_BERILO + 1);
    CHECK((int)BLOCK_HUEVO_PECARI_LABIOS == 440);
    CHECK((int)BLOCK_CADAVER_PECARI_LABIOS == (int)BLOCK_HUEVO_PECARI_LABIOS + 1);
    CHECK((int)BLOCK_TYPE_MAX == (int)BLOCK_CADAVER_PECARI_LABIOS);
    CHECK(esHuevoDeSpawn(BLOCK_HUEVO_PECARI_LABIOS));
    CHECK(esHuevoDePecari(BLOCK_HUEVO_PECARI_LABIOS));
    CHECK(esHuevoDePecari(BLOCK_HUEVO_PECARI));
    CHECK_FALSE(esHuevoDePecari(BLOCK_HUEVO_COLIBRI_BERILO));
    CHECK(esCadaverDePecari(BLOCK_CADAVER_PECARI_LABIOS));
    CHECK(esCadaverDePecari(BLOCK_CADAVER_PECARI));
    CHECK(especieDePecariItem(BLOCK_HUEVO_PECARI_LABIOS) == 1);
    CHECK(especieDePecariItem(BLOCK_CADAVER_PECARI_LABIOS) == 1);
    CHECK(especieDePecariItem(BLOCK_HUEVO_PECARI) == 0);
    CHECK(Catalogo::seccionDe(BLOCK_HUEVO_PECARI_LABIOS) == Catalogo::VARIOS);
    CHECK(Catalogo::seccionDe(BLOCK_CADAVER_PECARI_LABIOS) == Catalogo::VARIOS);
    const char* n = NombreItem::nombreDeItem(BLOCK_HUEVO_PECARI_LABIOS);
    REQUIRE(n);
    CHECK(std::strstr(n, "LABIOS BLANCOS") != nullptr);
    REQUIRE(NombreItem::nombreDeItem(BLOCK_CADAVER_PECARI_LABIOS));
}
