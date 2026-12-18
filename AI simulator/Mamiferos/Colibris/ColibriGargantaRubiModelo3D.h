#pragma once
// ============================================================================
// ⭐ COLIBRI GARGANTA RUBI (Archilochus colubris) -- MODELO 3D
// ============================================================================
// PEDIDO (2026-12-15): "quiero que implementes un nuevo mob: [ficha del
// colibri garganta rubi] y con este texture map".
//
// La traduccion a malla de 27_COLIBRI_GARGANTA_RUBI_ANATOMIA.json. Header
// AUTOCONTENIDO (solo <vector>, <cmath>, <cstdio>): GENERA las mallas por
// postura, en METROS, con la UV del atlas que arma
// tools/colibri/ConstruirGargantaRubi.ps1 a partir de la lamina del usuario.
// tools/colibri/exportar_garganta_rubi.cpp las escribe como OBJ en
// resourcepacks/Modelos/Animales/ColibriGargantaRubi/, que es lo que carga el
// juego (como el colibri generico); tests/test_colibri_especies.cpp comprueba
// que los OBJ del disco son los que genera este archivo.
//
// EJES: +Y arriba, +Z hacia la punta del pico, +X = Y x Z (el lado IZQUIERDO
// del ave; el generico lo llama "derecha", pero con ejes diestros es la
// izquierda: solo importa para no espejar la lamina). Origen: centro del
// tronco. 1 bloque = 0,60 m: el ave real mide ~0,15 bloques (escala REAL, la
// misma que usa el generico; ver la nota de escala en 27_).
//
// CAPAS DE DIBUJO (grupos del OBJ):
//   "opaco"   tronco, cabeza, pico. Prueba de alfa 0,5 (el atlas es opaco ahi).
//   "tarjeta" alas plegadas, cola abierta, patas: doble cara + prueba de alfa.
//   "borron"  el abanico de cada ala en vuelo: mezcla alfa, sin escribir Z.
// ATRIBUTOS EXTRA por vertice (extension "v x y z a b" del OBJ, que el
// cargador del generico ignora):
//   a = peso de GORGUERA (0..1): donde el macho tiene la gorguera iridiscente.
//   b = peso de DORSO (0..1): el verde metalico de corona, nuca y espalda.
// ============================================================================

#include <cmath>
#include <cstdio>
#include <cstdint>
#include <vector>
#include "ColibriGargantaRubiAtlas.h"

namespace Fauna {
namespace ColibriGargantaRubi {

constexpr float LADO_BLOQUE_M = 0.60f;
constexpr float CM = 0.01f;
constexpr float PI = 3.14159265358979f;

// ============================================================================
// MEDIDAS (27_COLIBRI_GARGANTA_RUBI_ANATOMIA.json; confianza alli)
// ============================================================================
namespace Medidas {
    // MEDIDO (ficha del usuario; Cornell/ADW via Wikipedia): 7-9,5 cm, 2-6 g.
    constexpr float LARGO_MIN_M = 0.070f, LARGO_MAX_M = 0.095f;
    constexpr float MASA_MIN_KG = 0.002f, MASA_MAX_KG = 0.006f;
    // MEDIDO: 55-75 aletazos por segundo (ficha del usuario).
    constexpr float ALETEO_MIN_HZ = 55.0f, ALETEO_MAX_HZ = 75.0f;
    // Pico: hasta 2 cm (MEDIDO); culmen expuesto de hembra ~18,5 mm (MEDIDO,
    // NABB); el del macho es mas corto (DERIVADO de la razon de alas 0,87).
    constexpr float PICO_LARGO_M = 1.60f * CM;            // macho (ESTIMADO dentro de lo medido)
    constexpr float PICO_CURVATURA_M = 0.10f * CM;        // "ligeramente curvado" (INFERIDO: flecha de 1 mm)
    // Cuerda alar: hembra ~45 mm (MEDIDO, NABB); macho = 0,87 x hembra (MEDIDO,
    // razon de medias) ~39 mm. El modelo base usa 41 mm y la hembra se escala.
    constexpr float ALA_M = 4.10f * CM;
    // Cola: ~27-28 mm desde la insercion (MEDIDO, NABB).
    constexpr float COLA_M = 2.70f * CM;
    // Tronco (ESTIMADO): elipsoide con volumen ~ masa (densidad ~1 con plumas).
    constexpr float TRONCO_SX = 0.74f * CM, TRONCO_SY = 0.84f * CM;
    constexpr float CABEZA_SX = 0.56f * CM, CABEZA_SY = 0.58f * CM, CABEZA_SZ = 0.62f * CM;
    constexpr float CABEZA_Y = 0.42f * CM, CABEZA_Z = 1.95f * CM;
    constexpr float PATA_M = 0.55f * CM;                  // dedo medio ~0,6 cm (MEDIDO)
    // Nido: "del tamano de un dedal grande" (MEDIDO cualitativo); ~4,5 cm de
    // diametro y ~3 cm de alto por fuera (INFERIDO de Cornell: "about 2 inches").
    constexpr float NIDO_DIAMETRO_M = 4.5f * CM, NIDO_ALTO_M = 3.0f * CM;
    // Huevo: 12,9 x 8,5 mm, blanco, 2 por puesta (MEDIDO, Cornell via Wikipedia).
    constexpr float HUEVO_LARGO_M = 1.29f * CM, HUEVO_ANCHO_M = 0.85f * CM;
}

// ============================================================================
// POSTURAS
// ============================================================================
enum class Postura : std::uint8_t { PERCHADO = 0, VUELO_ESTACIONARIO, VUELO_DIRECCIONAL, TORPOR, CUENTA };
inline const char* nombreArchivo(Postura p) {
    switch (p) {
        case Postura::PERCHADO:           return "garganta_rubi_perchado.obj";
        case Postura::VUELO_ESTACIONARIO: return "garganta_rubi_vuelo_estacionario.obj";
        case Postura::VUELO_DIRECCIONAL:  return "garganta_rubi_vuelo_direccional.obj";
        case Postura::TORPOR:             return "garganta_rubi_torpor.obj";
        default:                          return "";
    }
}
constexpr const char* ARCHIVO_NIDO = "garganta_rubi_nido.obj";

struct Pose {
    float cabeceo;        // grados, morro arriba > 0 (ESTIMADO, de fotos y video)
    float cabezaArriba;   // grados que la cabeza mira por encima del tronco
    bool  alasPlegadas, colaAbierta, patas;
    float ahuecado;       // plumaje esponjado (torpor)
    float planoGolpe;     // grados del plano del golpe sobre la horizontal del MUNDO
};
inline Pose poseDe(Postura p) {
    switch (p) {
        // Posado: el cuerpo ~34 grados morro arriba, alas plegadas sin llegar a
        // la punta de la cola (MEDIDO cualitativo, ficha del usuario).
        case Postura::PERCHADO:           return { 34.0f, -12.0f, true,  false, true,  1.00f, 0.0f };
        // Estacionario: cuerpo ~40 grados, cola abierta, golpe casi horizontal
        // (INFERIDO de Trochilidae: plano del golpe horizontal en el cernido).
        case Postura::VUELO_ESTACIONARIO: return { 40.0f, -30.0f, false, true,  false, 1.00f, 0.0f };
        // Avance: cuerpo casi horizontal y el golpe inclinado (ESTIMADO).
        case Postura::VUELO_DIRECCIONAL:  return {  8.0f,  -6.0f, false, false, false, 1.00f, 55.0f };
        // Torpor: esponjado, pico arriba (INFERIDO, 20_COLIBRI_BIOLOGIA.json).
        case Postura::TORPOR:             return { 30.0f,  35.0f, true,  false, true,  1.12f, 0.0f };
        default:                          return { 0, 0, true, false, true, 1.0f, 0.0f };
    }
}

// ============================================================================
// LA MALLA
// ============================================================================
enum Pase : std::uint8_t { OPACO = 0, TARJETA = 1, BORRON = 2 };
struct Vert { float p[3]; float uv[2]; float n[3]; float wGorguera, wDorso; };
struct Tri { Vert v[3]; Pase pase; };

// px de la lamina (fuente 2048) -> UV del atlas, con v hacia ARRIBA (OBJ).
// Se acota a la isla: un punto fuera (la coronilla, la nuca) leeria la isla
// vecina del atlas (lo vigila tests/test_colibri_especies.cpp).
inline void uvDe(const AtlasGenerado::Isla& is, float sx, float sy, float& u, float& v) {
    sx = sx < is.srcX0 ? is.srcX0 : (sx > is.srcX1 ? is.srcX1 : sx);
    sy = sy < is.srcY0 ? is.srcY0 : (sy > is.srcY1 ? is.srcY1 : sy);
    const float ax = is.ax + (sx - is.srcX0) * is.escala;
    const float ay = is.ay + (sy - is.srcY0) * is.escala;
    u = ax / (float)AtlasGenerado::LADO_PX;
    v = 1.0f - ay / (float)AtlasGenerado::LADO_PX;
}

namespace detalle {
inline float clampf(float x, float a, float b) { return x < a ? a : (x > b ? b : x); }
inline float suave(float a, float b, float x) {          // smoothstep
    float t = clampf((x - a) / (b - a), 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t);
}
inline void normaliza(float* v) {
    const float l = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (l > 1e-9f) { v[0] /= l; v[1] /= l; v[2] /= l; }
}
inline float lerp(float a, float b, float t) { return a + (b - a) * t; }
// Interpolacion lineal a trozos: xs crecientes.
inline float tramos(const float* xs, const float* ys, int n, float x) {
    if (x <= xs[0]) return ys[0];
    for (int i = 1; i < n; ++i) if (x <= xs[i]) return lerp(ys[i - 1], ys[i], (x - xs[i - 1]) / (xs[i] - xs[i - 1]));
    return ys[n - 1];
}
// Semiancho (px de la fuente) de la isla del cuerpo en la columna sx.
inline float semianchoCuerpo(float sx) {
    using namespace AtlasGenerado;
    const float k = (sx - CUERPO.srcX0) / CUERPO_PERFIL_PASO - 0.5f;
    int i = (int)std::floor(k); float f = k - (float)i;
    if (i < 0) { i = 0; f = 0; }
    if (i >= CUERPO_PERFIL_N - 1) { i = CUERPO_PERFIL_N - 2; f = 1; }
    return lerp(CUERPO_PERFIL[i], CUERPO_PERFIL[i + 1], f);
}

// ---- transformaciones de la pose: giro sobre X (cabeceo) alrededor de un punto
struct GiroX { float c, s, py, pz; };
inline GiroX giroX(float grados, float py = 0, float pz = 0) {
    const float a = grados * PI / 180.0f; return { std::cos(a), std::sin(a), py, pz };
}
// Morro arriba con angulo positivo: (y,z) -> z sube.
inline void aplica(const GiroX& g, float* p, bool esNormal) {
    float y = p[1] - (esNormal ? 0 : g.py), z = p[2] - (esNormal ? 0 : g.pz);
    const float ny = y * g.c + z * g.s, nz = -y * g.s + z * g.c;
    p[1] = ny + (esNormal ? 0 : g.py); p[2] = nz + (esNormal ? 0 : g.pz);
}
inline void aplica(const GiroX& g, Tri& t) { for (auto& v : t.v) { aplica(g, v.p, false); aplica(g, v.n, true); } }
} // namespace detalle

// ----------------------------------------------------------------------------
// TRONCO (+ cola plegada): un "loft" de elipses a lo largo de Z.
// ----------------------------------------------------------------------------
// La isla del cuerpo de la lamina es el cuerpo DESDOBLADO: a la izquierda la
// vista dorsal (cola en x~50, cuello en x~990) y a la derecha la ventral
// (cuello en x~1010, cola en x~2000), simetricas respecto a la linea media.
// Cada anillo del loft tiene una z; de esa z sale la columna de la lamina por
// tramos (hitos MEDIDOS a ojo en la lamina) y el angulo alrededor del cuerpo
// recorre el semiancho de la isla de la linea media al borde.
namespace Tronco {
    // z (cm) de los hitos: punta de la cola plegada, base de la cola, mitad
    // del tronco, hombro, cuello.
    constexpr int NH = 5;
    constexpr float Z_HITO[NH]        = { -4.30f, -1.95f, -0.40f, 0.95f, 1.55f };
    constexpr float X_DORSAL_PX[NH]   = {  58.0f, 330.0f, 620.0f, 905.0f, 985.0f };
    constexpr float X_VENTRAL_PX[NH]  = { 1990.0f, 1735.0f, 1450.0f, 1110.0f, 1015.0f };
    // Seccion (cm): semiejes y altura del centro.
    constexpr int NS = 9;
    constexpr float Z_SEC[NS]  = { -4.30f, -3.40f, -2.40f, -1.70f, -1.10f, -0.30f, 0.55f, 1.10f, 1.55f };
    // La cola plegada: rectrices apiladas, ~2-3 mm de grueso (ESTIMADO).
    constexpr float SX_SEC[NS] = {  0.30f,  0.36f,  0.34f,  0.42f,  0.62f,  0.74f, 0.76f, 0.62f, 0.44f };
    constexpr float SY_SEC[NS] = {  0.07f,  0.11f,  0.15f,  0.30f,  0.62f,  0.84f, 0.84f, 0.70f, 0.48f };
    constexpr float CY_SEC[NS] = {  0.12f,  0.12f,  0.10f,  0.05f,  0.00f,  0.00f, 0.02f, 0.15f, 0.34f };
    constexpr int SEGMENTOS = 16;   // multiplo de 4: hay vertice justo en los flancos (costura dorsal/ventral)
}

inline void generarTronco(std::vector<Tri>& out, float zIni, float ahuecado) {
    using namespace detalle; using namespace Tronco;
    // Anillos: los hitos de seccion desde zIni, con un anillo intermedio en cada tramo.
    std::vector<float> zs;
    for (int i = 0; i < NS; ++i) {
        if (Z_SEC[i] < zIni - 1e-4f) continue;
        if (!zs.empty()) zs.push_back(0.5f * (zs.back() + Z_SEC[i]));
        else if (zIni > Z_SEC[0] + 1e-4f && i > 0) { zs.push_back(zIni); zs.push_back(0.5f * (zIni + Z_SEC[i])); }
        zs.push_back(Z_SEC[i]);
    }
    const int nA = (int)zs.size();
    auto seccion = [&](float z, float& sx, float& sy, float& cy) {
        sx = tramos(Z_SEC, SX_SEC, NS, z) * ahuecado; sy = tramos(Z_SEC, SY_SEC, NS, z) * ahuecado; cy = tramos(Z_SEC, CY_SEC, NS, z);
    };
    auto vertice = [&](float z, int k, bool dorsalTri, Vert& v) {
        float sx, sy, cy; seccion(z, sx, sy, cy);
        const float th = 2.0f * PI * (float)k / (float)SEGMENTOS;     // 0 = lomo
        const float s = std::sin(th), c = std::cos(th);
        v.p[0] = sx * s * CM; v.p[1] = (cy + sy * c) * CM; v.p[2] = z * CM;
        v.n[0] = s / (sx > 1e-3f ? sx : 1e-3f); v.n[1] = c / (sy > 1e-3f ? sy : 1e-3f); v.n[2] = 0.0f; normaliza(v.n);
        // UV: medio cuerpo dorsal o ventral segun el triangulo (sin costuras cruzadas).
        float ang = std::acos(clampf(c, -1.0f, 1.0f));                // 0 lomo .. PI vientre
        const float lado = s >= 0 ? 1.0f : -1.0f;                      // +X (izquierda) -> arriba en la lamina
        float sxp, frac;
        if (dorsalTri) { sxp = tramos(Z_HITO, X_DORSAL_PX, NH, z); frac = ang / (0.5f * PI); }
        else {
            // la vista ventral va con la cola a la derecha: x decrece con z
            const float zz[NH] = { Z_HITO[0], Z_HITO[1], Z_HITO[2], Z_HITO[3], Z_HITO[4] };
            sxp = tramos(zz, X_VENTRAL_PX, NH, z); frac = (PI - ang) / (0.5f * PI);
        }
        frac = clampf(frac, 0.0f, 1.0f);
        const float sy_px = AtlasGenerado::CUERPO_LINEA_MEDIA_Y - lado * frac * 0.95f * semianchoCuerpo(sxp);
        uvDe(AtlasGenerado::CUERPO, sxp, sy_px, v.uv[0], v.uv[1]);
        // Iridiscencia: dorso verde en la mitad de arriba (no en la cola);
        // gorguera en la garganta (vientre junto al cuello).
        v.wDorso = suave(0.05f, 0.45f, c) * suave(-2.2f, -1.4f, z);
        v.wGorguera = suave(-0.2f, -0.6f, c) * suave(0.85f, 1.35f, z);
    };
    for (int a = 0; a + 1 < nA; ++a) {
        for (int k = 0; k < SEGMENTOS; ++k) {
            const float thm = 2.0f * PI * ((float)k + 0.5f) / (float)SEGMENTOS;
            const bool dorsal = std::cos(thm) >= 0.0f;
            Vert v00, v01, v10, v11;
            vertice(zs[a], k, dorsal, v00); vertice(zs[a], k + 1, dorsal, v01);
            vertice(zs[a + 1], k, dorsal, v10); vertice(zs[a + 1], k + 1, dorsal, v11);
            // caras hacia afuera (CCW visto desde fuera)
            out.push_back({ { v00, v11, v10 }, OPACO });
            out.push_back({ { v00, v01, v11 }, OPACO });
        }
    }
    // Tapas: punta de la cola (o rabadilla si la cola va abierta) y cuello.
    for (int extremo = 0; extremo < 2; ++extremo) {
        const float z = extremo == 0 ? zs.front() : zs.back();
        float sx, sy, cy; seccion(z, sx, sy, cy);
        for (int k = 0; k < SEGMENTOS; ++k) {
            const float thm = 2.0f * PI * ((float)k + 0.5f) / (float)SEGMENTOS;
            const bool dorsal = std::cos(thm) >= 0.0f;
            Vert a, b, c; vertice(z, k, dorsal, a); vertice(z, k + 1, dorsal, b);
            c = a; c.p[0] = 0; c.p[1] = cy * CM;
            c.n[0] = 0; c.n[1] = 0; c.n[2] = extremo == 0 ? -1.0f : 1.0f;
            // centro de la tapa: el punto de la linea media de la lamina
            const float sxp = extremo == 0 ? detalle::tramos(Z_HITO, X_DORSAL_PX, NH, z) : detalle::tramos(Z_HITO, X_DORSAL_PX, NH, z);
            uvDe(AtlasGenerado::CUERPO, sxp, AtlasGenerado::CUERPO_LINEA_MEDIA_Y, c.uv[0], c.uv[1]);
            if (extremo == 0) out.push_back({ { a, c, b }, OPACO });
            else              out.push_back({ { a, b, c }, OPACO });
        }
    }
}

// ----------------------------------------------------------------------------
// CABEZA: elipsoide con la lamina proyectada en longitud/latitud.
// ----------------------------------------------------------------------------
// La isla de la cabeza es la cara vista de frente y desdoblada (mariposa): el
// centro (x 590) es el frente, los ojos estan en x 387 y 792, y = 335
// (MEDIDO en la lamina). Con los ojos a +-65 grados de longitud (INFERIDO: ojos
// laterales algo adelantados, como en Trochilidae) salen 3,11 px por grado; los
// bordes de la isla (-500/+502 px, MEDIDO) son la nuca (+-160 grados). La gorguera baja
// hasta y 665: latitud -90.
namespace Cabeza {
    constexpr float CENTRO_X_PX = 590.5f;
    constexpr float OJO_Y_PX = 335.0f, OJO_LAT = 8.0f;
    constexpr float PX_POR_GRADO = 3.11f;
    constexpr float LON_MAX = 160.0f;
    constexpr int MERIDIANOS = 16, PARALELOS = 10;
}
inline void generarCabeza(std::vector<Tri>& out, float cy, float cz, float ahuecado) {
    using namespace detalle; using namespace Cabeza;
    const float sx = Medidas::CABEZA_SX * ahuecado, sy = Medidas::CABEZA_SY * ahuecado, sz = Medidas::CABEZA_SZ;
    auto vert = [&](int i, int j, float lonRef, Vert& v) {
        const float lat = -90.0f + 180.0f * (float)i / (float)PARALELOS;
        float lon = -180.0f + 360.0f * (float)j / (float)MERIDIANOS;
        const float la = lat * PI / 180.0f, lo = lon * PI / 180.0f;
        const float dx = std::cos(la) * std::sin(lo), dy = std::sin(la), dz = std::cos(la) * std::cos(lo);
        v.p[0] = sx * dx; v.p[1] = cy + sy * dy; v.p[2] = cz + sz * dz;
        v.n[0] = dx / sx; v.n[1] = dy / sy; v.n[2] = dz / sz; normaliza(v.n);
        // la nuca: el triangulo decide el lado de la costura
        if (lonRef > 0 && lon < -90.0f) lon += 360.0f;
        if (lonRef < 0 && lon > 90.0f) lon -= 360.0f;
        const float lonC = clampf(lon, -LON_MAX, LON_MAX);
        const float px = CENTRO_X_PX + lonC * PX_POR_GRADO;
        const float py = OJO_Y_PX - (lat - OJO_LAT) * PX_POR_GRADO;
        uvDe(AtlasGenerado::CABEZA, px, py, v.uv[0], v.uv[1]);
        const float alon = std::fabs(lon);
        v.wGorguera = suave(6.0f, -12.0f, lat) * (1.0f - suave(95.0f, 130.0f, alon));
        v.wDorso = std::fmax(suave(18.0f, 40.0f, lat), suave(110.0f, 150.0f, alon) * suave(-30.0f, 0.0f, lat));
    };
    for (int i = 0; i < PARALELOS; ++i)
        for (int j = 0; j < MERIDIANOS; ++j) {
            const float lonRef = -180.0f + 360.0f * ((float)j + 0.5f) / (float)MERIDIANOS;
            Vert a, b, c, d;
            vert(i, j, lonRef, a); vert(i, j + 1, lonRef, b); vert(i + 1, j, lonRef, c); vert(i + 1, j + 1, lonRef, d);
            if (i > 0)             out.push_back({ { a, b, d }, OPACO });
            if (i + 1 < PARALELOS) out.push_back({ { a, d, c }, OPACO });
        }
}

// ----------------------------------------------------------------------------
// PICO: cono fino, ligeramente curvado hacia abajo (ficha del usuario).
// ----------------------------------------------------------------------------
// Isla del pico: punta en x~1262, base de la ranfoteca en x~1740, linea media
// y~260, semialto en la base ~38 px (MEDIDO en la lamina).
namespace Pico {
    constexpr float PUNTA_X_PX = 1262.0f, BASE_X_PX = 1740.0f, MEDIA_Y_PX = 260.0f, SEMIALTO_BASE_PX = 36.0f;
    constexpr int ANILLOS = 6, LADOS = 6;
    constexpr float RADIO_BASE_M = 0.11f * CM, RADIO_PUNTA_M = 0.012f * CM;
}
inline void generarPico(std::vector<Tri>& out, float by, float bz) {
    using namespace detalle; using namespace Pico;
    auto punto = [&](int i, int k, Vert& v) {
        const float s = (float)i / (float)ANILLOS;                       // 0 base .. 1 punta
        const float r = lerp(RADIO_BASE_M, RADIO_PUNTA_M, std::pow(s, 0.8f));
        const float flecha = -Medidas::PICO_CURVATURA_M * 4.0f * s * s;  // curva suave hacia abajo
        const float th = 2.0f * PI * (float)k / (float)LADOS;
        v.p[0] = r * std::sin(th); v.p[1] = by + flecha + r * 0.85f * std::cos(th); v.p[2] = bz + Medidas::PICO_LARGO_M * s;
        v.n[0] = std::sin(th); v.n[1] = std::cos(th); v.n[2] = 0.08f; normaliza(v.n);
        const float px = lerp(BASE_X_PX, PUNTA_X_PX, s);
        const float py = MEDIA_Y_PX + std::sin(th) * lerp(SEMIALTO_BASE_PX, 4.0f, s) * 0.8f;
        uvDe(AtlasGenerado::PICO, px, py, v.uv[0], v.uv[1]);
        v.wGorguera = 0; v.wDorso = 0;
    };
    for (int i = 0; i < ANILLOS; ++i)
        for (int k = 0; k < LADOS; ++k) {
            Vert a, b, c, d; punto(i, k, a); punto(i, k + 1, b); punto(i + 1, k, c); punto(i + 1, k + 1, d);
            out.push_back({ { a, d, c }, OPACO });
            if (i + 1 < ANILLOS) out.push_back({ { a, b, d }, OPACO });
            else                 out.push_back({ { a, b, d }, OPACO });
        }
}

// ----------------------------------------------------------------------------
// TARJETAS (alas, cola, patas, borron): un cuadrilatero de doble cara cuyas
// esquinas son las de la isla en la lamina; la prueba de alfa recorta la forma.
// ----------------------------------------------------------------------------
// Punto 3D = origen + ejeU * (sx - refX) * k + ejeV * (sy - refY) * k.
inline void tarjeta(std::vector<Tri>& out, const AtlasGenerado::Isla& is, Pase pase,
                    float refX, float refY, float k, const float* origen, const float* ejeU, const float* ejeV,
                    float sx0, float sy0, float sx1, float sy1, bool espejoX = false) {
    using namespace detalle;
    Vert c[4];
    const float S[4][2] = { { sx0, sy0 }, { sx1, sy0 }, { sx1, sy1 }, { sx0, sy1 } };
    float n[3] = { ejeU[1] * ejeV[2] - ejeU[2] * ejeV[1], ejeU[2] * ejeV[0] - ejeU[0] * ejeV[2], ejeU[0] * ejeV[1] - ejeU[1] * ejeV[0] };
    normaliza(n);
    for (int q = 0; q < 4; ++q) {
        const float du = (S[q][0] - refX) * k, dv = (S[q][1] - refY) * k;
        for (int e = 0; e < 3; ++e) c[q].p[e] = origen[e] + ejeU[e] * du + ejeV[e] * dv;
        if (espejoX) c[q].p[0] = -c[q].p[0];
        c[q].n[0] = espejoX ? -n[0] : n[0]; c[q].n[1] = n[1]; c[q].n[2] = n[2];
        uvDe(is, S[q][0], S[q][1], c[q].uv[0], c[q].uv[1]);
        c[q].wGorguera = 0; c[q].wDorso = 0;
    }
    out.push_back({ { c[0], c[1], c[2] }, pase });
    out.push_back({ { c[0], c[2], c[3] }, pase });
}

namespace Ala {
    // El hombro, sobre el lomo, por delante de la mitad del tronco.
    constexpr float HOMBRO_X = 0.50f * CM, HOMBRO_Y = 0.55f * CM, HOMBRO_Z = 0.85f * CM;
}
// Ejes de la lamina del ala: a = hombro -> punta; b = perpendicular hacia el
// borde de ataque (arriba en la lamina).
inline void ejesAla(float& ax, float& ay, float& bx, float& by, float& largoPx) {
    using namespace AtlasGenerado;
    ax = ALA_PUNTA_X - ALA_HOMBRO_X; ay = ALA_PUNTA_Y - ALA_HOMBRO_Y;
    largoPx = std::sqrt(ax * ax + ay * ay); ax /= largoPx; ay /= largoPx;
    bx = -ay; by = ax;                       // girar 90: con la punta arriba-izquierda, b apunta arriba-derecha
    if (by > 0) { bx = -bx; by = -by; }      // b hacia -y de la lamina (borde de ataque)
}

// Ala PLEGADA sobre el flanco: la isla "ala_plegada" del atlas (franja del
// borde de ataque recortada en hoja, ver AtlasGargantaRubi.cs). Llega a ~3/4
// de la cola: "alas cortas que, cuando esta posado, no llegan hasta la punta
// de la cola" (ficha del usuario). Dos tramos por ala: la hoja se curva un
// poco siguiendo el flanco.
inline void generarAlasPlegadas(std::vector<Tri>& out) {
    using namespace detalle;
    const auto& P = AtlasGenerado::ALA_PLEGADA;
    const float largoPx = P.srcX1 - P.srcX0, altoPx = P.srcY1 - P.srcY0;
    const float k = Medidas::ALA_M / largoPx;
    const float caida = 10.0f * PI / 180.0f;
    const int TRAMOS = 3;
    for (int lado = 0; lado < 2; ++lado) {
        const float sgn = lado == 0 ? 1.0f : -1.0f;
        Vert c[TRAMOS + 1][2];
        for (int i = 0; i <= TRAMOS; ++i) {
            const float s = (float)i / TRAMOS;
            const float sx = P.srcX0 + largoPx * s;
            // posicion a lo largo del ala: hacia atras con caida; se arrima al cuerpo en la raiz
            const float along = largoPx * s * k;
            const float ox = (Ala::HOMBRO_X + 0.12f * CM) * (1.0f - 0.25f * s) + 0.08f * CM * s;
            const float oy = Ala::HOMBRO_Y - std::sin(caida) * along;
            const float oz = Ala::HOMBRO_Z - std::cos(caida) * along;
            for (int f = 0; f < 2; ++f) {
                const float sy = f == 0 ? P.srcY0 : P.srcY1;
                const float dv = (sy - (P.srcY0 + AtlasGenerado::PLEGADA_ARRIBA_PX)) * k;   // + hacia el borde de fuga (abajo)
                Vert& v = c[i][f];
                v.p[0] = sgn * (ox + 0.10f * CM * (dv / (altoPx * k)));   // el borde de fuga se separa algo del flanco
                v.p[1] = oy - std::cos(caida) * dv;
                v.p[2] = oz + std::sin(caida) * dv;
                v.n[0] = sgn; v.n[1] = 0.25f; v.n[2] = 0; normaliza(v.n);
                uvDe(P, sx, sy, v.uv[0], v.uv[1]);
                v.wGorguera = 0; v.wDorso = 0.6f * (1.0f - s);   // cobertoras verdes de la raiz
            }
        }
        for (int i = 0; i < TRAMOS; ++i) {
            out.push_back({ { c[i][0], c[i + 1][0], c[i + 1][1] }, TARJETA });
            out.push_back({ { c[i][0], c[i + 1][1], c[i][1] }, TARJETA });
        }
    }
}

// El BORRON de cada ala: el abanico pre-calculado en el atlas (el ala girada
// por todo el golpe). Se coloca con el hombro en el pivote del lienzo y el
// plano del golpe dado en coordenadas YA giradas por la pose.
inline void generarBorron(std::vector<Tri>& out, const float* hombro, float planoGolpeGrados) {
    using namespace detalle;
    float ax, ay, bx, by, L; ejesAla(ax, ay, bx, by, L);
    const float k = Medidas::ALA_M / L;
    const auto& B = AtlasGenerado::BORRON;
    const float alto = B.srcY1 - B.srcY0;
    const float pg = planoGolpeGrados * PI / 180.0f;
    for (int lado = 0; lado < 2; ++lado) {
        const float sgn = lado == 0 ? 1.0f : -1.0f;
        // eje del lienzo +x -> hacia afuera (lateral); +y -> adelante/atras en el plano del golpe
        float U[3] = { sgn, 0.0f, 0.0f };
        float V[3] = { 0.0f, -std::sin(pg), -std::cos(pg) };   // y del lienzo hacia atras
        float o[3] = { sgn * std::fabs(hombro[0]), hombro[1], hombro[2] };
        tarjeta(out, B, BORRON, 0.0f, alto * 0.5f, k, o, U, V, 0.0f, 0.0f, B.srcX1, alto);
    }
}

// Cola ABIERTA (vuelo estacionario): la isla de la cola completa, en abanico,
// algo levantada (MEDIDO cualitativo en video: la cola se abre y bombea al cernir).
inline void generarColaAbierta(std::vector<Tri>& out) {
    using namespace detalle;
    const auto& T = AtlasGenerado::COLA;
    const float altoPx = T.srcY1 - T.srcY0, cx = 0.5f * (T.srcX0 + T.srcX1);
    const float k = Medidas::COLA_M / altoPx;
    const float inc = 22.0f * PI / 180.0f;     // hacia abajo y atras respecto al tronco
    float U[3] = { -1.0f, 0.0f, 0.0f };        // x de la lamina -> -X (vista dorsal, cabeza arriba)
    float V[3] = { 0.0f, -std::sin(inc), -std::cos(inc) };
    const float o[3] = { 0.0f, 0.12f * CM, -1.55f * CM };
    tarjeta(out, T, TARJETA, cx, T.srcY0, k, o, U, V, T.srcX0, T.srcY0, T.srcX1, T.srcY1);
}

// Patas: dos tarjetas diminutas bajo el vientre, agarradas a la percha.
inline void generarPatas(std::vector<Tri>& out) {
    using namespace detalle;
    const auto& P = AtlasGenerado::PATA;
    const float altoPx = P.srcY1 - P.srcY0, cx = 0.5f * (P.srcX0 + P.srcX1), cy = 0.5f * (P.srcY0 + P.srcY1);
    const float k = Medidas::PATA_M / altoPx;
    float U[3] = { 1.0f, 0.0f, 0.0f };
    float V[3] = { 0.0f, 0.0f, -1.0f };
    for (int lado = 0; lado < 2; ++lado) {
        const float o[3] = { (lado == 0 ? 0.22f : -0.22f) * CM, -0.88f * CM, 0.25f * CM };
        tarjeta(out, P, TARJETA, cx, cy, k, o, U, V, P.srcX0, P.srcY0, P.srcX1, P.srcY1);
    }
}

// ============================================================================
// GENERAR UNA POSTURA
// ============================================================================
inline std::vector<Tri> generar(Postura postura) {
    using namespace detalle;
    const Pose P = poseDe(postura);
    std::vector<Tri> out;
    out.reserve(900);
    // Tronco (con la cola plegada salvo en vuelo estacionario).
    generarTronco(out, P.colaAbierta ? -1.95f : -4.30f, P.ahuecado);
    // Cabeza y pico, girados juntos alrededor del cuello.
    {
        std::vector<Tri> cab;
        generarCabeza(cab, Medidas::CABEZA_Y, Medidas::CABEZA_Z, P.ahuecado);
        // pico: nace al frente de la cabeza, un poco por debajo del ojo
        generarPico(cab, Medidas::CABEZA_Y + 0.03f * CM, Medidas::CABEZA_Z + Medidas::CABEZA_SZ * 0.88f);
        const GiroX g = giroX(P.cabezaArriba, Medidas::CABEZA_Y - 0.2f * CM, Medidas::CABEZA_Z - 0.35f * CM);
        for (auto& t : cab) { aplica(g, t); out.push_back(t); }
    }
    if (P.alasPlegadas) generarAlasPlegadas(out);
    if (P.colaAbierta) generarColaAbierta(out);
    if (P.patas) generarPatas(out);
    // Cabeceo de todo el cuerpo.
    const GiroX g = giroX(P.cabeceo);
    for (auto& t : out) aplica(g, t);
    // Borrones: despues del cabeceo, con el plano del golpe en el marco del mundo.
    if (!P.alasPlegadas) {
        float h[3] = { Ala::HOMBRO_X + 0.05f * CM, Ala::HOMBRO_Y, Ala::HOMBRO_Z };
        aplica(g, h, false);
        generarBorron(out, h, P.planoGolpe);
    }
    return out;
}

// ============================================================================
// EL NIDO (documentado; el juego NO lo genera en Mexico: alli inverna)
// ============================================================================
// "la hembra hace sola el nido -diminuto, del tamano de un dedal grande,
// armado con fibras, seda de arana, musgo y liquenes- y suele incubar 2 huevos
// blancos" (ficha del usuario). Copa abierta + 2 huevos. Origen: base del nido.
inline std::vector<Tri> generarNido() {
    using namespace detalle;
    std::vector<Tri> out;
    const int LADOS = 14, ANILLOS = 6;
    const float R = Medidas::NIDO_DIAMETRO_M * 0.5f, H = Medidas::NIDO_ALTO_M;
    const float r = R * 0.62f, prof = H * 0.6f;
    auto pared = [&](float t, int k, bool dentro, Vert& v) {
        const float th = 2.0f * PI * (float)k / (float)LADOS;
        // perfil: fuera, de la base (radio chico) al borde; dentro, del borde al fondo
        float rad, y;
        if (!dentro) { rad = lerp(R * 0.55f, R, std::sqrt(t)); y = H * t; }
        else         { rad = lerp(r, r * 0.35f, t * t); y = H - prof * t; }
        v.p[0] = rad * std::sin(th); v.p[1] = y; v.p[2] = rad * std::cos(th);
        v.n[0] = std::sin(th) * (dentro ? -1.0f : 1.0f); v.n[1] = dentro ? 0.5f : -0.2f; v.n[2] = std::cos(th) * (dentro ? -1.0f : 1.0f); normaliza(v.n);
        const auto& N = AtlasGenerado::NIDO;
        uvDe(N, N.srcX0 + (N.srcX1 - N.srcX0) * (float)k / LADOS, N.srcY0 + (N.srcY1 - N.srcY0) * t, v.uv[0], v.uv[1]);
        v.wGorguera = 0; v.wDorso = 0;
    };
    for (int cara = 0; cara < 2; ++cara)
        for (int i = 0; i < ANILLOS; ++i)
            for (int k = 0; k < LADOS; ++k) {
                Vert a, b, c, d; const bool dn = cara == 1;
                pared((float)i / ANILLOS, k, dn, a); pared((float)i / ANILLOS, k + 1, dn, b);
                pared((float)(i + 1) / ANILLOS, k, dn, c); pared((float)(i + 1) / ANILLOS, k + 1, dn, d);
                if (!dn) { out.push_back({ { a, b, d }, OPACO }); out.push_back({ { a, d, c }, OPACO }); }
                else     { out.push_back({ { a, d, b }, OPACO }); out.push_back({ { a, c, d }, OPACO }); }
            }
    // labio: une el borde exterior con el interior
    for (int k = 0; k < LADOS; ++k) {
        Vert a, b, c, d; pared(1.0f, k, false, a); pared(1.0f, k + 1, false, b); pared(0.0f, k, true, c); pared(0.0f, k + 1, true, d);
        out.push_back({ { a, c, d }, OPACO }); out.push_back({ { a, d, b }, OPACO });
    }
    // dos huevos blancos en el fondo de la copa
    for (int h = 0; h < 2; ++h) {
        const float ox = (h == 0 ? 0.28f : -0.30f) * CM, oz = (h == 0 ? 0.1f : -0.12f) * CM, oy = H - prof + Medidas::HUEVO_ANCHO_M * 0.45f;
        const int M = 8, P2 = 6;
        auto pt = [&](int i, int j, Vert& v) {
            const float la = -PI * 0.5f + PI * (float)i / P2, lo = 2.0f * PI * (float)j / M;
            const float dx = std::cos(la) * std::sin(lo), dy = std::sin(la), dz = std::cos(la) * std::cos(lo);
            v.p[0] = ox + dx * Medidas::HUEVO_ANCHO_M * 0.5f; v.p[1] = oy + dy * Medidas::HUEVO_ANCHO_M * 0.5f;
            v.p[2] = oz + dz * Medidas::HUEVO_LARGO_M * 0.5f;
            v.n[0] = dx; v.n[1] = dy; v.n[2] = dz;
            const auto& E = AtlasGenerado::HUEVO;
            uvDe(E, 0.5f * (E.srcX0 + E.srcX1), 0.5f * (E.srcY0 + E.srcY1), v.uv[0], v.uv[1]);
            v.wGorguera = 0; v.wDorso = 0;
        };
        for (int i = 0; i < P2; ++i) for (int j = 0; j < M; ++j) {
            Vert a, b, c, d; pt(i, j, a); pt(i, j + 1, b); pt(i + 1, j, c); pt(i + 1, j + 1, d);
            out.push_back({ { a, b, d }, OPACO }); out.push_back({ { a, d, c }, OPACO });
        }
    }
    return out;
}

// ============================================================================
// OBJ: "v x y z gorguera dorso", vt, vn y grupos por pase.
// ============================================================================
inline bool escribirObj(const std::vector<Tri>& tris, const char* ruta, const char* comentario) {
    std::FILE* f = std::fopen(ruta, "wb");
    if (!f) return false;
    std::fprintf(f, "# %s\n# GENERADO por tools/colibri/exportar_garganta_rubi.cpp desde\n"
                    "# AI simulator/Mamiferos/Colibris/ColibriGargantaRubiModelo3D.h. No editar a mano.\n"
                    "# v x y z gorguera dorso (metros; los dos ultimos: pesos de iridiscencia)\n"
                    "mtllib garganta_rubi.mtl\nusemtl garganta_rubi\n", comentario);
    int n = 0;
    static const char* NOMBRE[3] = { "opaco", "tarjeta", "borron" };
    for (int pase = 0; pase < 3; ++pase) {
        bool hay = false;
        for (const Tri& t : tris) if (t.pase == pase) { hay = true; break; }
        if (!hay) continue;
        std::fprintf(f, "g %s\n", NOMBRE[pase]);
        for (const Tri& t : tris) {
            if (t.pase != pase) continue;
            for (const Vert& v : t.v) {
                std::fprintf(f, "v %.6f %.6f %.6f %.3f %.3f\n", v.p[0], v.p[1], v.p[2], v.wGorguera, v.wDorso);
                std::fprintf(f, "vt %.6f %.6f\n", v.uv[0], v.uv[1]);
                std::fprintf(f, "vn %.4f %.4f %.4f\n", v.n[0], v.n[1], v.n[2]);
            }
            std::fprintf(f, "f %d/%d/%d %d/%d/%d %d/%d/%d\n", n + 1, n + 1, n + 1, n + 2, n + 2, n + 2, n + 3, n + 3, n + 3);
            n += 3;
        }
    }
    std::fclose(f);
    return true;
}

// ============================================================================
// COMPROBACIONES
// ============================================================================
// Largo total (pico a punta de la cola plegada) dentro de lo medido.
constexpr float LARGO_MODELO_M = Medidas::CABEZA_Z + Medidas::CABEZA_SZ * 0.88f + Medidas::PICO_LARGO_M - (-4.30f * CM);
static_assert(LARGO_MODELO_M >= Medidas::LARGO_MIN_M && LARGO_MODELO_M <= Medidas::LARGO_MAX_M,
              "largo total fuera de 7-9,5 cm (MEDIDO)");
// Posado, la punta del ala no llega a la punta de la cola.
static_assert(Ala::HOMBRO_Z - Medidas::ALA_M > -4.30f * CM, "el ala plegada no debe pasar la punta de la cola");
// Pico fino y mas largo que la cabeza.
static_assert(Medidas::PICO_LARGO_M > 2.0f * Medidas::CABEZA_SZ, "el pico debe ser mas largo que la cabeza");
// Cabe de sobra en un bloque.
static_assert(LARGO_MODELO_M / LADO_BLOQUE_M < 0.25f, "el colibri ocupa mas de un cuarto de bloque: escala mal");

} // namespace ColibriGargantaRubi
} // namespace Fauna
