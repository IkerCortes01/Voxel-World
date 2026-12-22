#pragma once
// ============================================================================
// ⭐ LA ANIMACION DE LOS COLIBRIES: PIEZAS, MUELLES, ALAS EN OCHO Y SONIDO
// ============================================================================
// PEDIDO (2026-12-17): "DALE ANIMACIONES Y SONIDOS A LOS COLIBRIS". Del
// encargo: animacion procedural barata por partes (alas, cabeza, cola,
// cuerpo), dirigida por los estados de la IA, con mezcla suave y sin subir el
// coste por ave.
//
// COMO
//   * Las mallas siguen siendo las 4 posturas de la especie (OBJ). Al
//     cargarlas se "riggean" solas: cada triangulo es CUERPO, CABEZA, COLA,
//     ALA (de un lado u otro), PATAS o BORRON segun la isla del atlas en que
//     cae su UV (el JSON del atlas de la especie: "piezas" -> "uv"). Sin
//     JSON, por posicion a lo largo del eje pico-cola. Pivotes (cuello, raiz
//     de la cola, cadera, hombros) salen de la geometria.
//   * Cada ave lleva muelles criticamente amortiguados (cabeceo, alabeo,
//     cabeza, cola, plumaje, patas, alas, pico, gorguera) que persiguen el
//     objetivo de su estado: nada salta, ni al cambiar de estado ni de malla.
//     El cabeceo que trae HORNEADO cada malla (ParamAnim::cabeceoMalla) se
//     descuenta: cambiar de malla no inclina el cuerpo de golpe.
//   * Por cuadro, una matriz GLOBAL por ave (que va a OpenGL: los vertices
//     del cuerpo no se tocan en CPU) y una RELATIVA por pieza (cabeza, cola,
//     patas) que solo pagan sus vertices. Medido en el informe.
//   * ALAS. Dos tarjetas por ave (la isla "ala" del atlas, 2 triangulos cada
//     una) movidas en tiempo de ejecucion por la cinematica del cernido:
//     amplitud 111 grados y plano del golpe 15 grados (MEDIDO en Selasphorus
//     rufus, Tobalske et al. 2007), elevacion al doble de frecuencia para el
//     OCHO de la punta (INFERIDO: la literatura describe la trayectoria en
//     ocho/U; no se encontro cifra de la especie) y giro del ala sobre su eje
//     largo al invertir el golpe (supinacion: el ala da sustentacion en la
//     subida, Warrick et al. 2005). La frecuencia real (53 Hz y mas) no se
//     puede dibujar a 60 FPS: la fase se SUBMUESTREA con un paso de medio
//     ciclo +-0,11 por cuadro (nunca el "efecto rueda de carreta", que haria
//     parecer lento el aleteo) y cada tarjeta se dibuja en 2-3 copias
//     translucidas a lo largo del obturador, sobre el abanico ("borron") que
//     ya traen las mallas. En camara lenta (banco) la fase es la real.
// ============================================================================

#include "Colibri.h"
#include <algorithm>
#include <array>
#include <utility>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace Colibries {

constexpr float GRAD = 0.01745329252f;
constexpr float PI_F = 3.14159265358979f;

// ----------------------------------------------------------------------------
// MATRIZ AFIN 3x4 (fila mayor: x' = m0 x + m1 y + m2 z + m3 ...)
// ----------------------------------------------------------------------------
struct Mat34 {
    float m[12] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0 };
    void aplicar(const float* p, float* o) const {
        o[0] = m[0] * p[0] + m[1] * p[1] + m[2] * p[2] + m[3];
        o[1] = m[4] * p[0] + m[5] * p[1] + m[6] * p[2] + m[7];
        o[2] = m[8] * p[0] + m[9] * p[1] + m[10] * p[2] + m[11];
    }
    void girar(const float* p, float* o) const {
        o[0] = m[0] * p[0] + m[1] * p[1] + m[2] * p[2];
        o[1] = m[4] * p[0] + m[5] * p[1] + m[6] * p[2];
        o[2] = m[8] * p[0] + m[9] * p[1] + m[10] * p[2];
    }
    // A matriz de columnas 4x4 de OpenGL.
    void aGL(float* g) const {
        g[0] = m[0]; g[1] = m[4]; g[2] = m[8];  g[3] = 0;
        g[4] = m[1]; g[5] = m[5]; g[6] = m[9];  g[7] = 0;
        g[8] = m[2]; g[9] = m[6]; g[10] = m[10]; g[11] = 0;
        g[12] = m[3]; g[13] = m[7]; g[14] = m[11]; g[15] = 1;
    }
};
inline Mat34 operator*(const Mat34& a, const Mat34& b) {
    Mat34 r;
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j)
            r.m[i * 4 + j] = a.m[i * 4] * b.m[j] + a.m[i * 4 + 1] * b.m[4 + j] + a.m[i * 4 + 2] * b.m[8 + j];
        r.m[i * 4 + 3] = a.m[i * 4] * b.m[3] + a.m[i * 4 + 1] * b.m[7] + a.m[i * 4 + 2] * b.m[11] + a.m[i * 4 + 3];
    }
    return r;
}
inline Mat34 traslacion(float x, float y, float z) { Mat34 r; r.m[3] = x; r.m[7] = y; r.m[11] = z; return r; }
inline Mat34 escala(float x, float y, float z) { Mat34 r; r.m[0] = x; r.m[5] = y; r.m[10] = z; return r; }
// Cabeceo: grados > 0 = morro arriba (+Z hacia +Y).
inline Mat34 cabecear(float grados) {
    const float c = std::cos(grados * GRAD), s = std::sin(grados * GRAD);
    Mat34 r; r.m[5] = c; r.m[6] = s; r.m[9] = -s; r.m[10] = c; return r;
}
// Alabeo: grados > 0 = el lado +X (el ala IZQUIERDA del ave) baja.
inline Mat34 alabear(float grados) {
    const float c = std::cos(grados * GRAD), s = std::sin(grados * GRAD);
    Mat34 r; r.m[0] = c; r.m[1] = s; r.m[4] = -s; r.m[5] = c; return r;
}
// Giro sobre un eje unitario cualquiera (Rodrigues).
inline Mat34 girarEje(const float* e, float grados) {
    const float c = std::cos(grados * GRAD), s = std::sin(grados * GRAD), t = 1 - c;
    const float x = e[0], y = e[1], z = e[2];
    Mat34 r;
    r.m[0] = t * x * x + c;     r.m[1] = t * x * y - s * z; r.m[2] = t * x * z + s * y;
    r.m[4] = t * x * y + s * z; r.m[5] = t * y * y + c;     r.m[6] = t * y * z - s * x;
    r.m[8] = t * x * z - s * y; r.m[9] = t * y * z + s * x; r.m[10] = t * z * z + c;
    return r;
}
inline Mat34 alrededor(const float* p, const Mat34& M) { return traslacion(p[0], p[1], p[2]) * M * traslacion(-p[0], -p[1], -p[2]); }

// ----------------------------------------------------------------------------
// LAS ISLAS DEL ATLAS (el JSON "<especie>_atlas.json")
// ----------------------------------------------------------------------------
struct IslaUV {
    std::string nombre;
    float u0 = 0, v0 = 0, u1 = 0, v1 = 0;   // como en el JSON: v hacia ABAJO
    float px[4] = { 0, 0, 0, 0 };           // rectangulo en la lamina fuente (fuente_px / lamina_px)
    bool hayPx = false;
};
struct Islas {
    std::vector<IslaUV> v;
    // Hombro y punta del ala abierta en px de la lamina, si el JSON los trae.
    float hombro[2] = { 0, 0 }, punta[2] = { 0, 0 };
    bool hayHombro = false;
    const IslaUV* buscar(const char* n) const { for (const IslaUV& i : v) if (i.nombre == n) return &i; return nullptr; }
};
namespace detalleAnim {
inline bool numeros(const std::string& s, size_t p, float* out, int n) {
    for (int k = 0; k < n; ++k) {
        while (p < s.size() && !(std::isdigit((unsigned char)s[p]) || s[p] == '-' || s[p] == '.')) {
            if (s[p] == ']' || s[p] == '}') return false;
            ++p;
        }
        if (p >= s.size()) return false;
        char* fin = nullptr;
        out[k] = std::strtof(s.c_str() + p, &fin);
        if (!fin || fin == s.c_str() + p) return false;
        p = (size_t)(fin - s.c_str());
    }
    return true;
}
inline bool clave(const std::string& s, size_t desde, size_t hasta, const char* k, float* out, int n) {
    const std::string q = std::string("\"") + k + "\"";
    const size_t p = s.find(q, desde);
    if (p == std::string::npos || p >= hasta) return false;
    return numeros(s, p + q.size(), out, n);
}
} // namespace detalleAnim

// Lee las islas. Tolerante: lo que no entiende lo salta (false si no hay ninguna).
inline bool cargarIslas(const std::string& ruta, Islas& is) {
    is = Islas();
    std::FILE* f = std::fopen(ruta.c_str(), "rb");
    if (!f) return false;
    std::string s;
    char buf[4096];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0) s.append(buf, n);
    std::fclose(f);
    const size_t p0 = s.find("\"piezas\"");
    if (p0 == std::string::npos) return false;
    size_t p = s.find('{', p0);
    if (p == std::string::npos) return false;
    ++p;
    while (p < s.size()) {
        const size_t q = s.find_first_of("\"}", p);
        if (q == std::string::npos || s[q] == '}') break;
        const size_t q2 = s.find('"', q + 1);
        if (q2 == std::string::npos) break;
        IslaUV isla;
        isla.nombre = s.substr(q + 1, q2 - q - 1);
        const size_t a = s.find('{', q2), b = (a == std::string::npos) ? a : s.find('}', a);
        if (a == std::string::npos || b == std::string::npos) break;
        float uv[4];
        if (detalleAnim::clave(s, a, b, "uv", uv, 4)) {
            isla.u0 = uv[0]; isla.v0 = uv[1]; isla.u1 = uv[2]; isla.v1 = uv[3];
            isla.hayPx = detalleAnim::clave(s, a, b, "fuente_px", isla.px, 4) || detalleAnim::clave(s, a, b, "lamina_px", isla.px, 4);
            if (isla.hayPx && (isla.px[0] < 0 || isla.px[2] <= isla.px[0])) isla.hayPx = false;
            is.v.push_back(isla);
        }
        p = b + 1;
    }
    // Hombro y punta (dos formatos: el del rubi y el del pico ancho).
    float h[2], t[2];
    if (detalleAnim::clave(s, 0, s.size(), "ala_hombro_px", h, 2) && detalleAnim::clave(s, 0, s.size(), "ala_punta_px", t, 2)) {
        is.hombro[0] = h[0]; is.hombro[1] = h[1]; is.punta[0] = t[0]; is.punta[1] = t[1]; is.hayHombro = true;
    } else if (detalleAnim::clave(s, 0, s.size(), "ala_raiz_x", h, 1) && detalleAnim::clave(s, 0, s.size(), "ala_raiz_y", h + 1, 1) &&
               detalleAnim::clave(s, 0, s.size(), "ala_punta_x", t, 1) && detalleAnim::clave(s, 0, s.size(), "ala_punta_y", t + 1, 1)) {
        is.hombro[0] = h[0]; is.hombro[1] = h[1]; is.punta[0] = t[0]; is.punta[1] = t[1]; is.hayHombro = true;
    }
    return !is.v.empty();
}

// ----------------------------------------------------------------------------
// EL RIG DE UNA MALLA
// ----------------------------------------------------------------------------
enum Pieza : uint8_t { PZ_CUERPO = 0, PZ_CABEZA, PZ_COLA, PZ_ALA_IZQ, PZ_ALA_DER, PZ_PATAS, PZ_BORRON, N_PIEZAS };
// PZ_ALA_IZQ: lado +X (con el pico hacia +Z y +Y arriba, +X es la IZQUIERDA del ave).

struct Rig {
    std::vector<uint8_t> pieza;           // una por TRIANGULO (para ocultar piezas)
    // Por VERTICE: la pieza que lo mueve y cuanto (0 = solo el cuerpo). Las
    // piezas de isla propia pesan 1; la cola que es parte del tronco (el rubi
    // posado) se funde con un peso suave a lo largo del eje: sin grietas.
    std::vector<uint8_t> piezaV;
    std::vector<float> pesoV;
    float cuello[3] = { 0, 0, 0 }, colaRaiz[3] = { 0, 0, 0 }, cadera[3] = { 0, 0, 0 };
    float centroCabeza[3] = { 0, 0, 0 };  // centro de la cabeza CON el pico (lo que ve el ojo)
    float hombro[2][3] = { { 0, 0, 0 }, { 0, 0, 0 } };
    size_t n[N_PIEZAS] = {};
    bool porIslas = false;
    bool colaDelTronco = false;           // la cola es el final del tronco (no se abre en abanico)
    // Para posarMalla: la base (xyz por vertice de la sopa), los vertices UNICOS
    // que mueve cada pieza (xyz y peso, agrupados por pieza) y sus copias en la
    // sopa; y los de la gorguera (con su peso).
    std::vector<float> base, uni, uniPeso, gorgPeso;
    std::vector<uint32_t> movSopa, movUnico, gorgSopa;
    uint32_t inicioSopa[N_PIEZAS + 1] = {}, inicioUni[N_PIEZAS + 1] = {};
};

// La tarjeta del ala abierta (para las alas que se mueven): las 4 esquinas de
// la isla del ala con su UV (la del OBJ: v hacia arriba) y su posicion en el
// plano del ala: a = a lo largo (hombro -> punta), b = hacia el borde de fuga.
struct CartaAla {
    float a[4] = {}, b[4] = {}, u[4] = {}, v[4] = {};
    bool ok = false;
};

namespace detalleAnim {
inline int clasificar(const std::string& nombre) {
    auto empieza = [&](const char* p) { return nombre.compare(0, std::strlen(p), p) == 0; };
    if (empieza("cabeza") || empieza("pico")) return PZ_CABEZA;
    if (empieza("cola")) return PZ_COLA;
    if (empieza("pata")) return PZ_PATAS;
    if (empieza("borron")) return PZ_BORRON;
    if (empieza("ala")) return PZ_ALA_IZQ;   // el lado se decide por la posicion
    return PZ_CUERPO;
}
} // namespace detalleAnim

inline void construirRig(const Malla& m, const Islas* is, Rig& r) {
    r = Rig();
    const size_t nt = m.triangulos();
    r.pieza.assign(nt, PZ_CUERPO);
    r.piezaV.assign(nt * 3, PZ_CUERPO);
    r.pesoV.assign(nt * 3, 0.0f);
    float zmin = 1e9f, zmax = -1e9f, ymin = 1e9f, ymax = -1e9f;
    for (size_t i = 0; i < m.v.size(); i += 5) {
        zmin = (std::min)(zmin, m.v[i + 2]); zmax = (std::max)(zmax, m.v[i + 2]);
        ymin = (std::min)(ymin, m.v[i + 1]); ymax = (std::max)(ymax, m.v[i + 1]);
    }
    const float largo = (std::max)(1e-4f, zmax - zmin);
    std::vector<uint8_t> esPico(nt, 0);
    r.porIslas = is && !is->v.empty();
    for (size_t t = 0; t < nt; ++t) {
        const float* p = &m.v[t * 15];
        const float cx = (p[0] + p[5] + p[10]) / 3.0f, cz = (p[2] + p[7] + p[12]) / 3.0f;
        const float cu = (p[3] + p[8] + p[13]) / 3.0f, cv = 1.0f - (p[4] + p[9] + p[14]) / 3.0f;
        int pz = PZ_CUERPO;
        if (r.porIslas) {
            float mejor = 1e9f;
            for (const IslaUV& isla : is->v) {
                if (cu < isla.u0 || cu > isla.u1 || cv < isla.v0 || cv > isla.v1) continue;
                const float area = (isla.u1 - isla.u0) * (isla.v1 - isla.v0);
                if (area < mejor) {
                    mejor = area; pz = detalleAnim::clasificar(isla.nombre);
                    esPico[t] = isla.nombre.compare(0, 4, "pico") == 0;
                }
            }
        } else {
            // Sin islas: por posicion a lo largo del eje (pico +Z, cola -Z).
            if (cz > zmin + 0.80f * largo) pz = PZ_CABEZA;
            else if (cz < zmin + 0.22f * largo) pz = PZ_COLA;
        }
        if (!m.borron.empty() && m.borron[t]) pz = PZ_BORRON;
        if (pz == PZ_ALA_IZQ && cx < 0) pz = PZ_ALA_DER;
        r.pieza[t] = (uint8_t)pz;
        r.n[pz]++;
    }
    // ---- pivotes ----
    auto media = [&](auto&& filtro, float* out) -> int {
        double s[3] = { 0, 0, 0 }; int c = 0;
        for (size_t t = 0; t < nt; ++t)
            for (int k = 0; k < 3; ++k) {
                const float* p = &m.v[t * 15 + k * 5];
                if (!filtro(t, p)) continue;
                s[0] += p[0]; s[1] += p[1]; s[2] += p[2]; ++c;
            }
        if (c) for (int e = 0; e < 3; ++e) out[e] = (float)(s[e] / c);
        return c;
    };
    float cabeza[3] = { 0, 0, zmax }, cuerpo[3] = { 0, 0, 0 };
    if (!media([&](size_t t, const float*) { return r.pieza[t] == PZ_CABEZA && !esPico[t]; }, cabeza))
        media([&](size_t t, const float*) { return r.pieza[t] == PZ_CABEZA; }, cabeza);
    media([&](size_t t, const float*) { return r.pieza[t] == PZ_CUERPO; }, cuerpo);
    for (int e = 0; e < 3; ++e) r.cuello[e] = cabeza[e] + (cuerpo[e] - cabeza[e]) * 0.40f;
    for (int e = 0; e < 3; ++e) r.centroCabeza[e] = cabeza[e];
    media([&](size_t t, const float*) { return r.pieza[t] == PZ_CABEZA; }, r.centroCabeza);
    // raiz de la cola: lo mas adelantado de la cola
    float zc = -1e9f, zc0 = 1e9f;
    for (size_t t = 0; t < nt; ++t) if (r.pieza[t] == PZ_COLA) for (int k = 0; k < 3; ++k) { zc = (std::max)(zc, m.v[t * 15 + k * 5 + 2]); zc0 = (std::min)(zc0, m.v[t * 15 + k * 5 + 2]); }
    if (zc > -1e8f) media([&](size_t t, const float* p) { return r.pieza[t] == PZ_COLA && p[2] > zc - 0.15f * (zc - zc0) - 1e-5f; }, r.colaRaiz);
    else { r.colaRaiz[0] = 0; r.colaRaiz[1] = 0; r.colaRaiz[2] = zmin + 0.25f * largo; }
    r.colaRaiz[0] = 0.0f;
    // Pesos por vertice de las piezas con isla propia.
    for (size_t t = 0; t < nt; ++t) {
        const uint8_t pz = r.pieza[t];
        if (pz == PZ_CABEZA || pz == PZ_COLA || pz == PZ_PATAS)
            for (int k = 0; k < 3; ++k) { r.piezaV[t * 3 + k] = pz; r.pesoV[t * 3 + k] = 1.0f; }
    }
    // Cola sin isla (parte del tronco): el ultimo 30 % del eje, fundido.
    if (r.n[PZ_COLA] == 0) {
        const float zCorte = zmin + 0.30f * largo, banda = 0.08f * largo;
        double sy = 0; int cy = 0;
        for (size_t t = 0; t < nt; ++t) {
            if (r.pieza[t] != PZ_CUERPO) continue;
            for (int k = 0; k < 3; ++k) {
                const float z = m.v[t * 15 + k * 5 + 2];
                float w = (zCorte + banda - z) / (2.0f * banda);
                w = (std::max)(0.0f, (std::min)(1.0f, w));
                w = w * w * (3.0f - 2.0f * w);
                if (w <= 0.0f) continue;
                r.piezaV[t * 3 + k] = PZ_COLA; r.pesoV[t * 3 + k] = w;
                if (std::fabs(z - zCorte) < banda) { sy += m.v[t * 15 + k * 5 + 1]; ++cy; }
            }
        }
        r.colaRaiz[0] = 0.0f; r.colaRaiz[1] = cy ? (float)(sy / cy) : 0.0f; r.colaRaiz[2] = zCorte;
        r.colaDelTronco = true;
    }
    // cadera: lo mas alto de las patas
    float yp = -1e9f, yp0 = 1e9f;
    for (size_t t = 0; t < nt; ++t) if (r.pieza[t] == PZ_PATAS) for (int k = 0; k < 3; ++k) { yp = (std::max)(yp, m.v[t * 15 + k * 5 + 1]); yp0 = (std::min)(yp0, m.v[t * 15 + k * 5 + 1]); }
    if (yp > -1e8f) {
        media([&](size_t t, const float* p) { return r.pieza[t] == PZ_PATAS && p[1] > yp - 0.25f * (yp - yp0) - 1e-5f; }, r.cadera);
        r.cadera[0] = 0.0f;
    } else { r.cadera[0] = 0; r.cadera[1] = ymin + 0.3f * (ymax - ymin); r.cadera[2] = 0; }
    // hombros: del abanico (borron), la arista mas cercana al cuerpo; del ala
    // abierta, lo mas cercano a la linea media; del ala plegada, lo mas adelantado.
    for (int lado = 0; lado < 2; ++lado) {
        const float sg = lado == 0 ? 1.0f : -1.0f;
        const int piezaAla = lado == 0 ? PZ_ALA_IZQ : PZ_ALA_DER;
        auto delLado = [&](size_t t, int pz) {
            if (r.pieza[t] != pz) return false;
            const float* p = &m.v[t * 15];
            return (p[0] + p[5] + p[10]) * sg > 0.0f;
        };
        float xmin = 1e9f, xmax = -1e9f, zmx = -1e9f, zmn = 1e9f; int c = 0; int pzUsada = -1;
        for (int intento = 0; intento < 2 && c == 0; ++intento) {
            const int pz = intento == 0 ? PZ_BORRON : piezaAla;
            for (size_t t = 0; t < nt; ++t) {
                if (!delLado(t, pz)) continue;
                for (int k = 0; k < 3; ++k) {
                    const float* p = &m.v[t * 15 + k * 5];
                    xmin = (std::min)(xmin, std::fabs(p[0])); xmax = (std::max)(xmax, std::fabs(p[0]));
                    zmx = (std::max)(zmx, p[2]); zmn = (std::min)(zmn, p[2]); ++c;
                }
            }
            if (c) pzUsada = pz;
        }
        if (!c) {
            r.hombro[lado][0] = sg * 0.008f / LADO_BLOQUE_M; r.hombro[lado][1] = 0.004f / LADO_BLOQUE_M; r.hombro[lado][2] = 0.006f / LADO_BLOQUE_M;
            continue;
        }
        const bool abierta = pzUsada == PZ_BORRON || (xmax - xmin) > (zmx - zmn);
        if (abierta)
            media([&](size_t t, const float* p) { return delLado(t, pzUsada) && std::fabs(p[0]) < xmin + 0.08f * (xmax - xmin) + 1e-5f; }, r.hombro[lado]);
        else
            media([&](size_t t, const float* p) { return delLado(t, pzUsada) && p[2] > zmx - 0.08f * (zmx - zmn) - 1e-5f; }, r.hombro[lado]);
    }
    // ---- listas para posar deprisa (posarMalla) ----
    // La malla es una sopa de triangulos: cada vertice compartido aparece en
    // 3-6 triangulos. Los que mueve una pieza se transforman UNA vez (unicos,
    // agrupados por pieza) y se copian a sus copias de la sopa.
    r.base.resize(nt * 9);
    for (size_t iv = 0; iv < nt * 3; ++iv) for (int e = 0; e < 3; ++e) r.base[iv * 3 + e] = m.v[iv * 5 + e];
    r.movSopa.clear(); r.movUnico.clear(); r.uni.clear(); r.uniPeso.clear(); r.gorgSopa.clear(); r.gorgPeso.clear();
    for (int pz = 0; pz < N_PIEZAS; ++pz) {
        r.inicioSopa[pz] = (uint32_t)r.movSopa.size();
        r.inicioUni[pz] = (uint32_t)r.uniPeso.size();
        std::vector<std::pair<std::array<uint32_t, 4>, uint32_t>> claves;   // (x,y,z,peso en bits) -> unico
        for (size_t iv = 0; iv < nt * 3; ++iv) {
            if (r.piezaV[iv] != pz || r.pesoV[iv] <= 0.0f) continue;
            std::array<uint32_t, 4> k;
            std::memcpy(&k[0], &m.v[iv * 5], 12); std::memcpy(&k[3], &r.pesoV[iv], 4);
            claves.push_back({ k, (uint32_t)iv });
        }
        std::sort(claves.begin(), claves.end());
        for (size_t i = 0; i < claves.size(); ++i) {
            if (i == 0 || claves[i].first != claves[i - 1].first) {
                const uint32_t iv = claves[i].second;
                for (int e = 0; e < 3; ++e) r.uni.push_back(m.v[iv * 5 + e]);
                r.uniPeso.push_back(r.pesoV[iv]);
            }
            r.movSopa.push_back(claves[i].second);
            r.movUnico.push_back((uint32_t)r.uniPeso.size() - 1);
        }
    }
    r.inicioSopa[N_PIEZAS] = (uint32_t)r.movSopa.size();
    r.inicioUni[N_PIEZAS] = (uint32_t)r.uniPeso.size();
    if (!m.w.empty())
        for (size_t iv = 0; iv < nt * 3; ++iv)
            if (m.w[iv * 2] > 0.0f) { r.gorgSopa.push_back((uint32_t)iv); r.gorgPeso.push_back(m.w[iv * 2]); }
}

// Hombros de las mallas de vuelo: el pivote del abanico (borron) si sale
// simetrico (rubi, berilo); si no (el abanico del pico ancho no pasa por el
// hombro), el del ala plegada de la malla posada girado por la diferencia de
// cabeceo horneado. Se llama con los 4 rigs de una especie.
inline void ajustarHombros(Rig* rigs, const ParamAnim& P) {
    const Rig& Rp = rigs[P_PERCHADO];
    for (int m = 0; m < N_POSES; ++m) {
        if (m == P_PERCHADO || m == P_TORPOR) continue;
        Rig& R = rigs[m];
        const float* a = R.hombro[0]; const float* b = R.hombro[1];
        const bool simetrico = R.n[PZ_BORRON] > 0 && a[0] > 0.003f && std::fabs(a[0] + b[0]) < 0.15f * a[0] &&
                               std::fabs(a[1] - b[1]) < 0.004f && std::fabs(a[2] - b[2]) < 0.004f;
        if (simetrico) continue;
        const Mat34 g = cabecear(P.cabeceoMalla[m] - P.cabeceoMalla[P_PERCHADO]);
        for (int l = 0; l < 2; ++l) g.aplicar(Rp.hombro[l], R.hombro[l]);
    }
}

// La tarjeta del ala de un lado a partir de las islas. largoBloques: el ala
// abierta, hombro a punta.
inline CartaAla construirCarta(const Islas& is, int lado, float largoBloques) {
    CartaAla c;
    const IslaUV* I = lado == 0 ? is.buscar("ala_izquierda") : is.buscar("ala_derecha");
    if (!I) I = is.buscar("ala");
    if (!I) return c;
    const float W = I->u1 - I->u0, H = I->v1 - I->v0;
    if (W <= 0 || H <= 0) return c;
    // Hombro (S) y punta (T) en coordenadas normalizadas de la isla (0..1).
    float S[2], T[2];
    const bool izquierdaDeLamina = !I->hayPx || (0.5f * (I->px[0] + I->px[2]) < 1024.0f);
    if (is.hayHombro && I->hayPx && I == is.buscar("ala")) {
        const float pw = I->px[2] - I->px[0], ph = I->px[3] - I->px[1];
        S[0] = (is.hombro[0] - I->px[0]) / pw; S[1] = (is.hombro[1] - I->px[1]) / ph;
        T[0] = (is.punta[0] - I->px[0]) / pw;  T[1] = (is.punta[1] - I->px[1]) / ph;
    } else if (izquierdaDeLamina) {
        // Las laminas de los tres colibries dibujan el ala izquierda con el
        // hombro a la DERECHA (rubi: hombro 0,96/0,53, punta 0,01/0,04; MEDIDO
        // de su JSON) y la derecha en espejo.
        S[0] = 0.96f; S[1] = 0.53f; T[0] = 0.01f; T[1] = 0.06f;
    } else {
        S[0] = 0.04f; S[1] = 0.53f; T[0] = 0.99f; T[1] = 0.06f;
    }
    // A uv del atlas (isotropo: el atlas es cuadrado).
    const float su = I->u0 + S[0] * W, sv = I->v0 + S[1] * H, tu = I->u0 + T[0] * W, tv = I->v0 + T[1] * H;
    float eu = tu - su, ev = tv - sv;
    const float L = std::sqrt(eu * eu + ev * ev);
    if (L < 1e-5f) return c;
    eu /= L; ev /= L;
    float fu = -ev, fv = eu;   // perpendicular; hacia donde esta el grueso del ala (borde de fuga)
    const float mu = 0.5f * (I->u0 + I->u1) - su, mv = 0.5f * (I->v0 + I->v1) - sv;
    if (mu * fu + mv * fv < 0) { fu = -fu; fv = -fv; }
    const float k = largoBloques / L;
    const float cu[4] = { I->u0, I->u1, I->u1, I->u0 }, cv[4] = { I->v0, I->v0, I->v1, I->v1 };
    for (int q = 0; q < 4; ++q) {
        const float du = cu[q] - su, dv = cv[q] - sv;
        c.a[q] = (du * eu + dv * ev) * k;
        c.b[q] = (du * fu + dv * fv) * k;
        c.u[q] = cu[q]; c.v[q] = 1.0f - cv[q];
    }
    c.ok = true;
    return c;
}

// ----------------------------------------------------------------------------
// LOS MUELLES (criticamente amortiguados, solucion exacta: estables con
// cualquier dt y sin saltos: la posicion es continua)
// ----------------------------------------------------------------------------
inline void muelle(Muelle& m, float objetivo, float w, float dt) {
    const float e = std::exp(-w * dt);
    const float c1 = m.x - objetivo, c2 = m.v + w * c1;
    m.x = objetivo + (c1 + c2 * dt) * e;
    m.v = (m.v - w * c2 * dt) * e;
}
inline float envolvente(float t, float dur, float sube = 0.25f) {
    if (t <= 0 || t >= dur) return 0.0f;
    const float a = (std::min)(1.0f, t / (dur * sube)), b = (std::min)(1.0f, (dur - t) / (dur * sube));
    const float x = (std::min)(a, b);
    return x * x * (3.0f - 2.0f * x);
}
inline float envolverAngulo(float a) {
    while (a > PI_F) a -= 2.0f * PI_F;
    while (a < -PI_F) a += 2.0f * PI_F;
    return a;
}
inline bool vuela(Estado e) { return estadoDeVuelo(e); }   // INCUBANDO: posada en el nido

// Frecuencia de aleteo REAL en cernido de esta ave (Hz).
inline float aleteoBaseHz(const Especie& E, bool macho) {
    float f = E.anim.aleteoCernidoHz;
    if (f <= 0.0f) f = (E.aleteoRealMinHz > 0 && E.aleteoRealMaxHz > 0) ? 0.5f * (E.aleteoRealMinHz + E.aleteoRealMaxHz) : 45.0f;
    return f * (macho ? E.anim.factorMacho : 1.0f);
}

namespace detalleAnim {
inline float r01(Animacion& n) { n.azar ^= n.azar << 13; n.azar ^= n.azar >> 17; n.azar ^= n.azar << 5; return (float)(n.azar & 0xFFFFFF) / (float)0x1000000; }
inline float expo(Animacion& n, float media) { return -std::log(1.0f - 0.999f * r01(n)) * media; }
inline void evento(Animacion& n, Audio::Llamada l) { if (n.evento == 0) n.evento = (uint8_t)l; }
} // namespace detalleAnim

// ----------------------------------------------------------------------------
// ⭐ ANIMAR: un paso (dt en segundos de animacion). Determinista.
// ----------------------------------------------------------------------------
inline void animar(Ave& a, const Especie& E, float dt) {
    using namespace detalleAnim;
    Animacion& n = a.anim;
    const ParamAnim& P = E.anim;
    if (dt <= 0.0f) return;
    if (dt > 0.1f) dt = 0.1f;
    const Estado e = a.estado;
    const bool fly = vuela(e);
    if (!n.iniciada) {
        n.iniciada = true;
        n.azar = (a.ident * 2654435761u) ^ (uint32_t)(a.fase * 1000.0f) ^ 0x5bd1e995u;
        if (!n.azar) n.azar = 1;
        n.pose = (uint8_t)poseDe(e);
        n.cabeceo.x = P.cabeceoMalla[n.pose];
        n.cabezaPitch.x = P.cabezaMalla[n.pose];
        n.ahuecado.x = P.ahuecadoMalla[n.pose];
        n.patas.x = fly ? 0.0f : 1.0f;
        n.alas.x = fly ? 1.0f : 0.0f;
        n.colaAbre.x = n.pose == P_ESTACIONARIO ? 1.0f : 0.0f;
        n.yawDibujo = a.yaw;
        n.hz = aleteoBaseHz(E, a.macho);
        n.faseAla = n.faseVisual = a.fase;
        n.estadoPrev = (uint8_t)e;
        n.tLlamada = expo(n, 60.0f / (std::max)(0.05f, E.sonido.chipsPorMinuto));
        n.tGestoProx = 2.0f + 4.0f * r01(n);
    }
    n.reloj += dt;
    // ---- cambios de estado: eventos de sonido ----
    if ((uint8_t)e != n.estadoPrev) {
        const Estado antes = (Estado)n.estadoPrev;
        if (e == PERSECUCION) evento(n, Audio::Llamada::PARLOTEO);
        else if (e == HUIDA) evento(n, Audio::Llamada::ALARMA);
        else if (e == CAZA && r01(n) < 0.5f) evento(n, Audio::Llamada::CHIP);
        else if (antes == PERCHADO && e == DIRECCIONAL && r01(n) < 0.35f) evento(n, Audio::Llamada::CHIP);
        if (fly) { n.gesto = Gesto::NINGUNO; n.tGesto = 0; }
        if (e == TORPOR || antes == TORPOR) n.tCabezaLenta = 2.0f;   // despertar es lento
        n.estadoPrev = (uint8_t)e;
        n.tEnEstado = 0;
    }
    n.tEnEstado += dt;

    // ---- yaw dibujado (el de la IA salta al mirar alrededor) y giro ----
    {
        const float d = envolverAngulo(a.yaw - n.yawDibujo);
        const float paso = d * (1.0f - std::exp(-14.0f * dt));
        n.yawDibujo = envolverAngulo(n.yawDibujo + paso);
        n.giro += (paso / dt - n.giro) * (1.0f - std::exp(-8.0f * dt));
    }
    const float vh = std::sqrt(a.vx * a.vx + a.vz * a.vz);
    const float vel = std::sqrt(vh * vh + a.vy * a.vy);
    n.velFiltrada += (vel - n.velFiltrada) * (1.0f - std::exp(-6.0f * dt));
    n.vyFiltrada += (a.vy - n.vyFiltrada) * (1.0f - std::exp(-6.0f * dt));
    // 0 = cernido, 1 = vuelo directo rapido
    const float s = fly ? (std::max)(0.0f, (std::min)(1.0f, (n.velFiltrada - 0.8f) / (std::max)(0.5f, E.velCrucero * 0.55f))) : 0.0f;

    // ---- la malla, con histeresis en vuelo ----
    Pose pz;
    if (!fly) pz = poseDe(e);
    else if (e == ESTACIONARIO || e == RETROCESO || e == BANO) pz = P_ESTACIONARIO;
    else if (n.pose == P_ESTACIONARIO) pz = s > 0.45f ? P_DIRECCIONAL : P_ESTACIONARIO;
    else if (n.pose == P_DIRECCIONAL) pz = s < 0.20f ? P_ESTACIONARIO : P_DIRECCIONAL;
    else pz = s > 0.30f ? P_DIRECCIONAL : P_ESTACIONARIO;
    if ((uint8_t)pz != n.pose) { n.poseAnt = n.pose; n.mezclaPose = 0.0f; }
    n.pose = (uint8_t)pz;
    n.mezclaPose = (std::min)(1.0f, n.mezclaPose + dt / 0.3f);
    n.tCabezaLenta = (std::max)(0.0f, n.tCabezaLenta - dt);

    // ---- objetivos ----
    const float fase = a.fase;
    const float t = n.reloj;
    float cab, cabz, cola = 0.0f, colaP = 0.0f, ahu = 1.0f, pat, al, pico = 0.0f, gor = 0.0f, alab = 0.0f, hYaw = 0.0f, osc = 0.0f;
    float wAhu = 6.0f;
    if (fly) {
        const float cabHover = P.cabeceoMalla[P_ESTACIONARIO], cabDir = P.cabeceoMalla[P_DIRECCIONAL];
        cab = cabHover + (cabDir - cabHover) * s;
        // picado: morro abajo al bajar, arriba al subir (la mitad del angulo de la trayectoria)
        float pend = std::atan2(n.vyFiltrada, (std::max)(0.5f, vh)) / GRAD;
        pend = (std::max)(-60.0f, (std::min)(45.0f, pend));
        cab += pend * 0.5f * s;
        cabz = P.cabezaMalla[P_ESTACIONARIO] + (P.cabezaMalla[P_DIRECCIONAL] - P.cabezaMalla[P_ESTACIONARIO]) * s;
        // CERNIDO: el cuerpo se mece (cabeceo y alabeo lentos) y la cola abre y
        // cierra para estabilizar; la cabeza se queda quieta (se descuenta).
        // MEDIDO cualitativo (video); amplitudes y ritmos ESTIMADO.
        const float cern = 1.0f - s;
        osc = cern * 3.0f * std::sin(2.0f * PI_F * 1.1f * t + fase);
        cab += osc;
        // alabeo de viraje coordinado: tan(alabeo) = v * giro / g
        const float lateral = vel * LADO_BLOQUE_M * n.giro / 9.81f;
        alab = std::atan(lateral) / GRAD;
        alab = (std::max)(-60.0f, (std::min)(60.0f, alab)) + cern * 4.0f * std::sin(2.0f * PI_F * 0.8f * t + 1.3f + fase);
        cola = 1.0f + (0.1f - 1.0f) * s;
        cola *= 0.8f + 0.2f * std::sin(2.0f * PI_F * 1.6f * t + fase);
        colaP = cern * 10.0f * std::sin(2.0f * PI_F * 1.6f * t + fase + 0.8f);
        if (e == PERSECUCION || e == HUIDA || e == CORTEJO) cola = (std::max)(cola, 0.9f);
        if (e == CAZA) cola = (std::max)(cola, 0.6f);
        pat = 0.0f;
        // ATERRIZAJE: cerca de la percha baja las patas y levanta el morro (frena).
        if (e == DIRECCIONAL && a.florObjetivo < 0 && n.tEnEstado > 0.3f) {
            const float dx = a.tx - a.x, dy = a.ty - a.y, dz = a.tz - a.z;
            const float d2 = dx * dx + dy * dy + dz * dz;
            if (d2 < 0.9f * 0.9f) { pat = 1.0f; cab = (std::max)(cab, cabHover); cola = (std::max)(cola, 0.7f); }
        }
        al = 1.0f;
        // LIBANDO: el pico entra y sale de la flor (~1,3 vaivenes/s, ESTIMADO).
        if (e == ESTACIONARIO && a.florObjetivo >= 0 && n.tEnEstado > 0.4f)
            pico = (0.010f + 0.008f * std::sin(2.0f * PI_F * 1.3f * t + fase)) * (std::min)(1.0f, (n.tEnEstado - 0.4f) * 2.0f);
        if (a.macho) gor = e == CORTEJO ? 1.0f : (e == PERSECUCION ? 0.5f : 0.0f);
        // Vigilancia en el cernido sin flor y quiebros de cabeza cazando.
        if ((e == ESTACIONARIO && a.florObjetivo < 0) || e == CAZA) {
            n.tSacada -= dt;
            if (n.tSacada <= 0.0f) {
                const float amp = e == CAZA ? 30.0f : 50.0f;
                n.sacadaYaw = (r01(n) - 0.5f) * amp; n.sacadaPitch = (r01(n) - 0.5f) * 16.0f;
                n.tSacada = (e == CAZA ? 0.18f : 0.3f) + expo(n, 1.0f / (std::max)(0.1f, P.vigilanciaHz));
            }
            hYaw = n.sacadaYaw; cabz += n.sacadaPitch;
        }
        // CORTEJO: el silbido/zing en cada paso por el fondo del arco.
        if (e == CORTEJO) {
            const float periodo = P.cortejoPeriodo > 0.2f ? P.cortejoPeriodo : 2.0f;
            const float u = std::sin(a.tEstado * PI_F / periodo + a.fase);
            if ((u >= 0.0f) != (n.cortejoU >= 0.0f) && n.tEnEstado > 0.2f) evento(n, Audio::Llamada::CORTEJO);
            n.cortejoU = u;
        }
        // Chips de contacto mientras liba (a la mitad del ritmo de posado).
        if (e == ESTACIONARIO) {
            n.tLlamada -= dt * 0.5f;
            if (n.tLlamada <= 0.0f) { evento(n, Audio::Llamada::CHIP); n.tLlamada = expo(n, 60.0f / (std::max)(0.05f, E.sonido.chipsPorMinuto)); }
        }
    } else if (e == TORPOR) {
        // TORPOR: plumas esponjadas, cabeza recogida con el pico arriba (la malla
        // de torpor) y respiracion lenta. Entra despacio (~3 s).
        cab = P.cabeceoMalla[P_TORPOR];
        cabz = P.cabezaMalla[P_TORPOR];
        n.respira += dt * P.respiraTorporHz;
        ahu = P.ahuecadoMalla[P_TORPOR] * (1.0f + 0.02f * std::sin(2.0f * PI_F * n.respira));
        wAhu = 1.2f;
        pat = 1.0f; al = 0.0f;
    } else if (a.dormido) {
        // DORMIDO (2026-12-17): de noche, normotermico. Quieto, algo esponjado
        // y con la cabeza recogida; ni vigila, ni llama, ni se acicala
        // (ESTIMADO, a medio camino de la malla de torpor).
        cab = P.cabeceoMalla[P_PERCHADO];
        cabz = 0.5f * (P.cabezaMalla[P_PERCHADO] + P.cabezaMalla[P_TORPOR]);
        pat = 1.0f; al = 0.0f;
        n.respira += dt * P.respiraHz * 0.7f;
        ahu = 1.0f + 0.4f * (P.ahuecadoMalla[P_TORPOR] - 1.0f) + 0.008f * std::sin(2.0f * PI_F * n.respira);
        wAhu = 1.5f;
        n.gesto = Gesto::NINGUNO;
    } else {
        // POSADO (y la hembra en el nido: INCUBANDO)
        cab = P.cabeceoMalla[P_PERCHADO];
        cabz = P.cabezaMalla[P_PERCHADO];
        pat = 1.0f; al = 0.0f;
        n.respira += dt * P.respiraHz;
        ahu = 1.0f + 0.006f * std::sin(2.0f * PI_F * n.respira);
        // Vigilando: giros RAPIDOS de cabeza a un lado y otro.
        n.tSacada -= dt;
        if (n.tSacada <= 0.0f) {
            n.sacadaYaw = (r01(n) - 0.5f) * 140.0f; n.sacadaPitch = (r01(n) - 0.5f) * 30.0f;
            n.tSacada = 0.25f + expo(n, 1.0f / (std::max)(0.1f, P.vigilanciaHz));
        }
        hYaw = n.sacadaYaw; cabz += n.sacadaPitch;
        // La cola sube y baja de vez en cuando.
        n.tMeneo -= dt;
        if (n.tMeneo <= 0.0f) { n.meneo = 1.0f; n.tMeneo = 0.6f + expo(n, 60.0f / (std::max)(0.5f, P.colaMeneoPorMin)); }
        if (n.meneo > 0.0f) { colaP = 16.0f * std::sin(PI_F * (1.0f - n.meneo)); n.meneo = (std::max)(0.0f, n.meneo - dt / 0.35f); }
        // Chips de contacto.
        n.tLlamada -= dt;
        if (n.tLlamada <= 0.0f) { evento(n, Audio::Llamada::CHIP); n.tLlamada = expo(n, 60.0f / (std::max)(0.05f, E.sonido.chipsPorMinuto)); }
        // Gestos: acicalarse, estirar un ala, sacudir las plumas.
        if (n.gesto == Gesto::NINGUNO && n.tEnEstado > 1.5f) {
            n.tGestoProx -= dt;
            // Mojada (lluvia o bano): se sacude mucho mas (ESTIMADO, x6).
            const float sacude = P.sacudePorMin * (a.mojado ? 6.0f : 1.0f);
            const float total = P.acicalaPorMin + P.estiraPorMin + sacude;
            if (n.tGestoProx <= 0.0f && total > 0.0f) {
                const float r = r01(n) * total;
                n.gesto = r < P.acicalaPorMin ? Gesto::ACICALAR : (r < P.acicalaPorMin + P.estiraPorMin ? Gesto::ESTIRAR_ALA : Gesto::SACUDIR);
                n.durGesto = n.gesto == Gesto::ACICALAR ? 2.5f + 1.5f * r01(n) : (n.gesto == Gesto::ESTIRAR_ALA ? 1.3f : 0.5f);
                n.tGesto = 0.0f;
                n.ladoGesto = r01(n) < 0.5f ? 1 : -1;
                n.tGestoProx = expo(n, 60.0f / total);
            }
        }
    }
    // ---- el gesto en curso (solo posado) ----
    if (n.gesto != Gesto::NINGUNO) {
        n.tGesto += dt;
        if (fly || e == TORPOR || n.tGesto >= n.durGesto) { n.gesto = Gesto::NINGUNO; n.tGesto = 0.0f; }
        else {
            const float env = envolvente(n.tGesto, n.durGesto);
            const float tg = n.tGesto;
            switch (n.gesto) {
            case Gesto::ACICALAR:
                hYaw = n.ladoGesto * 125.0f * env;
                cabz += (-35.0f + 10.0f * std::sin(2.0f * PI_F * 3.5f * tg)) * env;
                ahu += 0.05f * env;
                break;
            case Gesto::ESTIRAR_ALA:
                cola = 0.8f * env;
                colaP += -8.0f * env;
                break;
            case Gesto::SACUDIR:
                alab += 14.0f * std::sin(2.0f * PI_F * 15.0f * tg) * env;
                ahu = (std::max)(ahu, 1.0f + 0.15f * env);
                hYaw += 25.0f * std::sin(2.0f * PI_F * 12.0f * tg) * env;
                break;
            default: break;
            }
        }
    }
    // ---- los muelles ----
    muelle(n.cabeceo, cab, 12.0f, dt);
    muelle(n.alabeo, alab, n.gesto == Gesto::SACUDIR ? 60.0f : 10.0f, dt);
    muelle(n.cabezaYaw, hYaw, 40.0f, dt);
    // la cabeza descuenta el meneo del cuerpo: se queda quieta en el aire
    muelle(n.cabezaPitch, cabz - osc * 0.9f, (e == TORPOR || n.tCabezaLenta > 0.0f) ? 5.0f : 30.0f, dt);
    muelle(n.colaAbre, cola, 12.0f, dt);
    muelle(n.colaPitch, colaP, 25.0f, dt);
    muelle(n.ahuecado, ahu, n.gesto == Gesto::SACUDIR ? 40.0f : wAhu, dt);
    muelle(n.patas, pat, 9.0f, dt);
    muelle(n.alas, al, 25.0f, dt);
    muelle(n.pico, pico, 20.0f, dt);
    muelle(n.gorguera, gor, 8.0f, dt);
    // ---- aleteo ----
    float hzObj = aleteoBaseHz(E, a.macho);
    if (fly) {
        hzObj *= 1.0f + (P.factorAvance - 1.0f) * s;
        if (e == PERSECUCION || e == HUIDA || e == CAZA || e == CORTEJO) hzObj *= P.factorPersecucion;
    }
    n.hz += (hzObj - n.hz) * (1.0f - std::exp(-dt / 0.15f));
    n.faseAla += n.hz * dt;
    n.faseAla -= std::floor(n.faseAla);
    // Submuestreo sin aliasing: con menos de 1/4 de ciclo por cuadro la fase
    // es la real (camara lenta); con mas, medio ciclo +-0,11.
    const float q = n.hz * dt;
    n.pasoVisual = q < 0.25f ? q : 0.5f + 0.11f * std::sin(2.0f * PI_F * (q - std::floor(q)));
    n.faseVisual += n.pasoVisual;
    n.faseVisual -= std::floor(n.faseVisual);
    n.amplitud = P.amplitudGrados * (std::max)(0.0f, (std::min)(1.0f, n.alas.x));
    n.plano = P.planoCernido + (P.planoAvance - P.planoCernido) * s;
}

// ----------------------------------------------------------------------------
// LO QUE SE DIBUJA ESTE CUADRO
// ----------------------------------------------------------------------------
struct PoseDibujo {
    int malla = 0;                   // Pose a dibujar
    Mat34 G;                         // global: va a OpenGL (despues de trasladar y girar el yaw)
    Mat34 rot;                       // solo el giro de G (para llevar la luz al marco de la malla)
    Mat34 rel[N_PIEZAS];             // por pieza, relativa a G (identidad para el cuerpo)
    bool identidad[N_PIEZAS] = { true, true, true, true, true, true, true };
    bool ocultar[N_PIEZAS] = {};
    float gorguera = 0.0f;           // despliegue de la gorguera (0..1)
    float ahuecado = 1.0f;           // la escala radial que lleva G (plumaje)
    bool alasQueSeMueven = false;    // tarjetas de ala dibujadas en tiempo real
    float alfaBorron = 0.5f;
    // patas prestadas de la malla posada (despegue y aterrizaje)
    bool patasPrestadas = false;
    Mat34 relPatas;
    // estiramiento de ala (posado): lado (0 izq, 1 der) y cuanto
    int ladoEstira = -1;
    float estira = 0.0f;
};

// Prepara el dibujo de un ave con la malla `malla` (poseDe o la del aleteo
// alterno del generico). rigs: los de las 4 mallas de su especie.
inline void prepararDibujo(const Ave& a, const Especie& E, int malla, const Rig* rigs, bool alasPropias, PoseDibujo& D) {
    const Animacion& n = a.anim;
    const ParamAnim& P = E.anim;
    D = PoseDibujo();
    D.malla = malla;
    const Rig& R = rigs[malla];
    const float dp = n.cabeceo.x - P.cabeceoMalla[malla];
    const Mat34 giro = alabear(n.alabeo.x) * cabecear(dp);
    const Mat34 B = traslacion(0.0f, 0.0f, n.pico.x) * giro;
    auto radial = [&](int mm) { return (std::max)(0.8f, (std::min)(1.3f, n.ahuecado.x / (std::max)(0.5f, P.ahuecadoMalla[mm]))); };
    auto escalaDe = [&](float rr) { return escala(rr, rr, 1.0f + (rr - 1.0f) * 0.5f); };
    const float r = radial(malla);
    const float rz = 1.0f + (r - 1.0f) * 0.5f;
    const Mat34 S = escala(r, r, rz), Sinv = escala(1.0f / r, 1.0f / r, 1.0f / rz);
    D.G = B * S;
    D.ahuecado = r;
    D.rot = giro;
    // CABEZA: yaw sobre su eje arriba, cabeceo propio, y contra-alabeo (la
    // cabeza mantiene el horizonte al virar y al mecerse).
    {
        auto relCabeza = [&](int mm) {
            const float rr = radial(mm);
            const float th = (P.cabeceoMalla[mm] + P.cabezaMalla[mm]) * GRAD;
            const float arriba[3] = { 0.0f, std::cos(th), -std::sin(th) };
            const float frente[3] = { 0.0f, std::sin(th), std::cos(th) };
            const float dPitch = n.cabezaPitch.x - P.cabezaMalla[mm];
            const float roll = -n.alabeo.x * (vuela(a.estado) ? 0.85f : 0.5f);
            const Mat34 Rh = girarEje(arriba, n.cabezaYaw.x * 0.85f) * cabecear(dPitch) * girarEje(frente, roll);
            const Mat34 Si = escala(1.0f / rr, 1.0f / rr, 1.0f / (1.0f + (rr - 1.0f) * 0.5f));
            return Si * alrededor(rigs[mm].cuello, Rh * escala(rr, rr, rr));
        };
        D.rel[PZ_CABEZA] = relCabeza(malla);
        D.identidad[PZ_CABEZA] = false;
        // Cambio de malla reciente: la cabeza sale de donde estaba la de la malla
        // anterior (llevada al marco de esta) y llega a la suya con suavidad.
        // G_vieja = G_nueva * S^-1 * cabeceo(horneado nuevo - viejo) * S_vieja.
        if (n.mezclaPose < 1.0f && n.poseAnt < N_POSES && (int)n.poseAnt != malla) {
            const int mo = n.poseAnt;
            float po[3], pn[3], pv[3];
            relCabeza(mo).aplicar(rigs[mo].centroCabeza, po);
            (Sinv * cabecear(P.cabeceoMalla[malla] - P.cabeceoMalla[mo]) * escalaDe(radial(mo))).aplicar(po, pv);
            D.rel[PZ_CABEZA].aplicar(R.centroCabeza, pn);
            const float m = n.mezclaPose, w = 1.0f - m * m * (3.0f - 2.0f * m);
            D.rel[PZ_CABEZA] = traslacion((pv[0] - pn[0]) * w, (pv[1] - pn[1]) * w, (pv[2] - pn[2]) * w) * D.rel[PZ_CABEZA];
        }
    }
    // COLA: abre (ancho) y sube/baja sobre su raiz. La malla de cernido ya la trae abierta.
    {
        const float horneada = malla == P_ESTACIONARIO ? 1.0f : 0.0f;
        const float sx = R.colaDelTronco ? 1.0f + 0.35f * (std::max)(0.0f, n.colaAbre.x)
                                         : (1.0f + 0.8f * (std::max)(0.0f, n.colaAbre.x)) / (1.0f + 0.8f * horneada);
        D.rel[PZ_COLA] = Sinv * alrededor(R.colaRaiz, cabecear(-n.colaPitch.x) * escala(sx, 1.0f, 1.0f));
        D.identidad[PZ_COLA] = false;
    }
    // PATAS: se recogen hacia atras al volar.
    const float pat = (std::max)(0.0f, (std::min)(1.0f, n.patas.x));
    {
        const Mat34 L = alrededor(R.cadera, cabecear(-(1.0f - pat) * 70.0f) * escala(1.0f, 0.5f + 0.5f * pat, 0.5f + 0.5f * pat));
        D.rel[PZ_PATAS] = Sinv * L;
        D.identidad[PZ_PATAS] = false;
        if (malla != P_PERCHADO && malla != P_TORPOR && pat > 0.03f && R.n[PZ_PATAS] == 0 && rigs[P_PERCHADO].n[PZ_PATAS] > 0) {
            const Rig& Rp = rigs[P_PERCHADO];
            const Mat34 Lp = alrededor(Rp.cadera, cabecear(-(1.0f - pat) * 70.0f) * escala(1.0f, 0.5f + 0.5f * pat, 0.5f + 0.5f * pat));
            D.relPatas = Sinv * cabecear(P.cabeceoMalla[malla] - P.cabeceoMalla[P_PERCHADO]) * Lp;
            D.patasPrestadas = true;
        }
    }
    // ALAS
    const bool enVuelo = malla == P_ESTACIONARIO || malla == P_DIRECCIONAL;
    D.alasQueSeMueven = alasPropias && enVuelo && E.aleteo == Aleteo::BORRON;
    if (D.alasQueSeMueven) { D.ocultar[PZ_ALA_IZQ] = D.ocultar[PZ_ALA_DER] = true; D.alfaBorron = 0.30f; }
    if (n.gesto == Gesto::ESTIRAR_ALA && alasPropias && !enVuelo) {
        D.estira = envolvente(n.tGesto, n.durGesto);
        if (D.estira > 0.12f) { D.ladoEstira = n.ladoGesto > 0 ? 0 : 1; D.ocultar[PZ_ALA_IZQ + D.ladoEstira] = true; }
    }
    D.gorguera = (std::max)(0.0f, (std::min)(1.0f, n.gorguera.x));
    // Pieza quieta (cola en reposo, patas abajo al posarse): matriz identidad,
    // no se toca ni un vertice. Tolerancia: 1e-4 (0,06 mm en el ave entera).
    for (int pz = 0; pz < N_PIEZAS; ++pz) {
        if (D.identidad[pz]) continue;
        static const float I[12] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0 };
        float d = 0.0f;
        for (int k = 0; k < 12; ++k) d = (std::max)(d, std::fabs(D.rel[pz].m[k] - I[k]));
        if (d < 1e-4f) D.identidad[pz] = true;
    }
}

// ⭐ Las posiciones (y normales) de la malla posada, para el dibujo de cerca.
// pos: xyz por vertice de la sopa; nor (opcional): su normal. Coste MEDIDO
// (rt/micro.cpp, ver el informe): unos pocos us por ave: memcpy de la base,
// los vertices UNICOS de cada pieza movida en un bucle apretado y su copia a
// la sopa; la gorguera al final. De lejos no se llama: la malla va tal cual.
inline void posarMalla(const Malla& M, const Rig& R, const PoseDibujo& D, std::vector<float>& pos,
                       std::vector<float>* nor, std::vector<float>& tmp) {
    const size_t nv = M.triangulos() * 3;
    pos.assign(R.base.begin(), R.base.end());
    if (nor) {
        if (M.n.size() == nv * 3) nor->assign(M.n.begin(), M.n.end());
        else nor = nullptr;
    }
    tmp.resize(R.uni.size());
    for (int pz = 0; pz < N_PIEZAS; ++pz) {
        if (D.identidad[pz] || R.inicioUni[pz] == R.inicioUni[pz + 1]) continue;
        // la matriz en locales y punteros __restrict: sin ellos el compilador
        // relee la matriz tras cada escritura (aliasing) y cuesta 3-5 veces mas
        const float* mm = D.rel[pz].m;
        const float m0 = mm[0], m1 = mm[1], m2 = mm[2], m3 = mm[3], m4 = mm[4], m5 = mm[5];
        const float m6 = mm[6], m7 = mm[7], m8 = mm[8], m9 = mm[9], m10 = mm[10], m11 = mm[11];
        const float* __restrict uv = R.uni.data();
        const float* __restrict up = R.uniPeso.data();
        float* __restrict tp = tmp.data();
        for (uint32_t u = R.inicioUni[pz]; u < R.inicioUni[pz + 1]; ++u) {
            const float x = uv[u * 3], y = uv[u * 3 + 1], z = uv[u * 3 + 2], w = up[u];
            tp[u * 3]     = x + (m0 * x + m1 * y + m2 * z + m3 - x) * w;
            tp[u * 3 + 1] = y + (m4 * x + m5 * y + m6 * z + m7 - y) * w;
            tp[u * 3 + 2] = z + (m8 * x + m9 * y + m10 * z + m11 - z) * w;
        }
        float* __restrict ps = pos.data();
        const uint32_t* __restrict ms = R.movSopa.data();
        const uint32_t* __restrict mu = R.movUnico.data();
        for (uint32_t k = R.inicioSopa[pz]; k < R.inicioSopa[pz + 1]; ++k) {
            const size_t iv = ms[k], u = mu[k];
            ps[iv * 3] = tp[u * 3]; ps[iv * 3 + 1] = tp[u * 3 + 1]; ps[iv * 3 + 2] = tp[u * 3 + 2];
        }
        if (nor) {
            float* __restrict nr = nor->data();
            for (uint32_t k = R.inicioSopa[pz]; k < R.inicioSopa[pz + 1]; ++k) {
                const size_t iv = ms[k];
                const float w = up[mu[k]];
                const float x = nr[iv * 3], y = nr[iv * 3 + 1], z = nr[iv * 3 + 2];
                nr[iv * 3]     = x + (m0 * x + m1 * y + m2 * z - x) * w;
                nr[iv * 3 + 1] = y + (m4 * x + m5 * y + m6 * z - y) * w;
                nr[iv * 3 + 2] = z + (m8 * x + m9 * y + m10 * z - z) * w;
            }
        }
    }
    if (D.gorguera > 0.0f)
        for (size_t k = 0; k < R.gorgSopa.size(); ++k) {
            const size_t iv = R.gorgSopa[k];
            const float wg = R.gorgPeso[k] * D.gorguera;
            pos[iv * 3] *= 1.0f + 0.4f * wg;
            pos[iv * 3 + 1] -= wg * 0.004f;
        }
}

// Los angulos del ala en una fase (ciclos): golpe (phi), elevacion (theta) y
// el factor de giro del ala sobre su eje (sin de la fase).
// out: 4 vertices x,y,z,u,v en el marco LOCAL de G (lo que se manda dentro
// de la matriz global). lado 0 = +X. phiG/thetaG en grados; plano en grados
// sobre la horizontal; ataque en grados.
inline void cartaEnPose(const Rig& R, const CartaAla& C, const PoseDibujo& D, int lado,
                        float phiG, float thetaG, float planoG, float ataqueG, float girando, float* out) {
    const float sg = lado == 0 ? 1.0f : -1.0f;
    const float b = planoG * GRAD;
    const float Lx[3] = { sg, 0.0f, 0.0f };
    const float F[3] = { 0.0f, -std::sin(b), std::cos(b) };
    const float N[3] = { 0.0f, std::cos(b), std::sin(b) };
    const float ph = phiG * GRAD, th = thetaG * GRAD;
    float Sp[3], Tp[3];
    for (int e = 0; e < 3; ++e) {
        Sp[e] = std::cos(th) * (std::cos(ph) * Lx[e] + std::sin(ph) * F[e]) + std::sin(th) * N[e];
        Tp[e] = -std::sin(ph) * Lx[e] + std::cos(ph) * F[e];
    }
    const float ca = std::cos(ataqueG * GRAD), sa = std::sin(ataqueG * GRAD);
    float Cp[3];
    for (int e = 0; e < 3; ++e) Cp[e] = girando * Tp[e] * ca - N[e] * sa;
    // ortogonal a Sp
    const float d = Cp[0] * Sp[0] + Cp[1] * Sp[1] + Cp[2] * Sp[2];
    for (int e = 0; e < 3; ++e) Cp[e] -= d * Sp[e];
    const float l = std::sqrt(Cp[0] * Cp[0] + Cp[1] * Cp[1] + Cp[2] * Cp[2]) + 1e-6f;
    for (int e = 0; e < 3; ++e) Cp[e] /= l;
    // Del marco del yaw al local de G: G^-1 = S^-1 * giro^-1 (sin la traslacion,
    // que se cancela con la del hombro). El hombro va en el marco de la malla.
    const Mat34& Rg = D.rot;
    float Sl[3], Cl[3];
    for (int e = 0; e < 3; ++e) {   // giro^-1 = traspuesta
        Sl[e] = Rg.m[e] * Sp[0] + Rg.m[4 + e] * Sp[1] + Rg.m[8 + e] * Sp[2];
        Cl[e] = Rg.m[e] * Cp[0] + Rg.m[4 + e] * Cp[1] + Rg.m[8 + e] * Cp[2];
    }
    const float sx = 1.0f / (std::max)(0.5f, D.ahuecado);   // el ala no se esponja
    const float* H = R.hombro[lado];
    for (int q = 0; q < 4; ++q) {
        float* o = out + q * 5;
        for (int e = 0; e < 3; ++e) o[e] = H[e] + (Sl[e] * C.a[q] + Cl[e] * C.b[q]) * sx;
        o[3] = C.u[q]; o[4] = C.v[q];
    }
}

// El ala que bate, en la fase `ciclos`.
inline void alaQueBate(const Ave& a, const Especie& E, const Rig& R, const CartaAla& C, const PoseDibujo& D,
                       int lado, float ciclos, float* out) {
    const Animacion& n = a.anim;
    const float ph = 2.0f * PI_F * ciclos;
    const float phi = 0.5f * n.amplitud * std::cos(ph);
    const float theta = E.anim.ochoGrados * std::sin(2.0f * ph) * (std::min)(1.0f, n.alas.x);
    cartaEnPose(R, C, D, lado, phi, theta, n.plano, E.anim.ataqueGrados, std::sin(ph), out);
}

// El ala estirada (posado): hacia atras y abajo, de plegada a abierta.
inline void alaEstirada(const Rig& R, const CartaAla& C, const PoseDibujo& D, int lado, float* out) {
    const float e = D.estira;
    cartaEnPose(R, C, D, lado, -95.0f + 50.0f * e, -5.0f - 35.0f * e, 0.0f, 80.0f, 0.0f, out);
}

// ----------------------------------------------------------------------------
// ⭐ EL SONIDO DE CADA AVE (puro: lo usa el juego y los tests)
// ----------------------------------------------------------------------------
// Distancias de audicion (bloques; 1 bloque = 0,6 m). Son pajaros de 9 cm:
// el zumbido es lo primero que nota el jugador, pero solo muy cerca. ESTIMADO.
constexpr float OIDO_ZUMBIDO_REF = 1.0f, OIDO_ZUMBIDO_MAX = 6.0f;    // ~3,6 m
constexpr float OIDO_LLAMADA_REF = 1.5f, OIDO_LLAMADA_MAX = 12.0f;   // ~7 m

struct Oyente {
    float x = 0, y = 0, z = 0;          // la oreja (bloques)
    float vx = 0, vy = 0, vz = 0;       // bloques/s
    float derX = 1, derY = 0, derZ = 0; // vector a la derecha (unitario)
};

// Volumen del zumbido segun lo que hace (ESTIMADO): mas fuerte al acelerar.
inline float factorZumbido(Estado e) {
    switch (e) {
        case ESTACIONARIO: case RETROCESO: case BANO: return 1.0f;
        case DIRECCIONAL: return 0.8f;
        case PERSECUCION: case HUIDA: case CAZA: return 1.15f;
        case CORTEJO: return 1.25f;
        default: return 0.0f;
    }
}

// Elige los zumbidos que suenan: los MAX mas fuertes al oido. Devuelve cuantos.
// out[i].timbre lleva la CLAVE (especie*2 + macho): el juego la traduce a su
// indice en la capa de audio.
inline int planificarZumbidos(const std::vector<Ave>& aves, const Oyente& o, Audio::ObjetivoZumbido* out, int max) {
    // ⭐ SIN TOPE DE AVES (2026-12-20): el huevo ya no limita cuantas hay, asi
    // que no se guardan todas las candidatas en un arreglo fijo (antes
    // MAX_VIVOS*4: las de mas se ignoraban aunque sonaran mas fuerte). Se
    // guardan solo las K mas fuertes por insercion: O(n*K), K <= 16.
    struct Cand { Audio::ObjetivoZumbido z; float g; };
    constexpr int K_MAX = 16;
    if (max > K_MAX) max = K_MAX;
    if (max <= 0) return 0;
    Cand c[K_MAX];
    int nc = 0;
    auto mejor = [](const Cand& p, const Cand& q) { return p.g > q.g || (p.g == q.g && p.z.ave < q.z.ave); };
    for (const Ave& a : aves) {
        if (!a.vivo || a.ident == 0) continue;
        const float dx = a.x - o.x, dy = a.y - o.y, dz = a.z - o.z;
        const float d = std::sqrt(dx * dx + dy * dy + dz * dz);
        const float g = Audio::atenuacion(d, OIDO_ZUMBIDO_REF, OIDO_ZUMBIDO_MAX) * factorZumbido(a.estado) *
                        (std::max)(0.0f, (std::min)(1.0f, a.anim.alas.x));
        if (g < 0.002f) continue;
        Cand nuevo;
        nuevo.g = g;
        nuevo.z.ave = a.ident;
        // Lleno y no supera a la mas debil: fuera, sin calcular paneo ni Doppler.
        if (nc == max && !mejor(nuevo, c[nc - 1])) continue;
        Audio::ObjetivoZumbido& z = nuevo.z;
        z.ave = a.ident;
        z.timbre = (int)a.especie * 2 + (a.macho ? 1 : 0);
        const float inv = d > 1e-4f ? 1.0f / d : 0.0f;
        const float lado = (dx * o.derX + dy * o.derY + dz * o.derZ) * inv;
        Audio::paneo(lado, g, z.gananciaL, z.gananciaR);
        // Doppler: la velocidad con que se acerca (m/s)
        const float acerca = -((a.vx - o.vx) * dx + (a.vy - o.vy) * dy + (a.vz - o.vz) * dz) * inv * LADO_BLOQUE_M;
        z.hz = (std::max)(10.0f, a.anim.hz) * Audio::doppler(acerca);
        // Insercion ordenada (de mas fuerte a mas debil) en c[0..nc)
        int i = nc < max ? nc++ : nc - 1;
        while (i > 0 && mejor(nuevo, c[i - 1])) { c[i] = c[i - 1]; --i; }
        c[i] = nuevo;
    }
    for (int i = 0; i < nc; ++i) out[i] = c[i].z;
    return nc;
}

// Ganancias de una llamada de esta ave (false si no se oye).
inline bool gananciaLlamada(const Ave& a, const Oyente& o, float& gL, float& gR) {
    const float dx = a.x - o.x, dy = a.y - o.y, dz = a.z - o.z;
    const float d = std::sqrt(dx * dx + dy * dy + dz * dz);
    const float g = Audio::atenuacion(d, OIDO_LLAMADA_REF, OIDO_LLAMADA_MAX);
    if (g < 0.003f) { gL = gR = 0.0f; return false; }
    const float lado = d > 1e-4f ? (dx * o.derX + dy * o.derY + dz * o.derZ) / d : 0.0f;
    Audio::paneo(lado, g, gL, gR);
    return true;
}

} // namespace Colibries
