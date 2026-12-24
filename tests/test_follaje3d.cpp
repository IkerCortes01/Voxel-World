// ⭐ LAS HOJAS DE LOS ARBOLES, HOJAS DE VERDAD (src/render/Follaje3D.h), 2026-12-13.
#include "doctest/doctest.h"
#include "FuenteMotor.h"   // el motor ya no es solo main.cpp (2026-12-23)

#include "render/Follaje3D.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace {
// Un arbol de prueba: tronco en (8, 0..5, 8) y una copa esferica de radio 3
// alrededor de (8, 6, 8). tipo: 0 aire, 1 hoja, 2 madera.
int arbol(int x, int y, int z) {
    if (x == 8 && z == 8 && y >= 0 && y <= 5) return 2;
    const int dx = x - 8, dy = y - 6, dz = z - 8;
    if (dx * dx + dy * dy + dz * dz <= 9 && y >= 3) return 1;
    return 0;
}
Follaje3D::Celda celdaEn(int e, int x, int y, int z, int detalle = 2) {
    Follaje3D::Celda c;
    c.especie = e; c.x = x; c.y = y; c.z = z; c.detalle = detalle;
    Follaje3D::vecindad(c, [&](int dx, int dy, int dz) { return arbol(x + dx, y + dy, z + dz); });
    return c;
}
} // namespace

TEST_CASE("Follaje3D: el atlas tiene la hoja de cada especie con su forma, y la corteza") {
    std::vector<unsigned char> px;
    Follaje3D::generarAtlas(px, nullptr);
    REQUIRE(px.size() == (size_t)Follaje3D::LADO * Follaje3D::LADO * 4);
    const int area = Follaje3D::CELDA * Follaje3D::CELDA;
    for (int e = 0; e <= Follaje3D::CELDA_CORTEZA; ++e) {
        const int c = e & 3, f = e >> 2;
        int n = 0;
        for (int j = 0; j < Follaje3D::CELDA; ++j)
            for (int i = 0; i < Follaje3D::CELDA; ++i)
                if (px[((size_t)(f * Follaje3D::CELDA + j) * Follaje3D::LADO + (size_t)(c * Follaje3D::CELDA + i)) * 4 + 3] > 127) ++n;
        if (e == Follaje3D::CELDA_CORTEZA) { CHECK(n == area); continue; }
        INFO("especie " << e);
        CHECK(n > area / 12);           // hay hoja...
        CHECK(n < area * 3 / 4);        // ...con forma de hoja (huecos entre agujas y foliolos)
    }
}

TEST_CASE("Follaje3D: las ramitas cuelgan de la madera o de la hoja de debajo, y se encadenan") {
    // Pegada al tronco: cuelga del tronco.
    const auto a = celdaEn(Follaje3D::ENCINO, 9, 5, 8);
    CHECK(a.madreEsMadera);
    CHECK(a.madreX == -1);
    // En lo alto de la copa: de la hoja de debajo.
    const auto b = celdaEn(Follaje3D::ENCINO, 8, 8, 8);
    CHECK(!b.madreEsMadera);
    CHECK(b.madreY == -1);
    // Siguiendo a las madres desde cualquier hoja se llega a la madera (o a una hoja sin madre).
    int llegan = 0, total = 0;
    for (int x = 5; x <= 11; ++x)
        for (int y = 3; y <= 9; ++y)
            for (int z = 5; z <= 11; ++z) {
                if (arbol(x, y, z) != 1) continue;
                ++total;
                int cx = x, cy = y, cz = z;
                for (int paso = 0; paso < 20; ++paso) {
                    const auto c = celdaEn(0, cx, cy, cz);
                    if (c.madreEsMadera) { ++llegan; break; }
                    if (c.madreX == 0 && c.madreY == 0 && c.madreZ == 0) break;
                    cx += c.madreX; cy += c.madreY; cz += c.madreZ;
                }
            }
    CHECK(total > 60);
    CHECK(llegan * 10 >= total * 6);   // la gran mayoria acaba en el tronco
}

TEST_CASE("Follaje3D: cada celda es un modelo valido y suelta lo que se ve") {
    std::vector<Flora3D::Cuadro> q;
    for (int e = 0; e < Follaje3D::N_ESPECIES; ++e)
        for (int x = 5; x <= 11; ++x)
            for (int y = 3; y <= 9; ++y) {
                if (arbol(x, y, 8) != 1) continue;
                const auto c = celdaEn(e, x, y, 8);
                Follaje3D::construir(c, q);
                const auto bot = Follaje3D::botin(c);
                // 2 cuadros por ramillete y 4 por ramita: lo que se suelta es lo que se dibuja.
                // (2026-12-13: la celda de DENTRO, con las seis caras tapadas, no se
                // dibuja --no se ve--, pero sus ramilletes siguen en el arbol.)
                if (Follaje3D::carasAlAire(c) == 0) CHECK(q.empty());
                else CHECK((int)q.size() == bot.hojas * 2 + bot.palos * 4);
                CHECK(bot.hojas >= 3);
                CHECK(bot.hojas <= 11);
                for (const auto& k : q)
                    for (int i = 0; i < 4; ++i) {
                        CHECK(std::isfinite(k.p[i][1]));
                        CHECK(k.p[i][0] > -1.2f); CHECK(k.p[i][0] < 2.2f);
                        CHECK(k.p[i][1] > -1.7f); CHECK(k.p[i][1] < 2.2f);   // el pino lloron cuelga
                        CHECK(k.peso[i] >= 0.0f); CHECK(k.peso[i] <= 1.0f);
                        CHECK(k.uv[i][0] >= 0.0f); CHECK(k.uv[i][0] <= 1.0f);
                    }
                // De lejos, menos ramilletes.
                auto lejos = c; lejos.detalle = 1;
                std::vector<Flora3D::Cuadro> ql;
                Follaje3D::construir(lejos, ql);
                CHECK(ql.size() <= q.size());
            }
}

// Con VW_RENDER_FOLLAJE=<carpeta>: el arbol de prueba de cada especie a .bmp.
TEST_CASE("Follaje3D: dibujar el arbol a .bmp (solo con VW_RENDER_FOLLAJE)") {
    const char* dir = std::getenv("VW_RENDER_FOLLAJE");
    if (!dir || !*dir) return;
    std::vector<unsigned char> tex;
    Follaje3D::generarAtlas(tex, nullptr);
    const int lado = 260, W = lado * 4, H = lado * 3;
    std::vector<float> zb((size_t)W * H, -1e9f);
    std::vector<unsigned char> img((size_t)W * H * 3);
    for (size_t i = 0; i < img.size(); i += 3) { img[i] = 150; img[i + 1] = 185; img[i + 2] = 215; }
    std::vector<Flora3D::Cuadro> q;
    for (int e = 0; e < Follaje3D::N_ESPECIES; ++e) {
        const int ox = (e & 3) * lado, oy = (e >> 2) * lado;
        const float yaw = 0.6f, pitch = 0.25f, esc = lado / 9.0f;
        const float cyw = std::cos(yaw), syw = std::sin(yaw), cp = std::cos(pitch), sp = std::sin(pitch);
        auto dibujar = [&](const Flora3D::Cuadro& c, float bx, float by, float bz, bool corteza) {
            float X[4], Y[4], Z[4];
            for (int i = 0; i < 4; ++i) {
                const float x = bx + c.p[i][0] - 8.5f, y = by + c.p[i][1] - 5.0f, z = bz + c.p[i][2] - 8.5f;
                const float x1 = cyw * x + syw * z, z1 = -syw * x + cyw * z;
                X[i] = ox + lado * 0.5f + x1 * esc;
                Y[i] = oy + lado * 0.5f - (cp * y - sp * z1) * esc;
                Z[i] = sp * y + cp * z1;
            }
            const int tri[2][3] = { { 0, 1, 2 }, { 0, 2, 3 } };
            for (const auto& t : tri) {
                const int a = t[0], b = t[1], d = t[2];
                const float area = (X[b] - X[a]) * (Y[d] - Y[a]) - (X[d] - X[a]) * (Y[b] - Y[a]);
                if (std::fabs(area) < 1e-6f) continue;
                const int x0 = (std::max)(ox, (int)std::floor((std::min)({ X[a], X[b], X[d] })));
                const int x1 = (std::min)(ox + lado - 1, (int)std::ceil((std::max)({ X[a], X[b], X[d] })));
                const int y0 = (std::max)(oy, (int)std::floor((std::min)({ Y[a], Y[b], Y[d] })));
                const int y1 = (std::min)(oy + lado - 1, (int)std::ceil((std::max)({ Y[a], Y[b], Y[d] })));
                for (int py = y0; py <= y1; ++py)
                    for (int pxl = x0; pxl <= x1; ++pxl) {
                        const float fx = pxl + 0.5f, fy = py + 0.5f;
                        const float w0 = ((X[b] - fx) * (Y[d] - fy) - (X[d] - fx) * (Y[b] - fy)) / area;
                        const float w1 = ((X[d] - fx) * (Y[a] - fy) - (X[a] - fx) * (Y[d] - fy)) / area;
                        const float w2 = 1.0f - w0 - w1;
                        if (w0 < 0 || w1 < 0 || w2 < 0) continue;
                        const float zz = w0 * Z[a] + w1 * Z[b] + w2 * Z[d];
                        const size_t ii = (size_t)py * W + pxl;
                        if (zz <= zb[ii]) continue;
                        unsigned char col[3] = { 95, 66, 40 };
                        if (!corteza) {
                            const float u = w0 * c.uv[a][0] + w1 * c.uv[b][0] + w2 * c.uv[d][0];
                            const float v = w0 * c.uv[a][1] + w1 * c.uv[b][1] + w2 * c.uv[d][1];
                            const int tx = (std::min)(Follaje3D::LADO - 1, (std::max)(0, (int)(u * Follaje3D::LADO)));
                            const int ty = (std::min)(Follaje3D::LADO - 1, (std::max)(0, (int)(v * Follaje3D::LADO)));
                            const unsigned char* s = &tex[((size_t)ty * Follaje3D::LADO + tx) * 4];
                            if (s[3] < 128) continue;
                            for (int k = 0; k < 3; ++k) col[k] = (unsigned char)(std::min)(255.0f, s[k] * c.brillo);
                        }
                        zb[ii] = zz;
                        for (int k = 0; k < 3; ++k) img[ii * 3 + k] = col[k];
                    }
            }
        };
        // El tronco: un prisma pardo.
        for (int y = 0; y <= 5; ++y) {
            Flora3D::Cuadro c{};
            const float caras[4][4][3] = {
                { { 0.3f, 0, 0.3f }, { 0.7f, 0, 0.3f }, { 0.7f, 1, 0.3f }, { 0.3f, 1, 0.3f } },
                { { 0.7f, 0, 0.3f }, { 0.7f, 0, 0.7f }, { 0.7f, 1, 0.7f }, { 0.7f, 1, 0.3f } },
                { { 0.7f, 0, 0.7f }, { 0.3f, 0, 0.7f }, { 0.3f, 1, 0.7f }, { 0.7f, 1, 0.7f } },
                { { 0.3f, 0, 0.7f }, { 0.3f, 0, 0.3f }, { 0.3f, 1, 0.3f }, { 0.3f, 1, 0.7f } } };
            for (const auto& f : caras) {
                for (int i = 0; i < 4; ++i) for (int k = 0; k < 3; ++k) c.p[i][k] = f[i][k];
                dibujar(c, 8.0f, (float)y, 8.0f, true);
            }
        }
        for (int x = 4; x <= 12; ++x)
            for (int y = 2; y <= 10; ++y)
                for (int z = 4; z <= 12; ++z) {
                    if (arbol(x, y, z) != 1) continue;
                    Follaje3D::construir(celdaEn(e, x, y, z), q);
                    for (const auto& c : q) dibujar(c, (float)x, (float)y, (float)z, c.uv[0][1] > 0.75f && c.uv[0][0] < 0.25f);
                }
    }
    std::FILE* f = std::fopen((std::string(dir) + "/follaje.bmp").c_str(), "wb");
    REQUIRE(f);
    const int fila = (W * 3 + 3) & ~3;
    unsigned char cab[54] = { 'B', 'M' };
    auto p32 = [&](int o, uint32_t v) { for (int k = 0; k < 4; ++k) cab[o + k] = (unsigned char)(v >> (8 * k)); };
    p32(2, 54u + (uint32_t)(fila * H)); p32(10, 54); p32(14, 40); p32(18, (uint32_t)W); p32(22, (uint32_t)H);
    cab[26] = 1; cab[28] = 24;
    std::fwrite(cab, 1, 54, f);
    std::vector<unsigned char> linea((size_t)fila, 0);
    for (int y = H - 1; y >= 0; --y) {
        for (int x = 0; x < W; ++x) {
            const unsigned char* qq = &img[((size_t)y * W + x) * 3];
            linea[(size_t)x * 3] = qq[2]; linea[(size_t)x * 3 + 1] = qq[1]; linea[(size_t)x * 3 + 2] = qq[0];
        }
        std::fwrite(linea.data(), 1, (size_t)fila, f);
    }
    std::fclose(f);
}

#include "BlockType.h"
#include "ui/NombreItem.h"
#include <cstring>
#include <fstream>
#include <iterator>

TEST_CASE("Follaje3D: el juego la usa (mallador, shader, botin, item HOJAS y bloques que caen)") {
    // Cada especie de hoja (menos el ocote, que tiene sus mechones) tiene su follaje.
    CHECK(Follaje3D::especieDe(BLOCK_LEAVES) == Follaje3D::PINO);
    CHECK(Follaje3D::especieDe(BLOCK_LEAVES_ENCINO) == Follaje3D::ENCINO);
    CHECK(Follaje3D::especieDe(BLOCK_LEAVES_GUAYACAN) == Follaje3D::GUAYACAN);
    CHECK(Follaje3D::especieDe(BLOCK_LEAVES_OCOTE) == -1);
    CHECK(Follaje3D::especieDe(BLOCK_STONE) == -1);
    // El item: tiene nombre y esta dentro del rango del enum.
    CHECK(std::strcmp(NombreItem::nombreDeItem(BLOCK_HOJA_ARBOL), "HOJAS") == 0);
    CHECK((int)BLOCK_HOJA_ARBOL <= (int)BLOCK_TYPE_MAX);
    std::string r;
#ifdef RAIZ_PROYECTO
    r = RAIZ_PROYECTO;
    if (!r.empty() && r.back() != '/' && r.back() != '\\') r += '/';
#endif
    FuenteMotor::Flujo f{r};
    if (!f.good()) return;
    std::string m((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    m.erase(std::remove(m.begin(), m.end(), '\r'), m.end());   // CRLF o LF: da igual
    CHECK(m.find("Follaje3D::construir(cel, piezasHoja, follajeNuevo ? &anclasFo : nullptr);") != std::string::npos);
    CHECK(m.find("if ((nivelMataChunk >= 2 || !Follaje::hojasSonBloque()) && Follaje3D::especieDe(b) >= 0) return false;") != std::string::npos);
    CHECK(m.find("dropsF.push_back({BLOCK_HOJA_ARBOL, bt.hojas, 1.0f});") != std::string::npos);
    CHECK(m.find("{ BLOCK_HOJA_ARBOL,     \"Hoja de arbol.png\"") != std::string::npos);
    CHECK(m.find("case BLOCK_HOJA_ARBOL:      // La hoja de arbol - item puro") != std::string::npos);
    CHECK(m.find("loadTexturePixels(Follaje3D::NOMBRE_ATLAS") != std::string::npos);
    CHECK(m.find("g_progTerreno.uCapaFollaje") != std::string::npos);
    CHECK(m.find("for (const Fisica::BloqueCayendo& b : g_bloquesCayendo)\n                caja(") != std::string::npos);
    std::ifstream fi(r + "resourcepacks/Textures/Items/Hoja de arbol.png", std::ios::binary);
    CHECK(fi.good());
}
