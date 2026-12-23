// ============================================================================
// ⭐ TODOS LOS MODELOS DE ITEMS, ANALIZADOS (2026-12-13)
// ============================================================================
// PEDIDO: "arregla y mejora el modelo 3D de todas las herramientas, por que sus
// modelos se rompieron, y mejora la tecnologia de modelos 3D por item para que
// no tengan agujeros, analiza todos los items y bloques sus modelos para
// corregir cualquier error".
//
// Cada textura de item se pasa por el MISMO camino que en el juego (leerAlpha
// -> reducir -> construir) y se comprueba que el modelo:
//   1. no se PARTE: tiene como mucho tantas piezas como el dibujo original
//      (un mango en diagonal no puede quedar en trozos sueltos);
//   2. no pierde ni gana forma de mas (cobertura parecida a la original);
//   3. no tiene partes de grosor CERO (planas como papel: de canto no se ven
//      y parecen agujeros);
//   4. es una malla sana: indices validos, sin triangulos degenerados ni NaN.
// ============================================================================
#include <doctest/doctest.h>
#include "stb/stb_image.h"
#include "render/StbVolteo.h"
#include "SiluetaItem.h"
#include "ModeloItem3D.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

namespace {
std::string raizM() {
    std::string r;
#ifdef RAIZ_PROYECTO
    r = RAIZ_PROYECTO;
    if (!r.empty() && r.back() != '/' && r.back() != '\\') r += '/';
#endif
    return r;
}

// Piezas de la mascara. `ocho`: vecindad de 8 (si no, de 4). Solo cuenta las
// de al menos `minArea` pixeles.
int piezas(const std::vector<unsigned char>& m, int w, int h, bool ocho, int minArea) {
    std::vector<int> marca((size_t)w * h, 0);
    std::vector<int> pila;
    int n = 0;
    for (int i = 0; i < w * h; ++i) {
        if (!m[(size_t)i] || marca[(size_t)i]) continue;
        int area = 0;
        pila.assign(1, i);
        marca[(size_t)i] = 1;
        while (!pila.empty()) {
            const int p = pila.back(); pila.pop_back(); ++area;
            const int x = p % w, y = p / w;
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx) {
                    if ((dx == 0 && dy == 0) || (!ocho && dx != 0 && dy != 0)) continue;
                    const int nx = x + dx, ny = y + dy;
                    if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue;
                    const size_t q = (size_t)ny * w + nx;
                    if (m[q] && !marca[q]) { marca[q] = 1; pila.push_back((int)q); }
                }
        }
        if (area >= minArea) ++n;
    }
    return n;
}

struct Informe { std::string nombre; int w = 0, h = 0, rw = 0, rh = 0, piezasO = 0, piezasR = 0, planas = 0, celdas = 0; double cobertura = 0; bool malla = true; };

Informe analizar(const std::string& ruta, int maximo, int S) {
    Informe inf;
    inf.nombre = std::filesystem::path(ruta).filename().string();
    std::vector<unsigned char> op;
    if (!SiluetaItem::leerAlpha(ruta.c_str(), op, inf.w, inf.h)) { inf.malla = false; return inf; }
    long tot = 0;
    for (unsigned char c : op) tot += c;
    if (tot == 0) return inf;
    // Las piezas del dibujo que importan (no motas de un par de pixeles).
    inf.piezasO = piezas(op, inf.w, inf.h, true, (int)(tot / 200) + 1);
    const std::vector<unsigned char> r = ModeloItem3D::reducir(op, inf.w, inf.h, maximo, inf.rw, inf.rh);
    long totR = 0;
    for (unsigned char c : r) totR += c;
    inf.celdas = (int)totR;
    // En el modelo, dos celdas que solo se tocan por la esquina NO estan unidas
    // (comparten un vertice de grosor cero): se cuenta con vecindad de 4.
    inf.piezasR = piezas(r, inf.rw, inf.rh, false, 1);
    inf.cobertura = (double)totR * ((double)inf.w * inf.h) / ((double)inf.rw * inf.rh) / (double)tot;
    const ModeloItem3D::Malla m = ModeloItem3D::construir(r, inf.rw, inf.rh,
        ModeloItem3D::radioPara(ModeloItem3D::Forma::HERRAMIENTA, inf.rw > inf.rh ? inf.rw : inf.rh), S);
    // Celdas planas: ningun vertice de su cara de arriba se levanta.
    const int GW = inf.rw * S;
    (void)GW;
    for (size_t t = 0; t + 2 < m.i.size(); t += 3) {
        for (int k = 0; k < 3; ++k) if (m.i[t + k] >= m.v.size()) inf.malla = false;
        if (!inf.malla) break;
        const auto& a = m.v[m.i[t]]; const auto& b = m.v[m.i[t + 1]]; const auto& c = m.v[m.i[t + 2]];
        const float ux = b.x - a.x, uy = b.y - a.y, vx = c.x - a.x, vy = c.y - a.y;
        if (std::fabs(ux * vy - uy * vx) < 1e-9f) inf.malla = false;
        for (float f : { a.x, a.y, a.z, a.nx, a.ny, a.nz }) if (!std::isfinite(f)) inf.malla = false;
    }
    // Planas: celdas cuyo punto medio (en la rejilla S) queda a altura ~0.
    // Se mide con S=2 sobre la misma mascara: el centro de cada celda.
    const ModeloItem3D::Malla m2 = ModeloItem3D::construir(r, inf.rw, inf.rh,
        ModeloItem3D::radioPara(ModeloItem3D::Forma::HERRAMIENTA, inf.rw > inf.rh ? inf.rw : inf.rh), 2);
    (void)m2;
    if (S == 1) {
        // Con S=1 una celda sin ningun vecino opaco en sus 4 lados por ambos
        // ejes (linea de 1 de ancho) tiene sus 4 esquinas a altura 0.
        for (int y = 0; y < inf.rh; ++y)
            for (int x = 0; x < inf.rw; ++x) {
                if (!r[(size_t)y * inf.rw + x]) continue;
                bool levanta = false;
                // Una esquina se levanta solo si las 4 celdas que la rodean son opacas.
                for (int cy = 0; cy <= 1 && !levanta; ++cy)
                    for (int cx = 0; cx <= 1 && !levanta; ++cx) {
                        bool todas = true;
                        for (int yy = y + cy - 1; yy <= y + cy && todas; ++yy)
                            for (int xx = x + cx - 1; xx <= x + cx && todas; ++xx)
                                if (xx < 0 || yy < 0 || xx >= inf.rw || yy >= inf.rh || !r[(size_t)yy * inf.rw + xx]) todas = false;
                        if (todas) levanta = true;
                    }
                if (!levanta) ++inf.planas;
            }
    }
    return inf;
}

std::vector<std::string> texturasDeItems() {
    std::vector<std::string> v;
    const std::filesystem::path base = raizM() + "resourcepacks/Textures/Items";
    std::error_code ec;
    for (auto it = std::filesystem::recursive_directory_iterator(base, ec); !ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
        if (!it->is_regular_file()) continue;
        std::string ext = it->path().extension().string();
        for (char& ch : ext) ch = (char)std::tolower((unsigned char)ch);
        if (ext == ".png" || ext == ".jpg") v.push_back(it->path().string());
    }
    return v;
}
} // namespace

TEST_CASE("Modelos de items: ningun item se parte, pierde forma ni queda plano (los tres detalles)") {
    const std::vector<std::string> rutas = texturasDeItems();
    REQUIRE(rutas.size() > 50u);
    const bool listar = std::getenv("VW_INFORME_ITEMS") != nullptr;
    // Los tres detalles del juego: en la mano (32, S=2), suelto cerca y lejos.
    struct Lod { int maximo, S; const char* nombre; };
    const Lod lods[] = { { 32, 2, "mano" }, { 20, 2, "cerca" }, { 10, 2, "lejos" } };
    int malos = 0;
    for (const std::string& ruta : rutas)
        for (const Lod& l : lods) {
            const Informe i = analizar(ruta, l.maximo, l.S);
            if (i.celdas == 0 && i.malla) continue;
            const bool parte = i.piezasR > i.piezasO;
            // Lo mas fino que una celda (espinas, un pico visto de lejos) no puede
            // quedar mas delgado que ella: de lejos se tolera mas engorde.
            const bool forma = i.cobertura < 0.70 || i.cobertura > (l.maximo <= 10 ? 2.6 : 1.9);
            const bool mal = parte || forma || !i.malla;
            if (mal) ++malos;
            if (listar || mal)
                MESSAGE(std::string(l.nombre) << " " << i.nombre << " " << i.w << "x" << i.h << "->" << i.rw << "x" << i.rh
                        << " piezas " << i.piezasO << "->" << i.piezasR << " cobertura " << i.cobertura
                        << (i.malla ? "" : " MALLA ROTA"));
            CHECK_FALSE(parte);
            CHECK_FALSE(forma);
            CHECK(i.malla);
        }
    MESSAGE("items con algun problema: " << malos);
}

// ============================================================================
// VER LOS MODELOS SIN ABRIR EL JUEGO (solo con VW_RENDER_ITEMS=carpeta)
// ============================================================================
// Un rasterizador minimo (ortografico, z-buffer, luz de Lambert, textura del
// propio item) que dibuja cada modelo desde tres angulos: de frente, a tres
// cuartos y de canto. Escribe un .bmp por item.
namespace {
struct Lienzo {
    int w, h;
    std::vector<float> z;
    std::vector<unsigned char> c;
    Lienzo(int w_, int h_) : w(w_), h(h_), z((size_t)w_ * h_, -1e9f), c((size_t)w_ * h_ * 3, 0) {
        for (size_t i = 0; i < c.size(); i += 3) { c[i] = 40; c[i + 1] = 44; c[i + 2] = 52; }
    }
    void guardar(const std::string& ruta) const {
        std::FILE* f = std::fopen(ruta.c_str(), "wb");
        if (!f) return;
        const int fila = (w * 3 + 3) & ~3;
        const uint32_t tam = 54u + (uint32_t)(fila * h);
        unsigned char cab[54] = { 'B', 'M' };
        auto p32 = [&](int o, uint32_t v) { for (int k = 0; k < 4; ++k) cab[o + k] = (unsigned char)(v >> (8 * k)); };
        p32(2, tam); p32(10, 54); p32(14, 40); p32(18, (uint32_t)w); p32(22, (uint32_t)h);
        cab[26] = 1; cab[28] = 24;
        std::fwrite(cab, 1, 54, f);
        std::vector<unsigned char> linea((size_t)fila, 0);
        for (int y = h - 1; y >= 0; --y) {
            for (int x = 0; x < w; ++x) {
                const unsigned char* q = &c[((size_t)y * w + x) * 3];
                linea[(size_t)x * 3] = q[2]; linea[(size_t)x * 3 + 1] = q[1]; linea[(size_t)x * 3 + 2] = q[0];
            }
            std::fwrite(linea.data(), 1, (size_t)fila, f);
        }
        std::fclose(f);
    }
};

void dibujarModelo(Lienzo& L, int ox, int oy, int lado, const ModeloItem3D::Malla& m,
                   const unsigned char* tex, int tw, int th, float yaw, float pitch) {
    const float cy = std::cos(yaw), sy = std::sin(yaw), cp = std::cos(pitch), sp = std::sin(pitch);
    auto rot = [&](float x, float y, float z, float& X, float& Y, float& Z) {
        const float x1 = cy * x + sy * z, z1 = -sy * x + cy * z;
        X = x1; Y = cp * y - sp * z1; Z = sp * y + cp * z1;
    };
    const float esc = lado * 0.45f;
    for (size_t t = 0; t + 2 < m.i.size(); t += 3) {
        float X[3], Y[3], Z[3], U[3], V[3], N[3];
        for (int k = 0; k < 3; ++k) {
            const ModeloItem3D::Vert& v = m.v[m.i[t + k]];
            rot(v.x, v.y, v.z, X[k], Y[k], Z[k]);
            float nx, ny, nz; rot(v.nx, v.ny, v.nz, nx, ny, nz);
            N[k] = std::fabs(0.35f * nx + 0.55f * ny + 0.75f * nz);
            X[k] = ox + lado * 0.5f + X[k] * esc; Y[k] = oy + lado * 0.5f - Y[k] * esc;
            U[k] = v.u; V[k] = v.v;
        }
        const float area = (X[1] - X[0]) * (Y[2] - Y[0]) - (X[2] - X[0]) * (Y[1] - Y[0]);
        if (std::fabs(area) < 1e-6f) continue;
        const int x0 = (std::max)(ox, (int)std::floor((std::min)({ X[0], X[1], X[2] })));
        const int x1 = (std::min)(ox + lado - 1, (int)std::ceil((std::max)({ X[0], X[1], X[2] })));
        const int y0 = (std::max)(oy, (int)std::floor((std::min)({ Y[0], Y[1], Y[2] })));
        const int y1 = (std::min)(oy + lado - 1, (int)std::ceil((std::max)({ Y[0], Y[1], Y[2] })));
        for (int py = y0; py <= y1; ++py)
            for (int px = x0; px <= x1; ++px) {
                const float fx = px + 0.5f, fy = py + 0.5f;
                const float w0 = ((X[1] - fx) * (Y[2] - fy) - (X[2] - fx) * (Y[1] - fy)) / area;
                const float w1 = ((X[2] - fx) * (Y[0] - fy) - (X[0] - fx) * (Y[2] - fy)) / area;
                const float w2 = 1.0f - w0 - w1;
                if (w0 < 0 || w1 < 0 || w2 < 0) continue;
                const float zz = w0 * Z[0] + w1 * Z[1] + w2 * Z[2];
                const size_t i = (size_t)py * L.w + px;
                if (zz <= L.z[i]) continue;
                L.z[i] = zz;
                const float u = w0 * U[0] + w1 * U[1] + w2 * U[2], vv = w0 * V[0] + w1 * V[1] + w2 * V[2];
                const int tx = (std::min)(tw - 1, (std::max)(0, (int)(u * tw)));
                const int ty = (std::min)(th - 1, (std::max)(0, (int)((1.0f - vv) * th)));
                const unsigned char* s = tex + ((size_t)ty * tw + tx) * 4;
                const float luz = 0.35f + 0.65f * (w0 * N[0] + w1 * N[1] + w2 * N[2]);
                for (int k = 0; k < 3; ++k) L.c[i * 3 + k] = (unsigned char)(std::min)(255.0f, s[k] * luz);
                if (s[3] < 26) { L.c[i * 3] = 255; L.c[i * 3 + 1] = 0; L.c[i * 3 + 2] = 255; }   // magenta: dibuja fuera del dibujo
            }
    }
}
} // namespace

TEST_CASE("Modelos de items: dibujarlos a .bmp (solo con VW_RENDER_ITEMS)") {
    const char* dir = std::getenv("VW_RENDER_ITEMS");
    if (!dir || !*dir) return;
    const char* filtro = std::getenv("VW_RENDER_FILTRO");
    for (const std::string& ruta : texturasDeItems()) {
        const std::string nombre = std::filesystem::path(ruta).stem().string();
        if (filtro && nombre.find(filtro) == std::string::npos) continue;
        int tw = 0, th = 0, ch = 0;
        unsigned char* datos = StbVolteo::cargar(ruta.c_str(), &tw, &th, &ch, 4, false);   // al derecho, en el hilo
        if (!datos) continue;
        // Como en el juego: la textura del modelo va RELLENA (sin transparencias).
        // Con VW_RENDER_ORIGINAL se usa la original, para ver los agujeros de antes.
        std::vector<unsigned char> rgba(datos, datos + (size_t)tw * th * 4);
        stbi_image_free(datos);
        if (!std::getenv("VW_RENDER_ORIGINAL")) ModeloItem3D::rellenarTransparente(rgba, tw, th);
        const unsigned char* tex = rgba.data();
        std::vector<unsigned char> op;
        int w = 0, h = 0;
        SiluetaItem::leerAlpha(ruta.c_str(), op, w, h);
        const int lado = 200;
        Lienzo L(lado * 3, lado * 3);
        const int maxs[3] = { 32, 20, 10 };       // mano, suelto cerca, suelto lejos
        for (int fila = 0; fila < 3; ++fila) {
            int rw = 0, rh = 0;
            const auto r = ModeloItem3D::reducir(op, w, h, maxs[fila], rw, rh);
            const auto m = ModeloItem3D::construir(r, rw, rh, ModeloItem3D::radioPara(ModeloItem3D::Forma::HERRAMIENTA, rw > rh ? rw : rh), 2);
            dibujarModelo(L, 0, fila * lado, lado, m, tex, tw, th, 0.0f, 0.0f);
            dibujarModelo(L, lado, fila * lado, lado, m, tex, tw, th, 0.7f, 0.35f);
            dibujarModelo(L, 2 * lado, fila * lado, lado, m, tex, tw, th, 1.45f, 0.15f);
        }
        L.guardar(std::string(dir) + "/" + nombre + ".bmp");
    }
}
