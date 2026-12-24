// ============================================================================
// PEDIDO: "arregla que el agua consume muchos fps, optimizacion y que el agua se
// mantenga super bien y no gaste nada, ademas elimina que las cascadas sean de
// montanas enteras y que jamas puedas aparecer en el oceano, rios y lugares no
// solidos al crear un mundo".
// ============================================================================

#include <doctest/doctest.h>
#include "FuenteMotor.h"   // el motor ya no es solo main.cpp (2026-12-23)

#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <random>
#include <string>
#include <vector>

#include "PalettedStorage.h"
#include "BloqueCompuesto.h"
#include "terrain/Aparicion.h"
#include "terrain/Hidrografia.h"

using TerrainGen::TerrainGenerator;

// ----------------------------------------------------------------------------
// 1. EL AGUA QUE PASA NO DEJA RASTRO EN LA PALETA
// ----------------------------------------------------------------------------
TEST_CASE("Agua ligera: la paleta del subchunk tira los volumenes de agua que ya no usa nadie") {
    PalettedSubChunk sub(BLOCK_AIR);
    for (int x = 0; x < 16; ++x)
        for (int z = 0; z < 16; ++z) sub.setBlock(x, 0, z, BLOCK_STONE);
    // Una inundacion: por cada celda de una capa pasan los 256 volumenes.
    for (int vuelta = 0; vuelta < 6; ++vuelta)
        for (int v = 1; v <= 256; ++v)
            for (int x = 0; x < 16; ++x)
                sub.setBlock(x, 1, (x + v) & 15, Compuesto::Agua::conVolumen(BLOCK_AIR, v));
    // Y se va: todo aire otra vez.
    for (int x = 0; x < 16; ++x)
        for (int z = 0; z < 16; ++z) sub.setBlock(x, 1, z, BLOCK_AIR);
    // Un bloque nuevo cualquiera da ocasion de limpiar.
    for (int k = 0; k < 40; ++k) sub.setBlock(k & 15, 5, k >> 4, Compuesto::Agua::conVolumen(BLOCK_AIR, 1 + k));
    // Sin la limpieza habria mas de 256 entradas (y los indices a 16 bits).
    CHECK(sub.getPaletteSize() <= 96);
    CHECK(sub.getMemoryUsage() < 4096 + 512 + sizeof(PalettedSubChunk));     // 8 bits por celda, no 16
    // Y no se ha perdido nada.
    for (int x = 0; x < 16; ++x)
        for (int z = 0; z < 16; ++z) {
            CHECK(sub.getBlock(x, 0, z) == BLOCK_STONE);
            CHECK(sub.getBlock(x, 1, z) == BLOCK_AIR);
        }
    for (int k = 0; k < 40; ++k) CHECK(sub.getBlock(k & 15, 5, k >> 4) == Compuesto::Agua::conVolumen(BLOCK_AIR, 1 + k));
}

TEST_CASE("Agua ligera: limpiar la paleta no cambia ni una celda") {
    PalettedSubChunk sub(BLOCK_AIR);
    std::vector<BlockType> espejo(4096, BLOCK_AIR);
    std::mt19937 azar(20261126u);
    for (int n = 0; n < 60000; ++n) {
        const int x = (int)(azar() & 15u), y = (int)(azar() & 15u), z = (int)(azar() & 15u);
        const unsigned dado = azar() % 10u;
        const BlockType b = dado == 0 ? BLOCK_STONE : (dado == 1 ? BLOCK_AIR
                              : Compuesto::Agua::conVolumen(BLOCK_AIR, 1 + (int)(azar() % 256u)));
        sub.setBlock(x, y, z, b);
        espejo[(size_t)(y * 256 + z * 16 + x)] = b;
    }
    int distintas = 0;
    for (int y = 0; y < 16; ++y)
        for (int z = 0; z < 16; ++z)
            for (int x = 0; x < 16; ++x)
                if (sub.getBlock(x, y, z) != espejo[(size_t)(y * 256 + z * 16 + x)]) ++distintas;
    CHECK(distintas == 0);
    // La paleta no pasa de lo que hay en uso mas lo que cabe entre dos limpiezas.
    CHECK(sub.getPaletteSize() <= 2 * 258);
    // Guardar y volver a cargar da lo mismo.
    std::vector<uint8_t> datos;
    sub.serialize(datos);
    size_t pos = 0;
    const PalettedSubChunk otra = PalettedSubChunk::deserialize(datos.data(), pos);
    for (int y = 0; y < 16; ++y)
        for (int z = 0; z < 16; ++z)
            for (int x = 0; x < 16; ++x) REQUIRE(otra.getBlock(x, y, z) == espejo[(size_t)(y * 256 + z * 16 + x)]);
}

// PEDIDO (2026-12-15): "que lo haga super rapido y fluido" (el agua al caer).
// MEDIDO: un chorro que baja por un subchunk deja ahi solo unas pocas celdas de
// agua y cambia sus volumenes en cada paso. La paleta se compactaba cada ~18
// escrituras y los indices iban y venian entre 4 y 8 bits (rehacer los 4096
// cada vez): 8 a 9 us por escritura, el 28% del tiempo del agua en el banco
// 'P'. Ahora el ancho de los indices no baila (antes: 145 cambios en esta
// prueba).
TEST_CASE("Agua ligera: un chorro que cambia de volumen no hace bailar el ancho de los indices") {
    PalettedSubChunk sub(BLOCK_AIR);
    for (int x = 0; x < 16; ++x)
        for (int z = 0; z < 16; ++z) sub.setBlock(x, 0, z, BLOCK_STONE);
    std::mt19937 azar(7u);
    std::vector<BlockType> espejo(16, BLOCK_AIR);
    int cambios = 0;
    bool ancho8 = sub.getMemoryUsage() >= 4096;
    for (int n = 0; n < 20000; ++n) {
        const int y = 1 + (int)(azar() % 15u);
        const BlockType b = Compuesto::Agua::conVolumen(BLOCK_AIR, 1 + (int)(azar() % 256u));
        sub.setBlock(5, y, 5, b);
        espejo[(size_t)y] = b;
        const bool ahora8 = sub.getMemoryUsage() >= 4096;
        if (ahora8 != ancho8) ++cambios;
        ancho8 = ahora8;
    }
    CHECK(cambios <= 2);
    for (int y = 1; y < 16; ++y) CHECK(sub.getBlock(5, y, 5) == espejo[(size_t)y]);
    CHECK(sub.getPaletteSize() <= 258);                 // y la paleta sigue sin crecer sin fin
}

// ----------------------------------------------------------------------------
// 2. SIN CASCADAS DEL TAMANO DE UNA MONTANA
// ----------------------------------------------------------------------------
// La cota de la lamina de un rio (no de un lago) en esta columna, o -1.
static int laminaDeRio(const TerrainGen::ColumnData& c) {
    if (c.lakeLevel >= 0 || c.isOcean) return -1;
    return c.riverLevel;
}

TEST_CASE("Agua ligera: el rio no sube por las montanas (ni hace escalones de agua)") {
    long long conRio = 0, cerradas = 0, pares = 0, fugas = 0;
    int saltoMax = 0, cotaMax = 0;
    double hondo = 0.0;
    for (int semilla : { 12345, 777, 2024 }) {
        const TerrainGenerator g(semilla);
        for (int x = -9000; x <= 9000; x += 29)
            for (int z = -9000; z <= 9000; z += 31) {
                const TerrainGen::ClimateData cl = g.Climate().GetClimateData((float)x, (float)z);
                const float bruto = g.Rivers().GetRiverStrength((float)x, (float)z, cl);
                if (bruto <= 0.0f) continue;
                const float fino = g.RiverStrengthAt((float)x, (float)z, cl);
                CHECK(fino <= bruto);
                if (bruto > 0.35f && fino <= 0.35f) ++cerradas;      // habia cauce y la ladera lo cerro
                const TerrainGen::ColumnData c = g.GetColumnData((float)x, (float)z);
                const int lamina = laminaDeRio(c);
                if (lamina < 0) continue;
                ++conRio;
                if (lamina > cotaMax) cotaMax = lamina;
                // La montana se decide por su altura (mas de 35 bloques de monte): ahi no hay rio.
                CHECK(c.biome != TerrainGen::BIOME_MOUNTAINS);
                CHECK(c.biome != TerrainGen::BIOME_MOUNTAIN_PEAKS);
                hondo += (double)(lamina - c.surfaceHeight);
                // La columna de al lado. Si tambien es agua (rio, lago o mar),
                // casi a la misma cota; si es tierra, su suelo llega a la
                // lamina: el agua no asoma de canto por ningun lado.
                const TerrainGen::ColumnData v = g.GetColumnData((float)(x + 1), (float)z);
                const int otra = v.lakeLevel >= 0 ? v.lakeLevel : (v.isOcean ? TerrainGenerator::SEA_LEVEL : v.riverLevel);
                if (otra < 0) {
                    if (v.surfaceHeight < lamina) ++fugas;
                    continue;
                }
                ++pares;
                const int salto = std::abs(lamina - otra);
                if (salto > saltoMax) saltoMax = salto;
            }
    }
    MESSAGE("columnas de rio=" << conRio << " cerradas por la ladera=" << cerradas
            << " pares=" << pares << " salto maximo=" << saltoMax << " cota maxima=" << cotaMax
            << " fugas=" << fugas << " hondo medio=" << (conRio ? hondo / (double)conRio : 0.0));
    CHECK(conRio > 2000);           // sigue habiendo rios
    CHECK(cerradas > 0);            // y habia cauces en las laderas, que ya no
    CHECK(saltoMax <= 1);           // nada de paredes de agua: como mucho, un bloque
    CHECK(fugas == 0);              // ni agua asomando de canto sobre la orilla
    // PEDIDO anterior, que sigue en pie: "los rios [...] en promedio de profundidad 9 bloques".
    CHECK(hondo / (double)conRio > 7.5);
    CHECK(hondo / (double)conRio < 10.5);
}

// ----------------------------------------------------------------------------
// 3. SE APARECE EN TIERRA FIRME
// ----------------------------------------------------------------------------
static bool esAguaLaColumna(const TerrainGenerator& g, int x, int z) {
    return PHWE::consultar(g, (float)x, (float)z).hayAgua();
}

TEST_CASE("Agua ligera: en un mundo nuevo se aparece en tierra firme, sea cual sea la semilla") {
    int lejos = 0;
    for (int semilla = 1; semilla <= 60; ++semilla) {
        const TerrainGenerator g(semilla * 7919);
        int x = 0, z = 0;
        REQUIRE(Aparicion::buscar(g, 0, 0, x, z));
        INFO("semilla " << semilla * 7919 << " sitio " << x << "," << z);
        const TerrainGen::ColumnData c = g.GetColumnData((float)x, (float)z);
        CHECK_FALSE(c.isOcean);
        CHECK_FALSE(c.isRiverBed);
        CHECK(c.lakeLevel < 0);
        CHECK(c.surfaceHeight >= TerrainGenerator::SEA_LEVEL + Aparicion::SOBRE_EL_MAR);
        // Ni agua en ella ni en ninguna columna a 4 bloques a la redonda.
        int mojadas = 0;
        for (int dx = -4; dx <= 4; ++dx)
            for (int dz = -4; dz <= 4; ++dz)
                if (esAguaLaColumna(g, x + dx, z + dz)) ++mojadas;
        CHECK(mojadas == 0);
        if (x * x + z * z > 32 * 32) ++lejos;
    }
    // El buscador de antes no pasaba de 32 bloques del origen: en estas semillas
    // habria dejado al jugador en el agua.
    MESSAGE("semillas en las que hubo que irse a mas de 32 bloques del origen: " << lejos << " de 60");
}

TEST_CASE("Agua ligera: aunque el origen caiga en el mar o en un rio, se sale a tierra") {
    const TerrainGenerator g(12345);
    int probados = 0;
    for (int x = -8000; x <= 8000 && probados < 40; x += 613)
        for (int z = -8000; z <= 8000 && probados < 40; z += 587) {
            if (!esAguaLaColumna(g, x, z)) continue;
            ++probados;
            int sx = 0, sz = 0;
            REQUIRE(Aparicion::buscar(g, x, z, sx, sz));
            INFO("desde " << x << "," << z << " a " << sx << "," << sz);
            CHECK(Aparicion::sitioFirme(g, (float)sx, (float)sz));
            CHECK_FALSE(esAguaLaColumna(g, sx, sz));
            CHECK((sx != x || sz != z));
        }
    CHECK(probados >= 20);
}

TEST_CASE("Agua ligera: el juego elige el sitio con el generador y no confunde un rio con suelo") {
#ifdef RAIZ_PROYECTO
    std::string raiz = RAIZ_PROYECTO;
    if (!raiz.empty() && raiz.back() != '/' && raiz.back() != '\\') raiz += '/';
    FuenteMotor::Flujo fm{raiz};
    REQUIRE(fm.good());
    const std::string m((std::istreambuf_iterator<char>(fm)), std::istreambuf_iterator<char>());
    // El sitio se elige antes de cargar chunks, y el jugador va alli.
    CHECK(m.find("Aparicion::buscar(gen->Terrain(), 0, 0, sx, sz)") != std::string::npos);
    CHECK(m.find("sitioDeAparicion = elegirSitioDeAparicion(g_gameState->world);") != std::string::npos);
    CHECK(m.find(": findSafeSpawn(g_gameState->world, sitioDeAparicion);") != std::string::npos);
    // El bloque exacto: cualquier agua (no solo la del mar) descarta la columna.
    const size_t f = m.find("static int alturaParaAparecer(World& world, int x, int z) {");
    REQUIRE(f != std::string::npos);
    const std::string cuerpo = m.substr(f, 1400);
    CHECK(cuerpo.find("if (esAguaCualquiera(b) || b == BLOCK_LAVA) return -1;") != std::string::npos);
    CHECK(cuerpo.find("if (esHojaDeArbol(b) || esTroncoDeArbol(b)) return -1;") != std::string::npos);
    // Y ya no queda el recurso de aparecer en el origen pase lo que pase.
    CHECK(m.find("Usando spawn de emergencia en Y=100") == std::string::npos);
    // El mallador mide la hondura de cada columna una sola vez.
    CHECK(m.find("auto honduraDeColumna = [&](int x, int y, int z, int ax, int az) -> int {") != std::string::npos);
#endif
}
