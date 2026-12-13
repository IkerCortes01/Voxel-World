#pragma once
// ============================================================================
// ⭐ LAS FLORES EN 3D DE VERDAD (2026-12-13)
// ============================================================================
// PEDIDO: "has que las flores no sean sprites, sea modelos completos en 3D que
// reaccionan tambien al viento y al jugador e items etc, como el pasto".
//
// Antes una flor eran tres laminas cruzadas con la foto de la planta y la
// corola tumbada encima: de cerca se veia el recorte. Ahora cada flor se
// CONSTRUYE pieza a pieza, como esta hecha:
//
//   * TALLO: un tubo de 5 caras, que se afina hacia arriba y se arquea un poco.
//   * HOJAS: cada una con su nervio central (dos mitades en V, no un plano) y
//     arqueada hacia abajo, en filotaxis espiral (137,5 grados entre hoja y
//     hoja, el angulo aureo: como crecen de verdad).
//   * LA FLOR, por especie (las cuatro de Compuesto::Flor):
//       CEMPASUCHIL (Tagetes erecta): cabezuela "doble", un pompon de petalos
//         cortos y ondulados en tres coronas, cada una mas cerrada.
//       NOCHEBUENA (Euphorbia pulcherrima): lo rojo no son petalos sino
//         BRACTEAS (hojas modificadas), lanceoladas y grandes, en dos pisos;
//         en el centro los ciatios, botoncitos amarillo verdosos.
//       COSMOS (Cosmos bipinnatus): una sola corona de 8 ligulas anchas con
//         la punta dentada, y el disco amarillo.
//       DALIA (Dahlia): muchas ligulas puntiagudas en cuatro coronas, las de
//         dentro mas cerradas y cortas.
//     Mientras no ha abierto: el boton (un capullo verde con sus sepalos).
//
// LA TEXTURA es un ATLAS generado (128 x 128, celdas de 32): petalo, hoja y
// disco de cada especie, tallo y boton. Una sola capa del array, asi el shader
// del terreno la reconoce con UNA comparacion (uCapaFlora) y la mece como al
// pasto (ver TerrenoGL.h). El peso del viento de cada vertice (0 en el suelo,
// 1 en lo mas alto) viaja en la parte ENTERA de la U: u = celda + 1..15; el
// shader la quita antes de muestrear. Sin shader se emite la U limpia.
//
// Puro: sin OpenGL ni mundo. main.cpp mete los cuadros en su malla.
// ============================================================================

#include <cmath>
#include <cstdint>
#include <vector>

namespace Flora3D {

constexpr const char* NOMBRE_ATLAS = "#flora3d";
constexpr int LADO = 128;
constexpr int CELDA = 32;
constexpr int N_ESPECIES = 4;           // las de Compuesto::Flor, en su orden
enum Especie { CEMPASUCHIL = 0, NOCHEBUENA, COSMOS, DALIA };

// Las celdas del atlas: (columna, fila).
inline void celdaPetalo(int e, int& c, int& f) { c = e & 3; f = 0; }
inline void celdaHoja(int e, int& c, int& f) { c = e & 3; f = 1; }
inline void celdaDisco(int e, int& c, int& f) { c = e & 3; f = 2; }
inline void celdaTallo(int& c, int& f) { c = 0; f = 3; }
inline void celdaBoton(int& c, int& f) { c = 1; f = 3; }

// ---------------------------------------------------------------------------
// EL ATLAS
// ---------------------------------------------------------------------------
namespace detalle {
inline float ruido(int x, int y, uint32_t s) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + s * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (float)((h ^ (h >> 16)) & 0xFFFF) / 65535.0f;
}
inline float sat(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }
struct Color { float r, g, b; };
inline Color mezcla(Color a, Color b, float t) { return { a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t }; }
inline void pon(std::vector<unsigned char>& px, int x, int y, Color c, float a) {
    unsigned char* p = &px[((size_t)y * LADO + (size_t)x) * 4];
    p[0] = (unsigned char)(sat(c.r) * 255.0f + 0.5f);
    p[1] = (unsigned char)(sat(c.g) * 255.0f + 0.5f);
    p[2] = (unsigned char)(sat(c.b) * 255.0f + 0.5f);
    p[3] = a >= 0.5f ? 255 : 0;
}
} // namespace detalle

// El semiancho (0..1) de cada pieza a lo largo de ella (s: 0 base, 1 punta).
inline float anchoPetalo(int e, float s, float t) {
    switch (e) {
        case CEMPASUCHIL: {   // corto, ancho, el borde rizado
            const float base = std::sin(3.14159f * (0.15f + 0.85f * s));
            const float riza = s > 0.70f ? 0.80f + 0.20f * std::cos(t * 18.0f) : 1.0f;
            return (0.30f + 0.70f * base) * riza * (s > 0.95f ? 0.0f : 1.0f);
        }
        case NOCHEBUENA:      // bractea lanceolada: ancha a un tercio, punta aguda
            return s < 0.35f ? 0.35f + 0.65f * (s / 0.35f) : (1.0f - (s - 0.35f) / 0.65f);
        case COSMOS: {        // ligula ancha (obovada), tres dientes en la punta
            float w = 0.35f + 0.65f * std::sqrt(s);
            if (s > 0.86f) w *= 0.55f + 0.45f * std::fabs(std::cos(t * 4.712f));
            return s > 0.98f ? 0.0f : w;
        }
        default:              // dalia: eliptica y puntiaguda
            return std::sin(3.14159f * s) * (s > 0.6f ? 1.0f - 0.6f * (s - 0.6f) : 1.0f);
    }
}
inline float anchoHoja(int e, float s, float t) {
    switch (e) {
        case CEMPASUCHIL: {   // pinnatisecta: un raquis con foliolos dentados
            const float foliolo = 0.5f + 0.5f * std::cos(s * 40.0f);
            const float env = std::sin(3.14159f * s);
            return std::fabs(t) < 0.10f ? 1.0f : env * (0.30f + 0.70f * foliolo);
        }
        case NOCHEBUENA:      // ovada-eliptica, grande, algo lobulada
            return std::sin(3.14159f * std::pow(s, 0.8f)) * (0.88f + 0.12f * std::cos(s * 12.0f));
        case COSMOS: {        // bipinnada en hilos: un raquis con filamentos
            const float hilo = std::fabs(std::sin(s * 30.0f + std::fabs(t) * 6.0f));
            return std::fabs(t) < 0.12f ? 1.0f : (hilo < 0.25f ? std::sin(3.14159f * s) : 0.0f);
        }
        default: {            // dalia: foliolo ovado y aserrado
            const float dientes = 0.90f + 0.10f * std::cos(s * 50.0f);
            return std::sin(3.14159f * std::pow(s, 0.7f)) * dientes;
        }
    }
}

// Rellena `px` (LADO x LADO, RGBA). La fila 0 es v = 0.
inline void generarAtlas(std::vector<unsigned char>& px) {
    using namespace detalle;
    px.assign((size_t)LADO * LADO * 4, 0);
    // Los colores de los petalos (mismos tonos que el icono de cada especie).
    const Color PET[4][2] = {
        { { 0.85f, 0.38f, 0.02f }, { 1.00f, 0.66f, 0.08f } },   // cempasuchil: naranja, la base mas oscura
        { { 0.55f, 0.03f, 0.06f }, { 0.90f, 0.10f, 0.12f } },   // nochebuena: rojo
        { { 0.70f, 0.10f, 0.45f }, { 0.96f, 0.45f, 0.75f } },   // cosmos: magenta a rosa
        { { 0.55f, 0.05f, 0.22f }, { 0.88f, 0.18f, 0.40f } },   // dalia: granate
    };
    const Color HOJA[4] = { { 0.16f, 0.38f, 0.10f }, { 0.14f, 0.32f, 0.10f }, { 0.30f, 0.52f, 0.16f }, { 0.18f, 0.40f, 0.14f } };
    const Color DISCO[4][2] = {
        { { 0.75f, 0.30f, 0.02f }, { 0.95f, 0.50f, 0.05f } },   // el centro del pompon
        { { 0.55f, 0.60f, 0.12f }, { 0.95f, 0.85f, 0.15f } },   // ciatios
        { { 0.85f, 0.62f, 0.05f }, { 1.00f, 0.85f, 0.20f } },   // disco amarillo
        { { 0.80f, 0.58f, 0.05f }, { 0.98f, 0.80f, 0.18f } },
    };
    for (int e = 0; e < N_ESPECIES; ++e) {
        int c, f;
        // --- el petalo: la base abajo (v = 0), la punta arriba ---
        celdaPetalo(e, c, f);
        for (int j = 1; j < CELDA - 1; ++j)
            for (int i = 1; i < CELDA - 1; ++i) {
                const float s = (float)(j - 1) / (float)(CELDA - 3);
                const float t = ((float)i + 0.5f - CELDA * 0.5f) / (CELDA * 0.5f - 1.5f);    // -1..1
                const float w = anchoPetalo(e, s, t);
                if (std::fabs(t) > w) continue;
                Color col = mezcla(PET[e][0], PET[e][1], sat(s * 1.4f));
                const float vena = 0.90f + 0.10f * std::cos(t * 22.0f);                 // las nervaduras
                const float borde = std::fabs(t) / (w + 1e-3f);
                const float k = vena * (0.92f + 0.08f * ruido(i, j, 11u + (uint32_t)e)) * (1.0f - 0.12f * borde * borde);
                pon(px, c * CELDA + i, f * CELDA + j, { col.r * k, col.g * k, col.b * k }, 1.0f);
            }
        // --- la hoja: el nervio central y la luz del haz ---
        celdaHoja(e, c, f);
        for (int j = 1; j < CELDA - 1; ++j)
            for (int i = 1; i < CELDA - 1; ++i) {
                const float s = (float)(j - 1) / (float)(CELDA - 3);
                const float t = ((float)i + 0.5f - CELDA * 0.5f) / (CELDA * 0.5f - 1.5f);
                const float w = anchoHoja(e, s, t);
                if (std::fabs(t) > w || s > 0.98f) continue;
                const float nervio = std::fabs(t) < 0.08f ? 1.25f : 1.0f;
                const float k = nervio * (0.85f + 0.15f * ruido(i, j, 31u + (uint32_t)e)) * (0.80f + 0.20f * s);
                pon(px, c * CELDA + i, f * CELDA + j, { HOJA[e].r * k, HOJA[e].g * k, HOJA[e].b * k }, 1.0f);
            }
        // --- el disco: un circulo de floretes ---
        celdaDisco(e, c, f);
        for (int j = 1; j < CELDA - 1; ++j)
            for (int i = 1; i < CELDA - 1; ++i) {
                const float dx = ((float)i + 0.5f - CELDA * 0.5f) / (CELDA * 0.5f - 1.5f);
                const float dy = ((float)j + 0.5f - CELDA * 0.5f) / (CELDA * 0.5f - 1.5f);
                const float r = std::sqrt(dx * dx + dy * dy);
                if (r > 1.0f) continue;
                const float flor = 0.75f + 0.25f * std::cos((dx * 9.0f + dy * 7.0f) * 3.0f) * std::cos((dx * 7.0f - dy * 9.0f) * 3.0f);
                Color col = mezcla(DISCO[e][0], DISCO[e][1], flor * (1.0f - 0.4f * r));
                if (e == NOCHEBUENA && ruido(i, j, 77u) > 0.86f) col = { 0.80f, 0.12f, 0.08f };    // las glandulas
                pon(px, c * CELDA + i, f * CELDA + j, col, 1.0f);
            }
    }
    // --- el tallo: verde con estrias, opaco entero ---
    {
        int c, f;
        celdaTallo(c, f);
        for (int j = 0; j < CELDA; ++j)
            for (int i = 0; i < CELDA; ++i) {
                const float k = (0.82f + 0.18f * std::cos((float)i * 1.3f)) * (0.9f + 0.1f * detalle::ruido(i, j, 5u));
                pon(px, c * CELDA + i, f * CELDA + j, { 0.20f * k, 0.42f * k, 0.12f * k }, 1.0f);
            }
        // --- el boton: un capullo ovoide con sepalos ---
        celdaBoton(c, f);
        for (int j = 1; j < CELDA - 1; ++j)
            for (int i = 1; i < CELDA - 1; ++i) {
                const float s = (float)(j - 1) / (float)(CELDA - 3);
                const float t = ((float)i + 0.5f - CELDA * 0.5f) / (CELDA * 0.5f - 1.5f);
                const float w = std::sin(3.14159f * std::pow(s, 0.75f)) * (s > 0.6f ? 0.85f + 0.15f * std::cos(t * 10.0f) : 1.0f);
                if (std::fabs(t) > w) continue;
                const float k = 0.85f + 0.15f * detalle::ruido(i, j, 9u);
                pon(px, c * CELDA + i, f * CELDA + j, { 0.24f * k, 0.48f * k, 0.14f * k }, 1.0f);
            }
    }
}

// ---------------------------------------------------------------------------
// LA GEOMETRIA
// ---------------------------------------------------------------------------
// Un cuadrilatero: cuatro esquinas (en la celda: 0..1 a lo ancho, 0 = suelo),
// su UV en el atlas (0..1) y el peso del viento de cada esquina (0..1).
struct Cuadro {
    float p[4][3];
    float uv[4][2];
    float peso[4];
    float brillo;
};

namespace detalle {
struct V3 { float x, y, z; };
inline V3 operator+(V3 a, V3 b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
inline V3 operator*(V3 a, float k) { return { a.x * k, a.y * k, a.z * k }; }
inline float azar(uint32_t& s) { s = s * 1664525u + 1013904223u; return (float)(s >> 8) / 16777216.0f; }
// La UV de un punto (a lo ancho t -1..1, a lo largo s 0..1) de una celda.
inline void uvCelda(int c, int f, float t, float s, float& u, float& v) {
    const float m = 1.0f / (float)CELDA;             // un texel de margen
    const float w = 1.0f / 4.0f - 2.0f * m;
    u = (float)c / 4.0f + m + (t * 0.5f + 0.5f) * w;
    v = (float)f / 4.0f + m + s * w;
}
} // namespace detalle

// La flor entera. `especie` y `abierta` de Compuesto::Flor; `H` su alto (en
// bloques); `giro` en radianes; `semilla` para que no haya dos iguales;
// `detalle` 2 = todo, 1 = la mitad de petalos y hojas (mas lejos).
inline void construirFlor(int especie, bool abierta, float H, float giro, uint32_t semilla, int detalleNivel,
                          std::vector<Cuadro>& out) {
    using namespace detalle;
    out.clear();
    if (H <= 0.02f) return;
    uint32_t s = semilla * 2654435761u + 0x9E3779B9u;
    const float pesoDe = 1.0f / (H + 0.05f);
    auto peso = [&](float y) { const float w = y * pesoDe; return w < 0.0f ? 0.0f : (w > 1.0f ? 1.0f : w); };
    auto cuadro = [&](V3 a, V3 b, V3 c, V3 d, int celC, int celF, float tA, float sA, float tB, float sB,
                      float tC, float sC, float tD, float sD, float brillo) {
        Cuadro q;
        const V3 P[4] = { a, b, c, d };
        const float T[4][2] = { { tA, sA }, { tB, sB }, { tC, sC }, { tD, sD } };
        for (int i = 0; i < 4; ++i) {
            q.p[i][0] = P[i].x; q.p[i][1] = P[i].y; q.p[i][2] = P[i].z;
            uvCelda(celC, celF, T[i][0], T[i][1], q.uv[i][0], q.uv[i][1]);
            q.peso[i] = peso(P[i].y);
        }
        q.brillo = brillo;
        out.push_back(q);
    };
    // El eje del tallo: del centro de la celda, arqueandose hacia `giro`.
    const float lean = 0.05f * H + 0.04f * azar(s);
    const float dx = std::cos(giro), dz = std::sin(giro);
    auto eje = [&](float y) -> V3 {
        const float t = y / H;
        return { 0.5f + dx * lean * t * t, y, 0.5f + dz * lean * t * t };
    };
    // --- EL TALLO: 5 caras, 4 tramos, se afina hacia arriba ---
    {
        int cT, fT;
        celdaTallo(cT, fT);
        const float r0 = 0.020f + 0.012f * H, r1 = r0 * 0.55f;
        const int TRAMOS = detalleNivel >= 2 ? 4 : 2, LADOS = 5;
        const float alto = abierta ? H * 0.97f : H * 0.90f;
        for (int k = 0; k < TRAMOS; ++k) {
            const float ya = alto * (float)k / TRAMOS, yb = alto * (float)(k + 1) / TRAMOS;
            const float ra = r0 + (r1 - r0) * (float)k / TRAMOS, rb = r0 + (r1 - r0) * (float)(k + 1) / TRAMOS;
            const V3 ca = eje(ya), cb = eje(yb);
            for (int l = 0; l < LADOS; ++l) {
                const float a0 = 6.2832f * (float)l / LADOS, a1 = 6.2832f * (float)(l + 1) / LADOS;
                const V3 p0 = ca + V3{ std::cos(a0) * ra, 0.0f, std::sin(a0) * ra };
                const V3 p1 = ca + V3{ std::cos(a1) * ra, 0.0f, std::sin(a1) * ra };
                const V3 p2 = cb + V3{ std::cos(a1) * rb, 0.0f, std::sin(a1) * rb };
                const V3 p3 = cb + V3{ std::cos(a0) * rb, 0.0f, std::sin(a0) * rb };
                const float tl0 = -1.0f + 2.0f * (float)l / LADOS, tl1 = -1.0f + 2.0f * (float)(l + 1) / LADOS;
                cuadro(p0, p1, p2, p3, cT, fT, tl0, 0.0f, tl1, 0.0f, tl1, 1.0f, tl0, 1.0f, 0.80f + 0.20f * std::cos(a0 - 0.8f));
            }
        }
    }
    // --- LAS HOJAS: filotaxis espiral, nervio en V, arqueadas ---
    {
        int cH, fH;
        celdaHoja(especie, cH, fH);
        int n = especie == NOCHEBUENA ? 7 : (especie == DALIA ? 5 : 6);
        if (!abierta) n = n / 2 + 1;
        if (detalleNivel < 2) n = (n + 1) / 2;
        float largo = 1.2f * (especie == NOCHEBUENA ? 0.30f : (especie == COSMOS ? 0.22f : 0.20f)) * H;
        if (largo > 0.34f) largo = 0.34f;
        const float ancho = largo * (especie == COSMOS ? 0.45f : (especie == NOCHEBUENA ? 0.42f : 0.36f));
        float ang = giro + azar(s) * 6.2832f;
        for (int k = 0; k < n; ++k) {
            ang += 2.39996f;                                         // el angulo aureo
            const float y = H * (0.12f + 0.58f * ((float)k + 0.5f) / (float)n);
            const V3 nudo = eje(y);
            const V3 dir{ std::cos(ang), 0.0f, std::sin(ang) };      // hacia fuera
            const V3 lado{ -dir.z, 0.0f, dir.x };
            const float sube = 0.35f + 0.25f * azar(s);              // sale hacia arriba...
            const float cae = 0.55f + 0.25f * azar(s);               // ...y se vence hacia la punta
            // Dos tramos a lo largo; cada uno, dos mitades en V (el nervio alto).
            const V3 m0 = nudo;
            const V3 m1 = nudo + dir * (largo * 0.5f) + V3{ 0.0f, largo * 0.5f * sube, 0.0f };
            const V3 m2 = nudo + dir * (largo * 0.95f) + V3{ 0.0f, largo * (0.5f * sube - 0.5f * cae), 0.0f };
            const float v = ancho * 0.5f;
            const V3 caidaBorde{ 0.0f, -v * 0.35f, 0.0f };           // la V: los bordes mas bajos que el nervio
            const V3 bI1 = m1 + lado * v + caidaBorde, bD1 = m1 + lado * (-v) + caidaBorde;
            const V3 bI2 = m2 + lado * (v * 0.35f) + caidaBorde * 0.4f, bD2 = m2 + lado * (-v * 0.35f) + caidaBorde * 0.4f;
            // mitad izquierda
            cuadro(m0, m1, bI1, m0, cH, fH, 0.0f, 0.0f, 0.0f, 0.5f, 1.0f, 0.5f, 0.3f, 0.02f, 0.95f);
            cuadro(m1, m2, bI2, bI1, cH, fH, 0.0f, 0.5f, 0.0f, 1.0f, 0.4f, 1.0f, 1.0f, 0.5f, 0.95f);
            // mitad derecha
            cuadro(m0, bD1, m1, m0, cH, fH, -0.3f, 0.02f, -1.0f, 0.5f, 0.0f, 0.5f, 0.0f, 0.0f, 0.82f);
            cuadro(bD1, bD2, m2, m1, cH, fH, -1.0f, 0.5f, -0.4f, 1.0f, 0.0f, 1.0f, 0.0f, 0.5f, 0.82f);
        }
    }
    const V3 cabeza = eje(H * 0.97f);
    // --- SIN ABRIR: el boton ---
    if (!abierta) {
        int cB, fB;
        celdaBoton(cB, fB);
        const float r = 0.035f + 0.03f * H, alto = r * 2.2f;
        for (int k = 0; k < 3; ++k) {
            const float a = giro + 1.0472f * (float)k;
            const V3 d{ std::cos(a) * r, 0.0f, std::sin(a) * r };
            cuadro(cabeza + d * -1.0f, cabeza + d, cabeza + d + V3{ 0.0f, alto, 0.0f }, cabeza + d * -1.0f + V3{ 0.0f, alto, 0.0f },
                   cB, fB, -1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, -1.0f, 1.0f, 0.95f);
        }
        return;
    }
    // --- LA FLOR: coronas de petalos ---
    struct Corona { int n; float largo, ancho, alza; };          // alza: cuanto se levanta (0 tumbado, 1 de pie)
    Corona cor[4];
    int nCor = 0;
    // (Un poco mayor que la real: a la escala del juego, 60 cm por bloque, se leeria como un punto.)
    const float R = 1.35f * (especie == NOCHEBUENA ? 0.30f : (especie == COSMOS ? 0.17f : 0.15f)) * (0.55f + 0.45f * H);
    switch (especie) {
        case CEMPASUCHIL:
            cor[nCor++] = { 11, R * 0.95f, R * 0.55f, 0.20f };
            cor[nCor++] = { 9,  R * 0.78f, R * 0.52f, 0.45f };
            cor[nCor++] = { 7,  R * 0.58f, R * 0.48f, 0.70f };
            cor[nCor++] = { 5,  R * 0.38f, R * 0.42f, 0.90f };
            break;
        case NOCHEBUENA:
            cor[nCor++] = { 7, R * 1.00f, R * 0.40f, 0.08f };
            cor[nCor++] = { 5, R * 0.70f, R * 0.34f, 0.25f };
            break;
        case COSMOS:
            cor[nCor++] = { 8, R * 1.00f, R * 0.42f, 0.10f };
            break;
        default:
            cor[nCor++] = { 12, R * 1.00f, R * 0.30f, 0.10f };
            cor[nCor++] = { 10, R * 0.85f, R * 0.30f, 0.35f };
            cor[nCor++] = { 8,  R * 0.65f, R * 0.28f, 0.60f };
            cor[nCor++] = { 6,  R * 0.45f, R * 0.26f, 0.85f };
            break;
    }
    int cP, fP;
    celdaPetalo(especie, cP, fP);
    // La cabezuela mira un poco hacia donde se arquea el tallo.
    const V3 mira{ dx * 0.25f, 1.0f, dz * 0.25f };
    for (int k = 0; k < nCor; ++k) {
        const Corona& c = cor[k];
        const int n = detalleNivel >= 2 ? c.n : (c.n + 1) / 2;
        const float desfase = azar(s) * 6.2832f + (float)k * 0.5f;
        const float yBase = (float)k * R * 0.06f;
        for (int i = 0; i < n; ++i) {
            const float a = desfase + 6.2832f * (float)i / (float)n + (azar(s) - 0.5f) * 0.15f;
            const V3 dir{ std::cos(a), 0.0f, std::sin(a) };
            const V3 lado{ -dir.z, 0.0f, dir.x };
            const float alza = c.alza + (azar(s) - 0.5f) * 0.12f;
            const float horiz = std::cos(alza * 1.4f), vert = std::sin(alza * 1.4f);
            const float L = c.largo * (0.9f + 0.2f * azar(s));
            const V3 base = cabeza + V3{ 0.0f, yBase, 0.0f } + V3{ mira.x * yBase, 0.0f, mira.z * yBase };
            // Dos tramos: el petalo se curva (la punta cae un poco: la ligula se vence).
            const V3 mid = base + dir * (L * 0.5f * horiz) + V3{ 0.0f, L * 0.5f * vert, 0.0f };
            const V3 tip = base + dir * (L * horiz * (especie == COSMOS || especie == NOCHEBUENA ? 1.0f : 0.95f)) +
                           V3{ 0.0f, L * vert * 0.85f - L * 0.10f * (1.0f - alza), 0.0f };
            const float w = c.ancho * 0.5f;
            const float br = 0.85f + 0.15f * (float)k / (float)(nCor > 1 ? nCor - 1 : 1);
            cuadro(base + lado * (-w * 0.30f), base + lado * (w * 0.30f), mid + lado * w, mid + lado * (-w),
                   cP, fP, -0.3f, 0.0f, 0.3f, 0.0f, 1.0f, 0.5f, -1.0f, 0.5f, br);
            cuadro(mid + lado * (-w), mid + lado * w, tip + lado * (w * 0.85f), tip + lado * (-w * 0.85f),
                   cP, fP, -1.0f, 0.5f, 1.0f, 0.5f, 0.85f, 1.0f, -0.85f, 1.0f, br);
        }
    }
    // --- el disco (o los ciatios), un pelo por encima del centro ---
    {
        int cD, fD;
        celdaDisco(especie, cD, fD);
        const float rd = especie == COSMOS ? R * 0.28f : (especie == NOCHEBUENA ? R * 0.16f : R * 0.22f);
        const float yd = (float)nCor * R * 0.06f + (especie == CEMPASUCHIL || especie == DALIA ? R * 0.30f : R * 0.05f);
        const V3 c = cabeza + V3{ dx * 0.02f, yd, dz * 0.02f };
        cuadro(c + V3{ -rd, 0.0f, -rd }, c + V3{ rd, 0.0f, -rd }, c + V3{ rd, 0.0f, rd }, c + V3{ -rd, 0.0f, rd },
               cD, fD, -1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, -1.0f, 1.0f, 1.0f);
    }
}

// El codigo del viento en la U (ver TerrenoGL.h): u + celda entera 1..15.
inline float uConPeso(float u, float peso) {
    int k = (int)std::lround(peso * 14.0f) + 1;       // 1..15 (0 = "sin codigo")
    if (k < 1) k = 1;
    if (k > 15) k = 15;
    return u + (float)k;
}

} // namespace Flora3D
