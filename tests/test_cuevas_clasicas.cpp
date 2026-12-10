#include <doctest/doctest.h>
#include "terrain/ChunkGenerator.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <vector>

// ============================================================================
// ⭐ CUEVAS CLASICAS (gusanos tipo MC Beta) Y BARRANCOS EROSIONADOS
// ============================================================================
// PEDIDO: "has que se generen cuevas como las de minecraft en versiones viejas,
// con entradas abiertas y que las grietas gigantes sean mas realistas y con
// erocion etc"
//
// Lo que se fija aqui (ver src/terrain/CuevasClasicas.h):
//   1. Determinismo: misma semilla -> mismo perfil, se pida en el orden que se
//      pida (la cache por hilo no puede cambiar el resultado).
//   2. Costuras: un gusano que nace en un chunk talla IGUAL en el vecino.
//   3. Bocas: hay entradas abiertas en tierra seca, y NINGUNA bajo el agua,
//      en un cauce, en la playa o en un lago. Y ni una celda tallada pegada
//      al agua de superficie.
//   4. Barrancos: perfil en V (ancho arriba), ancho variable a lo largo,
//      repisas y canchal de grava.
//   5. La bedrock no se toca.
//   6. Tiempo de generacion (informativo).

using namespace TerrainGen;

namespace {

CuevasClasicas::Columna columnaSeca(int sup) {
    CuevasClasicas::Columna c;
    c.surfaceY = sup;
    c.sueloSeco = true;
    return c;
}

bool mismoPerfil(const CuevasClasicas::Perfil& a, const CuevasClasicas::Perfil& b) {
    for (int y = 0; y < CuevasClasicas::ALTO; ++y)
        if (a.en(y) != b.en(y)) return false;
    return true;
}

// Un trozo de mundo generado con el generador REAL, para las pruebas que
// necesitan ver bloques (bocas abiertas, fugas de agua).
struct Region {
    static constexpr int H = 200;
    int nch, nx, baseChunk;
    std::vector<uint16_t> b;
    std::vector<ColumnData> col;
    uint16_t& at(int x, int z, int y) { return b[((size_t)x * nx + z) * H + y]; }

    Region(const ChunkGenerator& gen, int baseCh, int n) : nch(n), nx(n * 16), baseChunk(baseCh) {
        b.assign((size_t)nx * nx * H, 0);
        col.resize((size_t)nx * nx);
        struct W {
            Region* r; int ox, oz;
            void Set(int lx, int y, int lz, Blocks::Id id) {
                if (y >= 0 && y < H) r->at(ox + lx, oz + lz, y) = (uint16_t)id;
            }
        };
        for (int cx = 0; cx < n; ++cx)
            for (int cz = 0; cz < n; ++cz) {
                W w{this, cx * 16, cz * 16};
                for (int x = 0; x < 16; ++x)
                    for (int z = 0; z < 16; ++z) {
                        const int wx = (baseCh + cx) * 16 + x, wz = (baseCh + cz) * 16 + z;
                        col[(size_t)(cx * 16 + x) * nx + cz * 16 + z] =
                            gen.GenerateColumn(w, wx, wz, x, z, 512);
                    }
            }
    }
    int wx(int x) const { return baseChunk * 16 + x; }
};

bool esAgua(uint16_t v) {
    return v == Blocks::WATER || Compuesto::Agua::esAgua((BlockType)v);
}

} // namespace

// ============================================================================
// 1. DETERMINISMO
// ============================================================================

TEST_CASE("Clasicas: misma semilla, mismo perfil, en cualquier orden") {
    // b recorre al reves: su cache por hilo se llena en otro orden. Si la cache
    // influyera en el resultado, aqui saldria.
    CaveGenerator a(31337), b(31337);
    std::vector<CuevasClasicas::Perfil> pa;
    const CuevasClasicas::Columna c = columnaSeca(90);
    for (int x = -96; x < 96; x += 3)
        for (int z = -96; z < 96; z += 5) {
            pa.emplace_back();
            a.Clasicas().TallarColumna(x, z, c, pa.back());
        }

    long celdas = 0;
    // Reconstruye la misma lista de coordenadas, recorrida al reves.
    std::vector<std::pair<int,int>> coords;
    for (int x = -96; x < 96; x += 3)
        for (int z = -96; z < 96; z += 5) coords.push_back({x, z});
    REQUIRE(coords.size() == pa.size());
    int distintos = 0;
    for (size_t k = coords.size(); k-- > 0;) {
        CuevasClasicas::Perfil pb;
        b.Clasicas().TallarColumna(coords[k].first, coords[k].second, c, pb);
        if (!mismoPerfil(pa[k], pb)) ++distintos;
        for (int y = 0; y < CuevasClasicas::ALTO; ++y) if (pb.en(y)) ++celdas;
    }
    INFO("celdas talladas en la muestra: ", celdas);
    CHECK(distintos == 0);
    CHECK(celdas > 0);   // que la muestra haya visto cuevas de verdad
}

TEST_CASE("Clasicas: semillas distintas dan cuevas distintas") {
    CaveGenerator a(1), b(2);
    int ta = 0, ba = 0, tb = 0, bb = 0;
    a.Clasicas().Contar(0, 0, ta, ba);
    b.Clasicas().Contar(0, 0, tb, bb);
    std::vector<CuevasClasicas::Nodo> na = a.Clasicas().NodosTunel(0, 0);
    std::vector<CuevasClasicas::Nodo> nb = b.Clasicas().NodosTunel(0, 0);
    bool iguales = na.size() == nb.size();
    for (size_t i = 0; iguales && i < na.size(); ++i)
        iguales = na[i].x == nb[i].x && na[i].y == nb[i].y && na[i].z == nb[i].z;
    CHECK_FALSE(iguales);
}

// ============================================================================
// 2. COSTURAS ENTRE CHUNKS
// ============================================================================

TEST_CASE("Clasicas: un gusano que cruza la frontera talla igual en los dos chunks") {
    // La prueba EXACTA: todo nodo del chunk A que toca el area del chunk B
    // tiene que estar, bit a bit, en la lista de B. Si el gusano dependiera
    // del chunk que se talla (los dos bugs de MC que se evitaron), aqui
    // faltarian nodos o saldrian desplazados.
    CaveGenerator g(4242);
    const CuevasClasicas& k = g.Clasicas();
    long compartidos = 0, faltan = 0, compartidosB = 0, faltanB = 0;

    for (int cx = -3; cx < 3; ++cx)
        for (int cz = -3; cz < 3; ++cz) {
            const int vx[2] = {1, 0}, vz[2] = {0, 1};
            for (int dir = 0; dir < 2; ++dir) {
                const int bx = cx + vx[dir], bz = cz + vz[dir];
                const double ccx = bx * 16 + 8.0, ccz = bz * 16 + 8.0;

                const auto A = k.NodosTunel(cx, cz);
                const auto B = k.NodosTunel(bx, bz);
                for (const auto& n : A) {
                    if (!(n.x >= ccx - 8.0 - n.rh && n.x <= ccx + 8.0 + n.rh &&
                          n.z >= ccz - 8.0 - n.rh && n.z <= ccz + 8.0 + n.rh)) continue;
                    ++compartidos;
                    bool esta = false;
                    for (const auto& m : B)
                        if (m.x == n.x && m.y == n.y && m.z == n.z && m.rh == n.rh && m.rv == n.rv) { esta = true; break; }
                    if (!esta) ++faltan;
                }

                const auto RA = k.NodosBarranco(cx, cz);
                const auto RB = k.NodosBarranco(bx, bz);
                for (const auto& n : RA) {
                    const double mg = n.rh * 2.0 + 4.0;
                    if (!(n.x >= ccx - 8.0 - mg && n.x <= ccx + 8.0 + mg &&
                          n.z >= ccz - 8.0 - mg && n.z <= ccz + 8.0 + mg)) continue;
                    ++compartidosB;
                    bool esta = false;
                    for (const auto& m : RB)
                        if (m.x == n.x && m.z == n.z && m.suelo == n.suelo && m.alto == n.alto && m.rh == n.rh) { esta = true; break; }
                    if (!esta) ++faltanB;
                }
            }
        }

    INFO("nodos de tunel compartidos ", compartidos, " (faltan ", faltan, "); de barranco ",
         compartidosB, " (faltan ", faltanB, ")");
    REQUIRE(compartidos > 50);   // la muestra cruza fronteras de verdad
    CHECK(faltan == 0);
    CHECK(faltanB == 0);
}

TEST_CASE("Clasicas: el hueco sigue al otro lado de la frontera") {
    // La consecuencia visible: una celda tallada en la ultima columna de un
    // chunk tiene casi siempre hueco al lado en la primera del vecino (y lo
    // mismo que entre dos columnas cualesquiera del interior).
    CaveGenerator g(4242);
    const CuevasClasicas::Columna c = columnaSeca(95);
    auto continuidad = [&](int off) {
        long celdas = 0, siguen = 0;
        for (int ch = -6; ch < 6; ++ch)
            for (int z = -96; z < 96; ++z) {
                const int x = ch * 16 + off;
                CuevasClasicas::Perfil p0, p1;
                g.Clasicas().TallarColumna(x, z, c, p0);
                g.Clasicas().TallarColumna(x + 1, z, c, p1);
                for (int y = p0.yMin; y <= p0.yMax; ++y) {
                    if (p0.en(y) != CuevasClasicas::TUNEL) continue;
                    ++celdas;
                    if (p1.en(y) || p1.en(y - 1) || p1.en(y + 1)) ++siguen;
                }
            }
        return celdas ? (double)siguen / celdas : 0.0;
    };
    const double frontera = continuidad(15);   // 15 | 16: cruza chunk
    const double interior = continuidad(7);    //  7 | 8 : mismo chunk
    INFO("continuidad en frontera ", frontera, " interior ", interior);
    CHECK(frontera > 0.80);
    CHECK(std::fabs(frontera - interior) < 0.08);
}

// ============================================================================
// 3. BOCAS ABIERTAS, PERO NUNCA BAJO EL AGUA
// ============================================================================

TEST_CASE("Clasicas: ninguna boca bajo el mar, en un cauce, en la playa o en un lago") {
    const int SEED = 12345;
    TerrainGenerator terreno(SEED);
    CaveGenerator cuevas(SEED);

    long conAgua = 0, violaciones = 0, secas = 0, secasAbiertas = 0;
    for (int x = -400; x < 400; x += 4)
        for (int z = -400; z < 400; z += 4) {
            const ColumnData col = terreno.GetColumnData((float)x, (float)z);
            const int sy = col.surfaceHeight;
            const CuevasClasicas::Columna c = ChunkGenerator::InfoCuevasClasicas(col, sy);
            CuevasClasicas::Perfil p;
            cuevas.Clasicas().TallarColumna(x, z, c, p);

            if (c.sueloSeco) {
                ++secas;
                if (p.en(sy)) ++secasAbiertas;
                continue;
            }
            ++conAgua;
            // Techo de la columna con agua: el margen, la losa del lecho o la
            // losa doble de la orilla. Nada por encima.
            int techo = sy - CaveGenerator::SURFACE_MARGIN;
            if (col.isRiverBed) techo = sy - CaveGenerator::LOSA_LECHO;
            if (c.cercaAgua) techo = sy - 2 * CaveGenerator::LOSA_LECHO;
            for (int y = techo + 1; y <= sy + 2; ++y)
                if (p.en(y)) { ++violaciones; break; }
        }

    INFO("columnas con agua ", conAgua, " violaciones ", violaciones,
         " | secas ", secas, " abiertas ", secasAbiertas);
    REQUIRE(conAgua > 1000);
    CHECK(violaciones == 0);
    // Y en tierra seca SI hay bocas.
    CHECK(secasAbiertas > 0);
}

TEST_CASE("Clasicas: hay bocas abiertas en el mundo generado, y ninguna fuga de agua") {
    // Generador completo sobre 12x12 chunks de una zona de tierra firme.
    ChunkGenerator gen(4242);
    Region r(gen, -30, 12);
    const int NX = r.nx;

    std::vector<uint8_t> abierta((size_t)NX * NX, 0);
    long bocas = 0, fugas = 0, celdasClasicas = 0;
    for (int x = 1; x < NX - 1; ++x)
        for (int z = 1; z < NX - 1; ++z) {
            const ColumnData& col = r.col[(size_t)x * NX + z];
            const int sy = col.surfaceHeight;
            if (sy >= Region::H - 2) continue;
            const CuevasClasicas::Columna c = ChunkGenerator::InfoCuevasClasicas(col, sy);
            CuevasClasicas::Perfil p;
            gen.Caves().Clasicas().TallarColumna(r.wx(x), r.wx(z), c, p);

            if (p.en(sy) && r.at(x, z, sy) == Blocks::AIR) {
                ++bocas;
                abierta[(size_t)x * NX + z] = 1;
            }
            for (int y = p.yMin; y <= p.yMax; ++y) {
                if (!p.en(y)) continue;
                ++celdasClasicas;
                // ¿Agua de SUPERFICIE (mar, rio, lago) pegada a esta celda?
                bool fuga = esAgua(r.at(x, z, y + 1)) && y + 1 > sy;
                const int dx[4] = {1, -1, 0, 0}, dz[4] = {0, 0, 1, -1};
                for (int k = 0; k < 4 && !fuga; ++k) {
                    const int a = x + dx[k], b = z + dz[k];
                    fuga = esAgua(r.at(a, b, y)) &&
                           y > r.col[(size_t)a * NX + b].surfaceHeight;
                }
                if (fuga) ++fugas;
            }
        }

    // Bocas = grupos conexos de columnas abiertas.
    long grupos = 0;
    std::vector<int> pila;
    for (int i = 0; i < NX * NX; ++i) {
        if (abierta[i] != 1) continue;
        ++grupos;
        pila.push_back(i);
        abierta[i] = 2;
        while (!pila.empty()) {
            const int j = pila.back(); pila.pop_back();
            const int x = j / NX, z = j % NX;
            const int dx[4] = {1, -1, 0, 0}, dz[4] = {0, 0, 1, -1};
            for (int k = 0; k < 4; ++k) {
                const int a = x + dx[k], b = z + dz[k];
                if (a < 0 || b < 0 || a >= NX || b >= NX) continue;
                const int q = a * NX + b;
                if (abierta[q] == 1) { abierta[q] = 2; pila.push_back(q); }
            }
        }
    }

    printf("[CUEVAS CLASICAS] 144 chunks: %ld celdas talladas, %ld columnas de boca en %ld bocas, %ld fugas\n",
           celdasClasicas, bocas, grupos, fugas);
    INFO("bocas ", grupos, " columnas ", bocas, " fugas ", fugas);
    CHECK(celdasClasicas > 10000);
    // MEDIDO: 38 bocas en 256 chunks de esta zona (~1 cada 7 chunks). Se
    // exige una fraccion holgada en 144.
    CHECK(grupos >= 6);
    CHECK(fugas == 0);
}

// ============================================================================
// 4. BARRANCOS EROSIONADOS
// ============================================================================

namespace {

// Ancho tallado (BARRANCO o GRAVA) a la cota y, sobre la perpendicular al
// cauce que pasa por el nodo, contando celdas contiguas desde el centro.
int anchoEn(const CuevasClasicas& k, const CuevasClasicas::NodoBarranco& n,
            float px, float pz, int y, int sup) {
    const CuevasClasicas::Columna c = columnaSeca(sup);
    auto tallada = [&](int s) {
        const int wx = (int)std::floor(n.x + px * s), wz = (int)std::floor(n.z + pz * s);
        CuevasClasicas::Perfil p;
        k.TallarColumna(wx, wz, c, p);
        const uint8_t q = p.en(y);
        return q == CuevasClasicas::BARRANCO || q == CuevasClasicas::GRAVA;
    };
    if (!tallada(0)) return 0;
    int ancho = 1;
    for (int s = 1; s < 40 && tallada(s); ++s) ++ancho;
    for (int s = -1; s > -40 && tallada(s); --s) ++ancho;
    return ancho;
}

} // namespace

TEST_CASE("Clasicas: los barrancos son V erosionadas, no rajas rectas") {
    CaveGenerator g(4242);
    const CuevasClasicas& k = g.Clasicas();

    // El chunk con mas nodos de barranco de una zona amplia.
    int mejorCx = 0, mejorCz = 0; size_t mejorN = 0;
    for (int cx = -24; cx < 24; cx += 2)
        for (int cz = -24; cz < 24; cz += 2) {
            const size_t n = k.NodosBarranco(cx, cz).size();
            if (n > mejorN) { mejorN = n; mejorCx = cx; mejorCz = cz; }
        }
    REQUIRE(mejorN >= 20);
    const auto nodos = k.NodosBarranco(mejorCx, mejorCz);

    // Terreno plano muy alto: el barranco queda enterrado y se mide su
    // seccion completa sin que la superficie la recorte.
    const int SUP = 125;
    double sumaAbajo = 0, sumaArriba = 0;
    std::vector<double> anchosMedios;
    int muestras = 0;
    for (size_t i = 2; i + 2 < nodos.size(); i += 2) {
        const auto& n = nodos[i];
        if (n.alto < 25.0f) continue;
        const float dx = nodos[i + 2].x - nodos[i - 2].x, dz = nodos[i + 2].z - nodos[i - 2].z;
        const float L = std::sqrt(dx * dx + dz * dz);
        if (L < 1.0f) continue;
        const float px = -dz / L, pz = dx / L;
        const int abajo  = anchoEn(k, n, px, pz, (int)(n.suelo + 0.15f * n.alto), SUP);
        const int arriba = anchoEn(k, n, px, pz, (int)(n.suelo + 0.70f * n.alto), SUP);
        if (abajo == 0 || arriba == 0) continue;   // el centro cae en otro nodo
        sumaAbajo += abajo; sumaArriba += arriba;
        anchosMedios.push_back((double)anchoEn(k, n, px, pz, (int)(n.suelo + 0.5f * n.alto), SUP));
        ++muestras;
    }
    REQUIRE(muestras >= 5);
    const double mAbajo = sumaAbajo / muestras, mArriba = sumaArriba / muestras;

    // Variacion del ancho a lo largo del cauce (coeficiente de variacion).
    double media = 0; for (double a : anchosMedios) media += a; media /= anchosMedios.size();
    double var = 0; for (double a : anchosMedios) var += (a - media) * (a - media);
    const double cv = std::sqrt(var / anchosMedios.size()) / (media > 0 ? media : 1);

    printf("[BARRANCOS] %d secciones: ancho al 15%% = %.1f, al 70%% = %.1f, CV a lo largo = %.2f\n",
           muestras, mAbajo, mArriba, cv);
    INFO("ancho abajo ", mAbajo, " arriba ", mArriba, " cv ", cv);
    // PERFIL EN V: arriba bastante mas ancho que abajo.
    CHECK(mArriba > 1.5 * mAbajo);
    // ANCHO VARIABLE a lo largo: no es un tubo de seccion constante.
    CHECK(cv > 0.08);
}

TEST_CASE("Clasicas: los barrancos tienen repisas y canchal de grava") {
    CaveGenerator g(4242);
    const CuevasClasicas& k = g.Clasicas();
    const CuevasClasicas::Columna c = columnaSeca(110);

    long barranco = 0, grava = 0, repisas = 0;
    for (int cx = -24; cx < 24; cx += 3)
        for (int cz = -24; cz < 24; cz += 3) {
            if (k.NodosBarranco(cx, cz).empty()) continue;
            for (int x = 0; x < 16; ++x)
                for (int z = 0; z < 16; ++z) {
                    CuevasClasicas::Perfil p;
                    k.TallarColumna(cx * 16 + x, cz * 16 + z, c, p);
                    int fondo = -1;
                    for (int y = p.yMin; y <= p.yMax; ++y) {
                        const uint8_t q = p.en(y);
                        if (q == CuevasClasicas::BARRANCO) ++barranco;
                        if (q == CuevasClasicas::GRAVA) ++grava;
                        if (q == CuevasClasicas::BARRANCO || q == CuevasClasicas::GRAVA) {
                            if (fondo < 0) fondo = y;
                            // Repisa: celda de barranco con roca debajo, por
                            // encima del fondo de la columna.
                            else if (p.en(y - 1) == CuevasClasicas::NADA) ++repisas;
                        }
                    }
                }
        }
    INFO("barranco ", barranco, " grava ", grava, " repisas ", repisas);
    REQUIRE(barranco > 1000);
    CHECK(grava > 0);
    CHECK(repisas > 0);
    // La grava es un detalle, no un relleno.
    CHECK(grava < barranco / 4);
}

// ============================================================================
// 5. BEDROCK
// ============================================================================

TEST_CASE("Clasicas: nada se talla por debajo de CAVE_MIN_Y, y la bedrock sigue entera") {
    CaveGenerator g(777);
    CuevasClasicas::Columna c = columnaSeca(80);
    c.caveMinY = CaveGenerator::CAVE_MIN_Y;
    long celdas = 0, bajoMinimo = 0;
    for (int x = -160; x < 160; x += 2)
        for (int z = -160; z < 160; z += 2) {
            CuevasClasicas::Perfil p;
            g.Clasicas().TallarColumna(x, z, c, p);
            for (int y = 0; y < CuevasClasicas::ALTO; ++y) {
                if (!p.en(y)) continue;
                ++celdas;
                if (y < CaveGenerator::CAVE_MIN_Y) ++bajoMinimo;
            }
        }
    REQUIRE(celdas > 0);
    CHECK(bajoMinimo == 0);

    // Y en el mundo generado, la cota 0 es siempre bedrock.
    ChunkGenerator gen(777);
    Region r(gen, 0, 3);
    long rotas = 0;
    for (int x = 0; x < r.nx; ++x)
        for (int z = 0; z < r.nx; ++z)
            if (r.at(x, z, 0) != Blocks::BEDROCK) ++rotas;
    CHECK(rotas == 0);
}

// ============================================================================
// 6. TIEMPO (informativo: el CHECK es solo un techo muy holgado)
// ============================================================================

TEST_CASE("Clasicas: coste de generacion por chunk") {
    ChunkGenerator gen(12345);
    // Calentar.
    { Region r(gen, 40, 1); (void)r; }
    const auto t0 = std::chrono::high_resolution_clock::now();
    Region r(gen, -4, 8);
    const auto t1 = std::chrono::high_resolution_clock::now();
    const double msChunk = std::chrono::duration<double, std::milli>(t1 - t0).count() / 64.0;

    // Solo el tallado clasico (con la construccion de la cache por chunk).
    CaveGenerator cuevas(54321);
    const CuevasClasicas::Columna c = columnaSeca(90);
    const auto t2 = std::chrono::high_resolution_clock::now();
    long celdas = 0;
    for (int cx = 0; cx < 8; ++cx)
        for (int cz = 0; cz < 8; ++cz)
            for (int x = 0; x < 16; ++x)
                for (int z = 0; z < 16; ++z) {
                    CuevasClasicas::Perfil p;
                    cuevas.Clasicas().TallarColumna(cx * 16 + x, cz * 16 + z, c, p);
                    if (p.yMax >= p.yMin) celdas += p.yMax - p.yMin + 1;
                }
    const auto t3 = std::chrono::high_resolution_clock::now();
    const double msClasica = std::chrono::duration<double, std::milli>(t3 - t2).count() / 64.0;

    printf("[CUEVAS CLASICAS] generacion completa %.2f ms/chunk; tallado clasico solo %.3f ms/chunk (%ld celdas en rango)\n",
           msChunk, msClasica, celdas);
    CHECK(msClasica < 20.0);
}
