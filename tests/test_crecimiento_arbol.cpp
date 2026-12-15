// â­ CRECIMIENTO DE ARBOLES (src/CrecimientoArbol.h). PEDIDO: "con una
// tecnologia de creacion de formas aleatoria en cada arbol diferente, que si
// afectara en como la vida real crece".
#include "doctest/doctest.h"
#include "CrecimientoArbol.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <queue>
#include <set>
#include <tuple>
#include <vector>

namespace {
using Celda = std::tuple<int, int, int>;
struct Bloques { std::set<Celda> madera, hojas; };

Bloques bloquesDe(const Crecimiento::Especie& e, uint32_t s) {
    const Crecimiento::Arbol a = Crecimiento::crecer(e, s);
    Bloques b;
    Crecimiento::voxelizar(a, e, s, [&](int x, int y, int z, bool madera) {
        const Celda c{ x, y, z };
        if (madera) { b.madera.insert(c); b.hojas.erase(c); }
        else if (!b.madera.count(c)) b.hojas.insert(c);
    });
    return b;
}

const Crecimiento::Especie ESPECIES[] = {
    Crecimiento::encino(5), Crecimiento::encino(12), Crecimiento::mezquite(), Crecimiento::dalbergia(),
    Crecimiento::campeche(), Crecimiento::parkinsonia(), Crecimiento::guayacan(),
};
}

TEST_CASE("Crecimiento: la misma posicion da el mismo arbol; otra, otro distinto") {
    for (const auto& e : ESPECIES) {
        const Bloques a = bloquesDe(e, 1234), b = bloquesDe(e, 1234);
        CHECK(a.madera == b.madera);
        CHECK(a.hojas == b.hojas);
        // 20 arboles de la misma especie: ni dos iguales.
        // (El arbol entero: en los pequenos el esqueleto de madera --un fuste y
        // una horquilla-- puede coincidir; la copa, no.)
        std::set<std::pair<std::set<Celda>, std::set<Celda>>> formas;
        for (int k = 0; k < 20; ++k) {
            const Bloques t = bloquesDe(e, Crecimiento::semillaDe(k * 17, k * 31, 7));
            formas.insert({ t.madera, t.hojas });
        }
        CHECK(formas.size() == 20);
    }
}

TEST_CASE("Crecimiento: toda la madera cuelga del tronco y toda hoja de una rama") {
    for (const auto& e : ESPECIES)
        for (int k = 0; k < 12; ++k) {
            const Bloques b = bloquesDe(e, Crecimiento::semillaDe(k, -k * 3, 11));
            REQUIRE(b.madera.count(Celda{ 0, 0, 0 }) == 1);
            // Conexa por caras desde la base: nada de ramas flotando.
            std::set<Celda> visto{ Celda{ 0, 0, 0 } };
            std::queue<Celda> cola;
            cola.push(Celda{ 0, 0, 0 });
            static const int D[6][3] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
            while (!cola.empty()) {
                const auto [x, y, z] = cola.front();
                cola.pop();
                for (const auto& d : D) {
                    const Celda n{ x + d[0], y + d[1], z + d[2] };
                    if (b.madera.count(n) && visto.insert(n).second) cola.push(n);
                }
            }
            CHECK(visto.size() == b.madera.size());
            // Cada hoja cuelga de la madera por una cadena de hojas (por caras):
            // asi la encadena Follaje3D::vecindad hasta el tronco. Ninguna hoja
            // suelta en el aire.
            std::set<Celda> alcanzadas;
            std::queue<Celda> q2;
            for (const Celda& m : b.madera) q2.push(m);
            while (!q2.empty()) {
                const auto [x, y, z] = q2.front();
                q2.pop();
                for (const auto& d : D) {
                    const Celda n{ x + d[0], y + d[1], z + d[2] };
                    if (b.hojas.count(n) && alcanzadas.insert(n).second) q2.push(n);
                }
            }
            CHECK(alcanzadas.size() == b.hojas.size());
            CHECK(b.hojas.size() > 25);
            // La copa es de hojas, no de troncos: la madera es el esqueleto.
            CHECK(b.madera.size() * 10 < b.hojas.size() * 4);
        }
}

TEST_CASE("Crecimiento: cada especie tiene su porte (el paraguas es ancho, el encino alto alcanza mas)") {
    auto medidas = [](const Crecimiento::Especie& e, float& ancho, float& alto, int& maxH) {
        ancho = alto = 0; maxH = 0;
        for (int k = 0; k < 16; ++k) {
            const Bloques b = bloquesDe(e, Crecimiento::semillaDe(k * 5, k * 9, 3));
            int x0 = 99, x1 = -99, z0 = 99, z1 = -99, y0 = 99, y1 = -99;
            for (const auto& [x, y, z] : b.hojas) {
                x0 = std::min(x0, x); x1 = std::max(x1, x); z0 = std::min(z0, z); z1 = std::max(z1, z);
                y0 = std::min(y0, y); y1 = std::max(y1, y);
                maxH = std::max(maxH, std::max(std::abs(x), std::abs(z)));
            }
            ancho += 0.5f * (float)((x1 - x0) + (z1 - z0)) / 16.0f;
            alto += (float)(y1 - y0) / 16.0f;
        }
    };
    float an, al; int mh;
    medidas(Crecimiento::mezquite(), an, al, mh);
    CHECK(an > 1.6f * al);               // mucho mas ancho que alto
    CHECK(mh <= 9);                       // cabe en lo que se genera junto al chunk
    float an5, al5, an12, al12; int mh5, mh12;
    medidas(Crecimiento::encino(5), an5, al5, mh5);
    medidas(Crecimiento::encino(12), an12, al12, mh12);
    CHECK(an12 > an5);
    CHECK(mh12 <= 9);
    // El tronco limpio: abajo no hay hojas.
    for (int k = 0; k < 8; ++k) {
        const Bloques b = bloquesDe(Crecimiento::dalbergia(), Crecimiento::semillaDe(k, k, 5));
        for (const auto& c : b.hojas) CHECK(std::get<1>(c) >= 3);
    }
}

TEST_CASE("Crecimiento: rapido (se genera dentro del chunk)") {
    const auto t0 = std::chrono::steady_clock::now();
    size_t nodos = 0;
    for (int k = 0; k < 400; ++k) {
        const auto& e = ESPECIES[k % 7];
        nodos += Crecimiento::crecer(e, Crecimiento::semillaDe(k, k * 7, 1)).nodos.size();
    }
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    MESSAGE("400 arboles: " << ms << " ms, " << nodos / 400 << " nodos de media");
    CHECK(ms < 400.0);   // < 1 ms por arbol, holgado (Debug incluido)
}

// Dibujo de prueba: VW_RENDER_ARBOLES=ruta.bmp. Proyeccion lateral de 6 arboles.
TEST_CASE("Crecimiento: dibujo de prueba (VW_RENDER_ARBOLES)") {
    const char* ruta = std::getenv("VW_RENDER_ARBOLES");
    if (!ruta) return;
    const int C = 7, F = 3, CEL = 26, ESC = 8;
    const int W = C * CEL * ESC, H = F * CEL * ESC;
    std::vector<uint8_t> px((size_t)W * H * 3, 235);
    for (int f = 0; f < F; ++f)
        for (int c = 0; c < C; ++c) {
            const Bloques b = bloquesDe(ESPECIES[c], Crecimiento::semillaDe(f * 13, c * 3, 9));
            const int ox = c * CEL * ESC + CEL * ESC / 2, oy = (f + 1) * CEL * ESC - 6;
            // Orden por Z: lo de delante encima.
            std::map<int, std::vector<std::pair<Celda, bool>>> porZ;
            for (const auto& m : b.madera) porZ[1000 - std::get<2>(m)].push_back({ m, true });   // la madera, encima: se ve el ramaje
            for (const auto& h : b.hojas) porZ[-std::get<2>(h)].push_back({ h, false });
            for (const auto& [zz, v] : porZ)
                for (const auto& [cel, madera] : v) {
                    const auto [x, y, z] = cel;
                    const float sombra = madera ? 1.0f : 0.75f + 0.04f * (float)z;
                    const uint8_t r = (uint8_t)std::min(255.0f, (madera ? 150 : 70) * sombra);
                    const uint8_t g = (uint8_t)std::min(255.0f, (madera ? 90 : 150) * sombra);
                    const uint8_t bl = (uint8_t)std::min(255.0f, (madera ? 40 : 70) * sombra);
                    for (int yy = 0; yy < ESC - 1; ++yy)
                        for (int xx = 0; xx < ESC - 1; ++xx) {
                            const int X = ox + x * ESC + xx, Y = oy - y * ESC - yy;
                            if (X < 0 || Y < 0 || X >= W || Y >= H) continue;
                            uint8_t* p = &px[((size_t)Y * W + X) * 3];
                            p[0] = bl; p[1] = g; p[2] = r;
                        }
                }
        }
    FILE* fp = std::fopen(ruta, "wb");
    if (!fp) return;
    const int fila = (W * 3 + 3) & ~3;
    const uint32_t tam = 54 + (uint32_t)fila * H;
    uint8_t cab[54] = { 'B', 'M' };
    auto u32 = [&](int o, uint32_t v) { for (int i = 0; i < 4; ++i) cab[o + i] = (uint8_t)(v >> (8 * i)); };
    u32(2, tam); u32(10, 54); u32(14, 40); u32(18, (uint32_t)W); u32(22, (uint32_t)H);
    cab[26] = 1; cab[28] = 24;
    std::fwrite(cab, 1, 54, fp);
    std::vector<uint8_t> linea((size_t)fila, 0);
    for (int y = H - 1; y >= 0; --y) {
        std::copy(&px[(size_t)y * W * 3], &px[(size_t)y * W * 3] + W * 3, linea.begin());
        std::fwrite(linea.data(), 1, (size_t)fila, fp);
    }
    std::fclose(fp);
}

// ⭐ PEDIDO: "has con mas hojas los arboles, que tengan minimo 10,000 hojas,
// pero solo se renderizen las que esten a la vista".
#include "render/Follaje3D.h"
TEST_CASE("Crecimiento: cada arbol tiene 10,000 hojas o mas, y solo se dibujan las de fuera") {
    const int ESP[7] = { Follaje3D::ENCINO, Follaje3D::ENCINO, Follaje3D::MEZQUITE, Follaje3D::DALBERGIA,
                         Follaje3D::CAMPECHE, Follaje3D::PARKINSONIA, Follaje3D::GUAYACAN };
    static const int D[6][3] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
    for (int i = 0; i < 7; ++i) {
        long long minHojas = 1LL << 40;
        long long ramModelo = 0, ramDibujados = 0;
        for (int k = 0; k < 30; ++k) {
            const Bloques b = bloquesDe(ESPECIES[i], Crecimiento::semillaDe(k * 7, k * 13, 21));
            long long hojas = 0;
            for (const auto& [x, y, z] : b.hojas) {
                Follaje3D::Celda c;
                c.especie = ESP[i]; c.x = x; c.y = y; c.z = z; c.detalle = 2;
                Follaje3D::vecindad(c, [&](int dx, int dy, int dz) {
                    const Celda n{ x + dx, y + dy, z + dz };
                    return b.hojas.count(n) ? 1 : (b.madera.count(n) ? 2 : 0);
                });
                const int r = Follaje3D::ramilletes(x, y, z, Follaje3D::carasAlAire(c));
                hojas += (long long)r * Follaje3D::hojasPorRamillete(ESP[i]);
                ramModelo += r;
                std::vector<Flora3D::Cuadro> q;
                Follaje3D::construir(c, q);
                if (!q.empty()) ramDibujados += r;
            }
            minHojas = std::min(minHojas, hojas);
        }
        MESSAGE("especie " << i << ": el arbol con menos hojas tiene " << minHojas << "; ramilletes dibujados "
                << (100 * ramDibujados / (ramModelo ? ramModelo : 1)) << "% del modelo");
        CHECK(minHojas >= 10000);
        CHECK(ramDibujados < ramModelo);          // las de dentro no se mandan a la GPU
    }
    // Una celda tapada por sus seis caras no emite nada.
    Follaje3D::Celda tapada;
    tapada.especie = Follaje3D::ENCINO; tapada.x = 3; tapada.y = 70; tapada.z = 5; tapada.detalle = 2;
    for (bool& a : tapada.aire) a = false;
    std::vector<Flora3D::Cuadro> q;
    Follaje3D::construir(tapada, q);
    CHECK(q.empty());
    (void)D;
}
