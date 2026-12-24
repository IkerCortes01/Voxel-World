// ⭐ LAS FLORES EN 3D (src/render/Flora3D.h), 2026-12-13.
// PEDIDO: "has que las flores no sean sprites, sea modelos completos en 3D que
// reaccionan tambien al viento y al jugador e items etc, como el pasto".
#include "doctest/doctest.h"
#include "FuenteMotor.h"   // el motor ya no es solo main.cpp (2026-12-23)

#include "render/Flora3D.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace {
std::string fuenteF(const char* ruta) {
    std::string r;
#ifdef RAIZ_PROYECTO
    r = RAIZ_PROYECTO;
    if (!r.empty() && r.back() != '/' && r.back() != '\\') r += '/';
#endif
    std::ifstream f(r + ruta, std::ios::binary);
    if (!f.good()) return {};
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}
int opacosEnCelda(const std::vector<unsigned char>& px, int c, int f) {
    int n = 0;
    for (int j = 0; j < Flora3D::CELDA; ++j)
        for (int i = 0; i < Flora3D::CELDA; ++i)
            if (px[((size_t)(f * Flora3D::CELDA + j) * Flora3D::LADO + (size_t)(c * Flora3D::CELDA + i)) * 4 + 3] > 127) ++n;
    return n;
}
} // namespace

TEST_CASE("Flora3D: el atlas tiene petalo, hoja y disco de cada especie, tallo y boton, con margen") {
    std::vector<unsigned char> px;
    Flora3D::generarAtlas(px);
    REQUIRE(px.size() == (size_t)Flora3D::LADO * Flora3D::LADO * 4);
    const int celda = Flora3D::CELDA * Flora3D::CELDA;
    for (int e = 0; e < Flora3D::N_ESPECIES; ++e) {
        int c, f;
        Flora3D::celdaPetalo(e, c, f);
        const int p = opacosEnCelda(px, c, f);
        CHECK(p > celda / 6);            // hay petalo...
        CHECK(p < celda * 9 / 10);       // ...con su forma (no un cuadrado)
        Flora3D::celdaHoja(e, c, f);
        CHECK(opacosEnCelda(px, c, f) > celda / 10);
        Flora3D::celdaDisco(e, c, f);
        CHECK(opacosEnCelda(px, c, f) > celda / 2);
    }
    int c, f;
    Flora3D::celdaTallo(c, f);
    CHECK(opacosEnCelda(px, c, f) == celda);
    Flora3D::celdaBoton(c, f);
    CHECK(opacosEnCelda(px, c, f) > celda / 4);
    // El borde de las celdas de piezas, transparente: el mipmap no mezcla una con otra.
    Flora3D::celdaPetalo(0, c, f);
    for (int i = 0; i < Flora3D::CELDA; ++i) CHECK(px[((size_t)(f * Flora3D::CELDA) * Flora3D::LADO + (size_t)(c * Flora3D::CELDA + i)) * 4 + 3] == 0);
}

TEST_CASE("Flora3D: cada flor es un modelo 3D valido, mas rico de cerca, y su peso de viento sube con la altura") {
    std::vector<Flora3D::Cuadro> q, lejos;
    const float ALTO[4] = { 0.80f, 1.30f, 1.10f, 1.00f };
    for (int e = 0; e < Flora3D::N_ESPECIES; ++e) {
        for (int abierta = 0; abierta < 2; ++abierta) {
            Flora3D::construirFlor(e, abierta != 0, ALTO[e], 0.7f, 1234u + (uint32_t)e, 2, q);
            Flora3D::construirFlor(e, abierta != 0, ALTO[e], 0.7f, 1234u + (uint32_t)e, 1, lejos);
            REQUIRE(q.size() > 20);
            CHECK(lejos.size() < q.size());
            float yMax = 0.0f;
            for (const auto& c : q) {
                // El area: ningun cuadro degenerado del todo.
                const float ax = c.p[1][0] - c.p[0][0], ay = c.p[1][1] - c.p[0][1], az = c.p[1][2] - c.p[0][2];
                const float bx = c.p[2][0] - c.p[0][0], by = c.p[2][1] - c.p[0][1], bz = c.p[2][2] - c.p[0][2];
                const float cx = ay * bz - az * by, cy = az * bx - ax * bz, cz = ax * by - ay * bx;
                CHECK(cx * cx + cy * cy + cz * cz > 1e-12f);
                for (int i = 0; i < 4; ++i) {
                    CHECK(std::isfinite(c.p[i][0]));
                    CHECK(c.p[i][0] > -0.4f); CHECK(c.p[i][0] < 1.4f);
                    CHECK(c.p[i][2] > -0.4f); CHECK(c.p[i][2] < 1.4f);
                    CHECK(c.p[i][1] >= -0.05f);
                    CHECK(c.peso[i] >= 0.0f); CHECK(c.peso[i] <= 1.0f);
                    CHECK(c.uv[i][0] >= 0.0f); CHECK(c.uv[i][0] <= 1.0f);
                    CHECK(c.uv[i][1] >= 0.0f); CHECK(c.uv[i][1] <= 1.0f);
                    yMax = (std::max)(yMax, c.p[i][1]);
                    // La base del tallo no se mueve; lo alto, si.
                    if (c.p[i][1] < 0.01f) CHECK(c.peso[i] < 0.05f);
                }
            }
            CHECK(yMax > ALTO[e] * 0.85f);
            CHECK(yMax < ALTO[e] * 1.40f);
        }
    }
    // La misma flor sale igual (estable entre remallados); otra semilla, distinta.
    std::vector<Flora3D::Cuadro> a, b, c2;
    Flora3D::construirFlor(Flora3D::DALIA, true, 1.0f, 0.0f, 7u, 2, a);
    Flora3D::construirFlor(Flora3D::DALIA, true, 1.0f, 0.0f, 7u, 2, b);
    Flora3D::construirFlor(Flora3D::DALIA, true, 1.0f, 0.0f, 8u, 2, c2);
    REQUIRE(a.size() == b.size());
    CHECK(a.back().p[0][0] == b.back().p[0][0]);
    CHECK(a.back().p[0][0] != c2.back().p[0][0]);
}

TEST_CASE("Flora3D: el peso del viento viaja en la U y el shader lo deshace igual") {
    for (int k = 0; k <= 20; ++k) {
        const float peso = (float)k / 20.0f, u = 0.37f;
        const float codificada = Flora3D::uConPeso(u, peso);
        const float cod = std::floor(codificada);                       // lo que hace el shader
        CHECK(codificada - cod == doctest::Approx(u).epsilon(1e-4));
        CHECK(cod >= 1.0f); CHECK(cod <= 15.0f);
        CHECK((cod - 1.0f) / 14.0f == doctest::Approx(peso).epsilon(0.04));
    }
    const std::string sh = fuenteF("src/render/TerrenoGL.h");
    if (sh.empty()) return;
    CHECK(sh.find("uniform float uCapaFlora;") != std::string::npos);
    // (El peso por vertice ya solo lo usa el follaje de los arboles.)
    CHECK(sh.find("pesoFlora = clamp((cod - 1.0) / 14.0, 0.0, 1.0);") != std::string::npos);
    const std::string m = FuenteMotor::con(fuenteF);
    CHECK(m.find("Flora3D::construirFlor(") != std::string::npos);
    CHECK(m.find("loadTexturePixels(Flora3D::NOMBRE_ATLAS") != std::string::npos);
    CHECK(m.find("g_progTerreno.uCapaFlora") != std::string::npos);
}

// ============================================================================
// ⭐ 2026-12-15: LA FLOR SE DOBLA, NO SE DEFORMA
// ============================================================================
// PEDIDO: "que si reaccionen por el jugador y items etc, pero que su modelo no
// se deforme y que solo reaccione". Se hace lo mismo que la GPU: se mete la
// flor en el VBO (posicion en el mundo + U con el esqueleto), se deshace como
// el shader y se dobla con `doblar` (el espejo de doblarFlor). Las distancias
// entre los vertices de cada pieza (la cabeza, cada hoja) no cambian.
namespace {
float distancia(const float a[3], const float b[3]) {
    const float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];
    return std::sqrt(x * x + y * y + z * z);
}
// La flor, ya doblada, como la dibuja la GPU. `fuera` = posiciones en el mundo.
void doblarComoLaGPU(const std::vector<Flora3D::Cuadro>& q, const float celda[3], float bx, float bz,
                     std::vector<float>& antes, std::vector<float>& despues) {
    antes.clear(); despues.clear();
    for (const auto& c : q)
        for (int i = 0; i < 4; ++i) {
            const float p[3] = { celda[0] + c.p[i][0], celda[1] + c.p[i][1], celda[2] + c.p[i][2] };
            const float uc = Flora3D::uFlora(c.uv[i][0], c.ancla[i], p[0], p[1], p[2], celda[0], celda[1], celda[2]);
            float u, raiz[3], ancla;
            Flora3D::desFlora(uc, p[0], p[1], p[2], u, raiz, ancla);
            const float o[3] = { p[0] - raiz[0], p[1] - raiz[1], p[2] - raiz[2] };
            float r[3];
            Flora3D::doblar(o, ancla, bx, bz, r);
            // (Respecto a la raiz: lo que se mide es la flexion, no el redondeo del
            // float a x = 1234, que es el mismo para todo el mundo.)
            for (int k = 0; k < 3; ++k) { antes.push_back(o[k]); despues.push_back(r[k]); }
        }
}
} // namespace

TEST_CASE("Flora3D: el esqueleto viaja en la U y el shader lo deshace igual (raiz, ancla y U limpia)") {
    // Coordenadas grandes y negativas: el floor tiene que salir igual que en la GPU.
    const float CELDAS[3][3] = { { 1234.0f, 70.0f, -567.0f }, { -8191.0f, 3.0f, 4095.0f }, { 0.0f, 120.0f, -1.0f } };
    std::vector<Flora3D::Cuadro> q;
    for (const auto& celda : CELDAS)
        for (int e = 0; e < Flora3D::N_ESPECIES; ++e)
            for (int abierta = 0; abierta < 2; ++abierta) {
                Flora3D::construirFlor(e, abierta != 0, 1.3f, 2.5f, 31u * (uint32_t)e + 5u, 2, q);
                for (const auto& c : q)
                    for (int i = 0; i < 4; ++i) {
                        const float p[3] = { celda[0] + c.p[i][0], celda[1] + c.p[i][1], celda[2] + c.p[i][2] };
                        const float uc = Flora3D::uFlora(c.uv[i][0], c.ancla[i], p[0], p[1], p[2], celda[0], celda[1], celda[2]);
                        float u, raiz[3], ancla;
                        Flora3D::desFlora(uc, p[0], p[1], p[2], u, raiz, ancla);
                        CHECK(u == doctest::Approx(c.uv[i][0]).epsilon(5e-4));
                        CHECK(raiz[0] == celda[0] + 0.5f);
                        CHECK(raiz[1] == celda[1]);
                        CHECK(raiz[2] == celda[2] + 0.5f);
                        CHECK(std::fabs(ancla - c.ancla[i]) <= Flora3D::PASO_ANCLA * 0.5f + 1e-4f);
                    }
            }
}

TEST_CASE("Flora3D: empujada, la flor se dobla como un cuerpo: cabeza y hojas RIGIDAS, el tallo sin estirarse") {
    const float celda[3] = { 1234.0f, 70.0f, -567.0f };
    const float FLEX[4][2] = { { 0.9f, 0.0f }, { -0.5f, 0.8f }, { 0.0f, -1.3f }, { 0.04f, 0.03f } };   // hasta el maximo
    std::vector<Flora3D::Cuadro> q;
    std::vector<float> antes, despues;
    for (int e = 0; e < Flora3D::N_ESPECIES; ++e)
        for (int abierta = 0; abierta < 2; ++abierta)
            for (int det = 1; det <= 2; ++det)
                for (const auto& b : FLEX) {
                    Flora3D::construirFlor(e, abierta != 0, 1.0f + 0.1f * (float)e, 0.9f, 77u + (uint32_t)e, det, q);
                    doblarComoLaGPU(q, celda, b[0], b[1], antes, despues);
                    // Cada pieza (cabeza, cada hoja): TODAS las distancias entre sus vertices, iguales.
                    float peor = 0.0f;
                    for (size_t a = 0; a < q.size(); ++a) {
                        if (q[a].parte == Flora3D::TALLO) continue;
                        for (size_t c = a; c < q.size(); ++c) {
                            if (q[c].pieza != q[a].pieza) continue;
                            for (int i = 0; i < 4; ++i)
                                for (int j = 0; j < 4; ++j) {
                                    const size_t ia = (a * 4 + i) * 3, ic = (c * 4 + j) * 3;
                                    const float d0 = distancia(&antes[ia], &antes[ic]);
                                    const float d1 = distancia(&despues[ia], &despues[ic]);
                                    peor = (std::max)(peor, std::fabs(d1 - d0));
                                }
                        }
                    }
                    CHECK(peor < 2e-5f);
                    // El pie no se mueve; la cabeza, si (reacciona).
                    float pieMax = 0.0f, cabeza = 0.0f;
                    for (size_t k = 0; k < q.size(); ++k)
                        for (int i = 0; i < 4; ++i) {
                            const float mov = distancia(&antes[(k * 4 + i) * 3], &despues[(k * 4 + i) * 3]);
                            if (q[k].p[i][1] < 1e-3f) pieMax = (std::max)(pieMax, mov);
                            if (q[k].parte == Flora3D::CABEZA) cabeza = (std::max)(cabeza, mov);
                        }
                    CHECK(pieMax < 1e-3f);
                    const float ang = std::sqrt(b[0] * b[0] + b[1] * b[1]);
                    if (ang > 0.5f) CHECK(cabeza > 0.3f);
                    // El tallo: cada anillo se lleva rigido con el eje (su distancia
                    // al punto del eje de su ancla no cambia)...
                    float peorT = 0.0f;
                    for (size_t k = 0; k < q.size(); ++k) {
                        if (q[k].parte != Flora3D::TALLO) continue;
                        for (int i = 0; i < 4; ++i) {
                            const float* o = &antes[(k * 4 + i) * 3];
                            const float* r = &despues[(k * 4 + i) * 3];
                            float an, rr[3], u;
                            {
                                const float p[3] = { celda[0] + q[k].p[i][0], celda[1] + q[k].p[i][1], celda[2] + q[k].p[i][2] };
                                float raiz[3];
                                Flora3D::desFlora(Flora3D::uFlora(q[k].uv[i][0], q[k].ancla[i], p[0], p[1], p[2], celda[0], celda[1], celda[2]),
                                                  p[0], p[1], p[2], u, raiz, an);
                            }
                            const float eje0[3] = { 0.0f, an, 0.0f };
                            Flora3D::doblar(eje0, an, b[0], b[1], rr);
                            peorT = (std::max)(peorT, std::fabs(distancia(r, rr) - distancia(o, eje0)));
                        }
                    }
                    CHECK(peorT < 2e-5f);
                    // ...y el eje es un arco: su LARGO no cambia (se curva, no se estira).
                    float largo = 0.0f, prev[3] = { 0.0f, 0.0f, 0.0f };
                    for (int k = 1; k <= 600; ++k) {
                        const float a = 1.2f * (float)k / 600.0f, e0[3] = { 0.0f, a, 0.0f };
                        float r[3];
                        Flora3D::doblar(e0, a, b[0], b[1], r);
                        largo += distancia(prev, r);
                        prev[0] = r[0]; prev[1] = r[1]; prev[2] = r[2];
                    }
                    CHECK(largo == doctest::Approx(1.2f).epsilon(1e-3));
                }
}

TEST_CASE("Flora3D: la CAUSA de la deformacion vieja: el empuje por vertice estiraba la cabeza") {
    // El shader de antes (el del pasto) para un vertice de flor: se aparta desde
    // SU posicion, con un peso que sube con SU altura y se aplasta en Y.
    auto viejo = [](const float p[3], float peso, const float e[4], float out[3]) {
        out[0] = p[0]; out[1] = p[1]; out[2] = p[2];
        const float dx = p[0] - e[0], dz = p[2] - e[2], dist = std::sqrt(dx * dx + dz * dz);
        if (dist >= e[3]) return;
        float k = 1.0f - dist / e[3];
        k = k * k * (3.0f - 2.0f * k);
        const float w2 = peso * peso;
        out[0] += dx / dist * k * 0.42f * (0.35f * peso + 0.65f * w2);
        out[2] += dz / dist * k * 0.42f * (0.35f * peso + 0.65f * w2);
        out[1] -= k * 0.30f * w2;
    };
    std::vector<Flora3D::Cuadro> q;
    Flora3D::construirFlor(Flora3D::COSMOS, true, 1.1f, 0.0f, 3u, 2, q);
    const float e[4] = { 0.15f, 0.0f, 0.5f, 0.9f };          // un item al lado del tallo
    float peor = 0.0f;
    for (const auto& a : q)
        for (const auto& c : q) {
            if (a.parte != Flora3D::CABEZA || c.parte != Flora3D::CABEZA) continue;
            float pa[3], pc[3];
            viejo(a.p[0], a.peso[0], e, pa);
            viejo(c.p[0], c.peso[0], e, pc);
            peor = (std::max)(peor, std::fabs(distancia(pa, pc) - distancia(a.p[0], c.p[0])));
        }
    MESSAGE("con el empuje viejo la cabezuela se estiraba hasta " << peor << " bloques");
    CHECK(peor > 0.02f);
}

TEST_CASE("Flora3D: cuantos cuadros cuesta cada flor (una cara; el mallador pone las dos)") {
    std::vector<Flora3D::Cuadro> q;
    const float ALTO[4] = { 0.80f, 1.30f, 1.10f, 1.00f };
    for (int e = 0; e < Flora3D::N_ESPECIES; ++e) {
        size_t n[2][2];
        for (int abierta = 0; abierta < 2; ++abierta)
            for (int det = 1; det <= 2; ++det) {
                Flora3D::construirFlor(e, abierta != 0, ALTO[e], 0.7f, 1234u + (uint32_t)e, det, q);
                n[abierta][det - 1] = q.size();
            }
        MESSAGE("especie " << e << ": abierta det2=" << n[1][1] << " det1=" << n[1][0] << " | boton det2=" << n[0][1] << " det1=" << n[0][0]);
        CHECK(n[1][1] <= 200);           // el presupuesto de cerca
        CHECK(n[1][0] <= 60);            // y de lejos (antes ~60)
    }
    // Y el shader hace lo mismo que `doblar` (las lineas que importan).
    const std::string sh = fuenteF("src/render/TerrenoGL.h");
    if (sh.empty()) return;
    CHECK(sh.find("vec3 doblarFlor(vec3 o, float ancla, vec2 b)") != std::string::npos);
    CHECK(sh.find("float cd = 2.0 * sh * sh / kap + resto * sp;") != std::string::npos);
    CHECK(sh.find("p = raiz + doblarFlor(aPos - raiz, ancla, b);") != std::string::npos);
    const std::string m = FuenteMotor::con(fuenteF);
    CHECK(m.find("Flora3D::uFlora(") != std::string::npos);
}

// Con VW_RENDER_FLORES=<carpeta>: cada especie (abierta y en boton) a .bmp, de
// lado y en tres cuartos, para mirarla sin abrir el juego.
TEST_CASE("Flora3D: dibujarlas a .bmp (solo con VW_RENDER_FLORES)") {
    const char* dir = std::getenv("VW_RENDER_FLORES");
    if (!dir || !*dir) return;
    std::vector<unsigned char> tex;
    Flora3D::generarAtlas(tex);
    const int lado = 260, W = lado * 4, H = lado * 6;
    std::vector<float> zb((size_t)W * H, -1e9f);
    std::vector<unsigned char> img((size_t)W * H * 3);
    for (size_t i = 0; i < img.size(); i += 3) { img[i] = 150; img[i + 1] = 185; img[i + 2] = 215; }
    const float ALTO[4] = { 0.80f, 1.30f, 1.10f, 1.00f };
    // De lado, 3/4, casi desde arriba; y (2026-12-15) DOBLADA por un empuje de 1 rad
    // (de lado y en 3/4: la cabeza y las hojas, rigidas), y el boton.
    const float vistas[6][2] = { { 0.0f, 0.05f }, { 0.8f, 0.45f }, { 0.3f, 1.2f }, { 0.0f, 0.05f }, { 0.8f, 0.45f }, { 0.8f, 0.45f } };
    const int det = std::getenv("VW_RENDER_DET") ? std::atoi(std::getenv("VW_RENDER_DET")) : 2;
    std::vector<Flora3D::Cuadro> q;
    for (int e = 0; e < 4; ++e)
        for (int fila = 0; fila < 6; ++fila) {
            Flora3D::construirFlor(e, fila != 5, ALTO[e], 0.4f, 99u + (uint32_t)e, det, q);
            if (fila == 3 || fila == 4)
                for (auto& c : q)
                    for (int i = 0; i < 4; ++i) {
                        const float o[3] = { c.p[i][0] - 0.5f, c.p[i][1], c.p[i][2] - 0.5f };
                        float r[3];
                        Flora3D::doblar(o, c.ancla[i], 1.0f, 0.0f, r);
                        c.p[i][0] = r[0] + 0.5f; c.p[i][1] = r[1]; c.p[i][2] = r[2] + 0.5f;
                    }
            const float yaw = vistas[fila][0], pitch = vistas[fila][1];
            const float cyw = std::cos(yaw), syw = std::sin(yaw), cp = std::cos(pitch), sp = std::sin(pitch);
            const int ox = e * lado, oy = fila * lado;
            const float esc = lado * 0.62f;
            for (const auto& c : q) {
                float X[4], Y[4], Z[4];
                for (int i = 0; i < 4; ++i) {
                    const float x = c.p[i][0] - 0.5f, y = c.p[i][1] - 0.6f, z = c.p[i][2] - 0.5f;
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
                            const float u = w0 * c.uv[a][0] + w1 * c.uv[b][0] + w2 * c.uv[d][0];
                            const float v = w0 * c.uv[a][1] + w1 * c.uv[b][1] + w2 * c.uv[d][1];
                            const int tx = (std::min)(Flora3D::LADO - 1, (std::max)(0, (int)(u * Flora3D::LADO)));
                            const int ty = (std::min)(Flora3D::LADO - 1, (std::max)(0, (int)(v * Flora3D::LADO)));
                            const unsigned char* s = &tex[((size_t)ty * Flora3D::LADO + tx) * 4];
                            if (s[3] < 128) continue;                        // el recorte, como el juego
                            zb[ii] = zz;
                            for (int k = 0; k < 3; ++k) img[ii * 3 + k] = (unsigned char)(std::min)(255.0f, s[k] * c.brillo);
                        }
                }
            }
        }
    std::FILE* f = std::fopen((std::string(dir) + "/flores.bmp").c_str(), "wb");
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
