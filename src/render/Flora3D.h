#pragma once
// ============================================================================
// ⭐ LAS FLORES EN 3D DE VERDAD (2026-12-13)
// ============================================================================
// PEDIDO: "has que las flores no sean sprites, sea modelos completos en 3D que
// reaccionan tambien al viento y al jugador e items etc, como el pasto".
//
// Cada flor se CONSTRUYE pieza a pieza, como esta hecha (tallo, hojas, flor).
//
// ============================================================================
// ⭐ 2026-12-15: QUE NO SE DEFORMEN; QUE REACCIONEN COMO UN CUERPO
// ============================================================================
// PEDIDO: "arregla que las flores no se deformen horrible, que su tecnologia
// sea que si reaccionen por el jugador y items etc, pero que su modelo no se
// deforme y que solo reaccione, y que el modelo sea realista y ademas que
// tenga detalle de las hojas, fibras, flor etc."
//
// LA CAUSA (investigada en TerrenoGL.h): la flor usaba el empuje del PASTO.
// Cada vertice se DESPLAZABA por su cuenta: p.xz += fuera * k * peso, con
// `k` medido desde LA POSICION DE ESE VERTICE y `peso` = su altura (al
// cuadrado), y ademas p.y -= k * 0.30 * peso^2 ("aplastada"). Para una
// brizna eso es una curva; para una flor es una CIZALLA: los petalos del lado
// del jugador se iban 0,4 bloques y los del otro lado casi nada (la
// cabezuela se estiraba como un chicle), el borde alto de la hoja se movia
// mas que el bajo (la hoja se alargaba) y la flor se achataba en Y.
//
// LA SOLUCION: un ESQUELETO. Cada vertice lleva (en la parte entera de la U)
//   * su RAIZ: de que celda sale la planta (desplazamiento -1..1 desde la
//     celda en la que cae el vertice), y
//   * su ANCLA: a que altura del tallo esta "cosido" (cada 1/32 de bloque).
// El shader calcula UNA SOLA flexion por flor (viento + empujes, medidos en
// el eje de la planta, no en el vertice) y la aplica asi:
//   * el tallo se curva con curvatura constante en su tramo bajo (L0) y sigue
//     recto encima: el eje NO cambia de largo (un arco, no un estiramiento);
//   * cada vertice se lleva con el MARCO del eje en su ancla: rotacion +
//     traslacion. Petalos, disco, sepalos y boton cuelgan del ancla de la
//     cabeza; cada hoja, del ancla de su nudo. Todos los vertices de una pieza
//     comparten el ancla, asi que la pieza se mueve como un SOLIDO RIGIDO
//     (las distancias entre sus vertices no cambian: test_flora3d.cpp lo mide
//     con `doblar`, el espejo en CPU del shader).
//
// Y EL MODELO (mas realista, mismo coste de cerca, la mitad de lejos):
//   * TALLO: tubo de 5 caras, 5 tramos, con fibras en la textura.
//   * HOJAS: peciolo + limbo en 3 tramos que sube y se vence, plegado en V por
//     el nervio central y algo torcido; nervios laterales en la textura.
//     Opuestas y decusadas (cempasuchil, cosmos, dalia), alternas en espiral
//     aurea (nochebuena), como en la planta de verdad.
//   * CABEZUELA: un marco propio (mira un poco hacia donde se arquea el tallo);
//     el involucro (copa de sepalos verdes) por debajo; los petalos de la
//     corona de fuera con su curva a lo largo (2-3 tramos) y CONCAVOS (las dos
//     mitades levantadas desde el nervio); el disco en cupula con sus floretes
//     en espiral de Fibonacci y los estambres.
//   * BOTON: un ovoide de 5 gajos con sus 5 sepalos abrazandolo.
//
// LA TEXTURA es un ATLAS generado (128 x 128, celdas de 32; el array del
// terreno es de 128, asi que mas no se veria): petalo, hoja y disco de cada
// especie, tallo, boton y sepalo. Una sola capa del array (uCapaFlora).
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
inline void celdaSepalo(int& c, int& f) { c = 2; f = 3; }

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
inline Color por(Color a, float k) { return { a.r * k, a.g * k, a.b * k }; }
inline void pon(std::vector<unsigned char>& px, int x, int y, Color c, float a) {
    unsigned char* p = &px[((size_t)y * LADO + (size_t)x) * 4];
    p[0] = (unsigned char)(sat(c.r) * 255.0f + 0.5f);
    p[1] = (unsigned char)(sat(c.g) * 255.0f + 0.5f);
    p[2] = (unsigned char)(sat(c.b) * 255.0f + 0.5f);
    p[3] = a >= 0.5f ? 255 : 0;
}
// Distancia a la linea de un nervio lateral: salen del central hacia la punta
// (en V), cada `paso` a lo largo. 0 sobre el nervio.
inline float nervioLateral(float s, float t, float paso, float inclina) {
    const float q = (s - std::fabs(t) * inclina) / paso;
    const float f = q - std::floor(q);
    return (f < 0.5f ? f : 1.0f - f) * paso;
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
// El sepalo (filarias del involucro): lanceolado, la punta aguda.
inline float anchoSepalo(float s) { return s > 0.97f ? 0.0f : (0.55f + 0.45f * std::sin(3.14159f * (0.2f + 0.6f * s))) * (1.0f - 0.85f * s * s); }

// Rellena `px` (LADO x LADO, RGBA). La fila 0 es v = 0.
inline void generarAtlas(std::vector<unsigned char>& px) {
    using namespace detalle;
    px.assign((size_t)LADO * LADO * 4, 0);
    // Los colores de los petalos (mismos tonos que el icono de cada especie):
    // base, punta y el color del nervio/garganta.
    const Color PET[4][3] = {
        { { 0.80f, 0.30f, 0.01f }, { 1.00f, 0.62f, 0.06f }, { 0.62f, 0.20f, 0.00f } },   // cempasuchil: naranja
        { { 0.50f, 0.02f, 0.05f }, { 0.88f, 0.08f, 0.10f }, { 0.40f, 0.01f, 0.03f } },   // nochebuena: rojo, nervios oscuros
        { { 0.62f, 0.06f, 0.38f }, { 0.97f, 0.50f, 0.78f }, { 0.50f, 0.03f, 0.30f } },   // cosmos: garganta magenta, rosa
        { { 0.48f, 0.03f, 0.18f }, { 0.86f, 0.16f, 0.36f }, { 0.36f, 0.01f, 0.12f } },   // dalia: granate
    };
    const Color HOJA[4] = { { 0.15f, 0.36f, 0.09f }, { 0.13f, 0.30f, 0.09f }, { 0.28f, 0.50f, 0.15f }, { 0.17f, 0.38f, 0.13f } };
    const Color DISCO[4][3] = {
        // centro, floretes, polen/estambres
        { { 0.62f, 0.24f, 0.01f }, { 0.95f, 0.50f, 0.05f }, { 1.00f, 0.72f, 0.15f } },   // el centro del pompon
        { { 0.40f, 0.48f, 0.10f }, { 0.85f, 0.80f, 0.15f }, { 0.85f, 0.10f, 0.06f } },   // ciatios (glandulas rojas)
        { { 0.55f, 0.45f, 0.05f }, { 1.00f, 0.80f, 0.12f }, { 0.35f, 0.18f, 0.05f } },   // disco amarillo, estambres oscuros
        { { 0.50f, 0.40f, 0.04f }, { 0.98f, 0.78f, 0.16f }, { 1.00f, 0.90f, 0.40f } },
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
                Color col = mezcla(PET[e][0], PET[e][1], sat(s * 1.5f));
                // Las nervaduras: lineas que se abren en abanico desde la base.
                const float abanico = t / (0.30f + 0.70f * s);
                const float vena = 0.5f + 0.5f * std::cos(abanico * 19.0f);
                if (e == NOCHEBUENA) {       // la bractea es hoja: nervio central y laterales
                    const float lat = nervioLateral(s, t, 0.16f, 0.45f);
                    if (std::fabs(t) < 0.07f || lat < 0.025f) col = mezcla(col, PET[e][2], 0.55f);
                } else {
                    col = mezcla(col, PET[e][2], 0.22f * vena * (1.0f - s));
                }
                // El surco del centro (la ligula es concava) y el borde en sombra.
                const float borde = std::fabs(t) / (w + 1e-3f);
                float k = (0.94f + 0.06f * vena) * (0.93f + 0.07f * ruido(i, j, 11u + (uint32_t)e));
                k *= 1.0f - 0.18f * borde * borde * borde;
                if (std::fabs(t) < 0.06f && e != NOCHEBUENA) k *= 0.90f;
                pon(px, c * CELDA + i, f * CELDA + j, por(col, k), 1.0f);
            }
        // --- la hoja: el nervio central, los laterales y la luz del haz ---
        celdaHoja(e, c, f);
        for (int j = 1; j < CELDA - 1; ++j)
            for (int i = 1; i < CELDA - 1; ++i) {
                const float s = (float)(j - 1) / (float)(CELDA - 3);
                const float t = ((float)i + 0.5f - CELDA * 0.5f) / (CELDA * 0.5f - 1.5f);
                const float w = anchoHoja(e, s, t);
                if (std::fabs(t) > w || s > 0.98f) continue;
                float k = (0.86f + 0.14f * ruido(i, j, 31u + (uint32_t)e)) * (0.82f + 0.18f * s);
                if (std::fabs(t) < 0.075f) k *= 1.35f;                                      // el nervio central
                else if (e == NOCHEBUENA || e == DALIA) {
                    if (nervioLateral(s, t, 0.17f, 0.55f) < 0.022f) k *= 1.18f;             // los laterales
                    k *= 1.0f - 0.20f * (std::fabs(t) / (w + 1e-3f)) * (std::fabs(t) / (w + 1e-3f));   // el borde
                }
                pon(px, c * CELDA + i, f * CELDA + j, por(HOJA[e], k), 1.0f);
            }
        // --- el disco: floretes en espiral de Fibonacci (como un girasol) ---
        celdaDisco(e, c, f);
        for (int j = 1; j < CELDA - 1; ++j)
            for (int i = 1; i < CELDA - 1; ++i) {
                const float dx = ((float)i + 0.5f - CELDA * 0.5f) / (CELDA * 0.5f - 1.5f);
                const float dy = ((float)j + 0.5f - CELDA * 0.5f) / (CELDA * 0.5f - 1.5f);
                const float r = std::sqrt(dx * dx + dy * dy);
                if (r > 1.0f) continue;
                constexpr int NF = 55;
                float dMin = 9.0f;
                for (int n = 0; n < NF; ++n) {
                    const float rr = std::sqrt(((float)n + 0.5f) / NF) * 0.95f, aa = (float)n * 2.39996f;
                    const float ex = dx - rr * std::cos(aa), ey = dy - rr * std::sin(aa);
                    const float d2 = ex * ex + ey * ey;
                    if (d2 < dMin) dMin = d2;
                }
                const float flor = sat(1.0f - std::sqrt(dMin) / 0.13f);      // 1 en el florete, 0 en la grieta
                Color col = mezcla(DISCO[e][0], DISCO[e][1], flor * (1.0f - 0.35f * r));
                // Los estambres/el polen: un anillo por fuera (los floretes ya abiertos).
                if (r > 0.55f && flor > 0.6f && ruido(i, j, 77u + (uint32_t)e) > 0.45f) col = mezcla(col, DISCO[e][2], 0.75f);
                if (e == NOCHEBUENA && ruido(i, j, 77u) > 0.86f) col = DISCO[e][2];         // las glandulas
                pon(px, c * CELDA + i, f * CELDA + j, por(col, 0.80f + 0.20f * (1.0f - r * r)), 1.0f);
            }
    }
    {
        int c, f;
        // --- el tallo: verde con FIBRAS (estrias a lo largo), opaco entero ---
        celdaTallo(c, f);
        for (int j = 0; j < CELDA; ++j)
            for (int i = 0; i < CELDA; ++i) {
                const float fibra = 0.80f + 0.20f * ruido(i, 0, 5u);                       // cada columna, su fibra
                const float k = fibra * (0.85f + 0.15f * std::cos((float)i * 1.3f)) * (0.94f + 0.06f * ruido(i, j, 6u));
                pon(px, c * CELDA + i, f * CELDA + j, { 0.20f * k, 0.42f * k, 0.12f * k }, 1.0f);
            }
        // --- el boton: un gajo de capullo, verde con su nervio ---
        celdaBoton(c, f);
        for (int j = 1; j < CELDA - 1; ++j)
            for (int i = 1; i < CELDA - 1; ++i) {
                const float s = (float)(j - 1) / (float)(CELDA - 3);
                const float t = ((float)i + 0.5f - CELDA * 0.5f) / (CELDA * 0.5f - 1.5f);
                float k = (0.86f + 0.14f * ruido(i, j, 9u)) * (0.80f + 0.25f * s);
                if (std::fabs(t) < 0.10f) k *= 1.15f;
                k *= 1.0f - 0.15f * t * t;
                pon(px, c * CELDA + i, f * CELDA + j, { 0.24f * k, 0.48f * k, 0.14f * k }, 1.0f);
            }
        // --- el sepalo: lanceolado, verde, nervio claro y punta mas palida ---
        celdaSepalo(c, f);
        for (int j = 1; j < CELDA - 1; ++j)
            for (int i = 1; i < CELDA - 1; ++i) {
                const float s = (float)(j - 1) / (float)(CELDA - 3);
                const float t = ((float)i + 0.5f - CELDA * 0.5f) / (CELDA * 0.5f - 1.5f);
                if (std::fabs(t) > anchoSepalo(s)) continue;
                float k = (0.85f + 0.15f * ruido(i, j, 13u)) * (0.78f + 0.30f * s);
                if (std::fabs(t) < 0.09f) k *= 1.2f;
                pon(px, c * CELDA + i, f * CELDA + j, { 0.20f * k, 0.44f * k, 0.13f * k }, 1.0f);
            }
    }
}

// ---------------------------------------------------------------------------
// LA GEOMETRIA
// ---------------------------------------------------------------------------
// Un cuadrilatero: cuatro esquinas (en la celda: 0..1 a lo ancho, 0 = suelo),
// su UV en el atlas (0..1) y el peso del viento de cada esquina (0..1).
// ⭐ 2026-12-15: y su ANCLA (a que altura del tallo va cosida cada esquina,
// en bloques sobre la raiz) y de que PARTE es (para los tests). Follaje3D
// usa el mismo cuadro y no toca ni ancla ni parte.
enum Parte { TALLO = 0, HOJA = 1, CABEZA = 2 };
struct Cuadro {
    float p[4][3];
    float uv[4][2];
    float peso[4];
    float brillo;
    float ancla[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    int parte = TALLO;
    int pieza = 0;          // las esquinas de la misma pieza (una hoja, la cabeza) comparten numero
};

namespace detalle {
struct V3 { float x, y, z; };
inline V3 operator+(V3 a, V3 b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
inline V3 operator-(V3 a, V3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
inline V3 operator*(V3 a, float k) { return { a.x * k, a.y * k, a.z * k }; }
inline V3 cruz(V3 a, V3 b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
inline V3 unit(V3 a) { const float l = std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); return l > 1e-9f ? a * (1.0f / l) : V3{ 0.0f, 1.0f, 0.0f }; }
inline float azar(uint32_t& s) { s = s * 1664525u + 1013904223u; return (float)(s >> 8) / 16777216.0f; }
// La UV de un punto (a lo ancho t -1..1, a lo largo s 0..1) de una celda.
inline void uvCelda(int c, int f, float t, float s, float& u, float& v) {
    const float m = 1.0f / (float)CELDA;             // un texel de margen
    const float w = 1.0f / 4.0f - 2.0f * m;
    u = (float)c / 4.0f + m + (t * 0.5f + 0.5f) * w;
    v = (float)f / 4.0f + m + s * w;
}
// El semiancho que de verdad ocupa la textura a la altura s de la pieza (lo
// mas ancho de su silueta, con un pelo de margen): la geometria abraza la
// forma en vez de pagar un rectangulo de recorte transparente.
// (Lo opaco a lo ancho es |t| <= ancho(s, t): se busca el |t| mayor que cumple.)
// `vano`: el largo del tramo (en s) a cada lado del anillo. El ancho entre dos
// anillos se interpola en linea recta, asi que el anillo toma lo mas ancho de
// todo su vano: si no, un tramo unico de una ligula puntiaguda (ancho 0 en
// la base y en la punta) quedaba en una astilla y recortaba la textura.
template <class F> inline float envolvente(F&& ancho, float s, float vano) {
    constexpr int N = 24, NS = 6;
    float m = 0.0f;
    for (int j = 0; j <= NS; ++j) {
        float ss = s - vano + 2.0f * vano * (float)j / NS;
        if (ss < 0.0f || ss > 1.0f) continue;
        for (int k = 0; k <= N; ++k) {
            const float t = (float)k / N;
            if (t > m && (t <= ancho(ss, t) || t <= ancho(ss, -t))) m = t;
        }
    }
    m += 1.0f / N + 0.03f;
    return m > 1.0f ? 1.0f : m;
}
} // namespace detalle

// La flor entera. `especie` y `abierta` de Compuesto::Flor; `H` su alto (en
// bloques); `giro` en radianes; `semilla` para que no haya dos iguales;
// `detalle` 2 = todo (hasta ~28 m), 1 = lo justo (hasta ~56 m).
//
// MEDIDO (2026-12-15, cuadros por flor, una cara; el mallador los dobla;
// test "cuantos cuadros"):
//                   detalle 2 (<28 m)   detalle 1 (28-56 m)
//   cempasuchil        109 -> 135          59 -> 38
//   nochebuena          73 ->  98          41 -> 26
//   cosmos              61 ->  93          31 -> 21
//   dalia              113 -> 143          59 -> 39
//   boton            35-39 ->  55          21 -> 13-17
// El anillo 1 tiene 3 veces el area del 2: en total, menos cuadros que antes.
inline void construirFlor(int especie, bool abierta, float H, float giro, uint32_t semilla, int detalleNivel,
                          std::vector<Cuadro>& out) {
    using namespace detalle;
    out.clear();
    if (H <= 0.02f) return;
    const bool fino = detalleNivel >= 2;
    uint32_t s = semilla * 2654435761u + 0x9E3779B9u;
    const float pesoDe = 1.0f / (H + 0.05f);
    auto peso = [&](float y) { const float w = y * pesoDe; return w < 0.0f ? 0.0f : (w > 1.0f ? 1.0f : w); };
    int piezaActual = 0;
    // Un cuadro: esquinas, celda, (t, s) de cada esquina, brillo, y el ancla:
    // `anc` < 0 = cada esquina a su propia altura (el tallo, que se curva);
    // si no, la de toda la pieza (se mueve rigida).
    auto cuadro = [&](V3 a, V3 b, V3 c, V3 d, int celC, int celF, const float T[4][2], float brillo, float anc, Parte parte) {
        Cuadro q;
        const V3 P[4] = { a, b, c, d };
        for (int i = 0; i < 4; ++i) {
            q.p[i][0] = P[i].x; q.p[i][1] = P[i].y; q.p[i][2] = P[i].z;
            uvCelda(celC, celF, T[i][0], T[i][1], q.uv[i][0], q.uv[i][1]);
            q.peso[i] = peso(P[i].y);
            const float an = anc < 0.0f ? P[i].y : anc;
            q.ancla[i] = an < 0.0f ? 0.0f : an;
        }
        q.brillo = brillo;
        q.parte = parte;
        q.pieza = piezaActual;
        out.push_back(q);
    };
    // El eje del tallo: del centro de la celda, arqueandose hacia `giro`.
    const float lean = 0.05f * H + 0.04f * azar(s);
    const float dx = std::cos(giro), dz = std::sin(giro);
    auto eje = [&](float y) -> V3 {
        const float t = y / H;
        return { 0.5f + dx * lean * t * t, y, 0.5f + dz * lean * t * t };
    };
    const float altoTallo = abierta ? H * 0.97f : H * 0.90f;
    const float r0 = 0.020f + 0.012f * H, r1 = r0 * 0.55f;
    // --- EL TALLO: 5 caras y 5 tramos de cerca (3 y 2 de lejos), se afina ---
    {
        int cT, fT;
        celdaTallo(cT, fT);
        const int TRAMOS = fino ? 4 : 2, LADOS = fino ? 5 : 3;
        for (int k = 0; k < TRAMOS; ++k) {
            const float ya = altoTallo * (float)k / TRAMOS, yb = altoTallo * (float)(k + 1) / TRAMOS;
            const float ra = r0 + (r1 - r0) * (float)k / TRAMOS, rb = r0 + (r1 - r0) * (float)(k + 1) / TRAMOS;
            const V3 ca = eje(ya), cb = eje(yb);
            for (int l = 0; l < LADOS; ++l) {
                const float a0 = 6.2832f * (float)l / LADOS, a1 = 6.2832f * (float)(l + 1) / LADOS;
                const V3 p0 = ca + V3{ std::cos(a0) * ra, 0.0f, std::sin(a0) * ra };
                const V3 p1 = ca + V3{ std::cos(a1) * ra, 0.0f, std::sin(a1) * ra };
                const V3 p2 = cb + V3{ std::cos(a1) * rb, 0.0f, std::sin(a1) * rb };
                const V3 p3 = cb + V3{ std::cos(a0) * rb, 0.0f, std::sin(a0) * rb };
                const float tl0 = -1.0f + 2.0f * (float)l / LADOS, tl1 = -1.0f + 2.0f * (float)(l + 1) / LADOS;
                const float sa = (float)k / TRAMOS, sb = (float)(k + 1) / TRAMOS;
                const float T[4][2] = { { tl0, sa }, { tl1, sa }, { tl1, sb }, { tl0, sb } };
                cuadro(p0, p1, p2, p3, cT, fT, T, 0.78f + 0.22f * std::cos(a0 + 3.14159f / LADOS - 0.8f), -1.0f, TALLO);
            }
        }
    }
    // --- LAS HOJAS: opuestas-decusadas o en espiral aurea; peciolo y limbo ---
    {
        int cH, fH, cT, fT;
        celdaHoja(especie, cH, fH);
        celdaTallo(cT, fT);
        const bool opuestas = especie != NOCHEBUENA;
        int n = especie == NOCHEBUENA ? 7 : 6;
        if (!abierta) n = 4;
        if (!fino) n = opuestas ? (n >= 4 ? 4 : 2) : (n + 1) / 2;
        float largo = 1.2f * (especie == NOCHEBUENA ? 0.30f : (especie == COSMOS ? 0.22f : 0.20f)) * H;
        if (largo > 0.34f) largo = 0.34f;
        const float ancho = largo * (especie == COSMOS ? 0.45f : (especie == NOCHEBUENA ? 0.42f : 0.36f));
        const int TR = fino ? 2 : 1;
        float ang = giro + azar(s) * 6.2832f;
        const int nudos = opuestas ? n / 2 : n;
        for (int k = 0; k < n; ++k) {
            const int nudoK = opuestas ? k / 2 : k;
            if (opuestas) ang += (k & 1) ? 3.14159f : (k == 0 ? 0.0f : 3.14159f + 1.5708f);   // el par, y el siguiente a 90 grados
            else ang += 2.39996f;                                                               // el angulo aureo
            const float y = H * (0.10f + 0.55f * ((float)nudoK + 0.5f) / (float)nudos) * (abierta ? 1.0f : 0.85f);
            // Las de abajo, mayores (la planta las echo antes).
            const float L = largo * (1.08f - 0.25f * (float)nudoK / (float)(nudos > 1 ? nudos - 1 : 1)) * (0.9f + 0.2f * azar(s));
            const V3 nudo = eje(y);
            const V3 dir{ std::cos(ang), 0.0f, std::sin(ang) };      // hacia fuera
            const V3 lado0{ -dir.z, 0.0f, dir.x };
            const float sube = 0.50f + 0.30f * azar(s);              // sale hacia arriba...
            const float cae = 0.85f + 0.35f * azar(s);               // ...y se vence hacia la punta (rad a lo largo)
            const float torsion = (azar(s) - 0.5f) * 0.6f;           // y se tuerce un poco
            const float pliegue = 0.30f;                             // la V del nervio (los bordes suben)
            ++piezaActual;
            const float anc = y;                                     // TODA la hoja va cosida a su nudo
            // El peciolo: del tallo a la base del limbo (una cinta fina).
            V3 base = nudo + dir * r0;
            if (fino) {
                const V3 finP = base + dir * (L * 0.16f) + V3{ 0.0f, L * 0.10f, 0.0f };
                const float wp = r1 * 0.9f;
                const float T[4][2] = { { -0.3f, 0.0f }, { 0.3f, 0.0f }, { 0.3f, 1.0f }, { -0.3f, 1.0f } };
                cuadro(base + lado0 * -wp, base + lado0 * wp, finP + lado0 * (wp * 0.7f), finP + lado0 * (-wp * 0.7f), cT, fT, T, 0.85f, anc, HOJA);
                base = finP;
            }
            // El limbo: TR tramos por el nervio, cada uno en dos mitades. En
            // cada anillo (s) del nervio: su tangente (sube y se vence), el
            // ancho girado por la torsion y la normal de la cara de arriba.
            auto anillo = [&](float ss, V3& ld, V3& nr) {
                const float elev = sube - cae * ss;
                const V3 tg = unit(dir * std::cos(elev) + V3{ 0.0f, std::sin(elev), 0.0f });
                const V3 n0 = unit(cruz(lado0, tg));
                const float tw = torsion * ss;
                ld = lado0 * std::cos(tw) + n0 * std::sin(tw);
                nr = unit(cruz(ld, tg));
            };
            auto envH = [&](float ss) { return envolvente([&](float s2, float t2) { return anchoHoja(especie, s2, t2); }, ss, 0.5f / TR); };
            V3 m = base, ladoA, nA;
            anillo(0.0f, ladoA, nA);
            float gA = envH(0.0f);
            for (int t = 0; t < TR; ++t) {
                const float sa = (float)t / TR, sb = (float)(t + 1) / TR, smid = 0.5f * (sa + sb);
                const float elev = sube - cae * smid;
                const V3 mB = m + unit(dir * std::cos(elev) + V3{ 0.0f, std::sin(elev), 0.0f }) * (L * (sb - sa));
                V3 ladoB, nB;
                anillo(sb, ladoB, nB);
                const float gB = envH(sb);
                const float wA = gA * ancho * 0.5f, wB = gB * ancho * 0.5f;
                const V3 bIA = m + ladoA * wA + nA * (pliegue * wA), bDA = m + ladoA * -wA + nA * (pliegue * wA);
                const V3 bIB = mB + ladoB * wB + nB * (pliegue * wB), bDB = mB + ladoB * -wB + nB * (pliegue * wB);
                const float luz = 0.88f + 0.12f * smid;
                const float TI[4][2] = { { 0.0f, sa }, { 0.0f, sb }, { gB, sb }, { gA, sa } };
                cuadro(m, mB, bIB, bIA, cH, fH, TI, 0.97f * luz, anc, HOJA);
                const float TD[4][2] = { { -gA, sa }, { -gB, sb }, { 0.0f, sb }, { 0.0f, sa } };
                cuadro(bDA, bDB, mB, m, cH, fH, TD, 0.84f * luz, anc, HOJA);
                m = mB; ladoA = ladoB; nA = nB; gA = gB;
            }
        }
    }
    const float yCab = altoTallo;
    const V3 cabeza = eje(yCab);
    ++piezaActual;                                   // la cabeza (o el boton): UNA pieza
    // El marco de la cabezuela: mira hacia arriba y un poco hacia donde se arquea.
    const V3 arriba = unit(V3{ dx * 0.30f, 1.0f, dz * 0.30f });
    const V3 e1 = unit(cruz(arriba, V3{ 0.0f, 0.0f, 1.0f }));
    const V3 e2 = cruz(e1, arriba);
    auto enPlano = [&](float a) { return e1 * std::cos(a) + e2 * std::sin(a); };
    // --- SIN ABRIR: el boton ---
    if (!abierta) {
        int cB, fB, cS, fS;
        celdaBoton(cB, fB);
        celdaSepalo(cS, fS);
        const float r = 0.035f + 0.03f * H, alto = r * 2.2f;
        if (!fino) {                                 // de lejos: tres gajos cruzados
            for (int k = 0; k < 3; ++k) {
                const V3 d = enPlano(giro + 1.0472f * (float)k) * r;
                const float T[4][2] = { { -1.0f, 0.0f }, { 1.0f, 0.0f }, { 1.0f, 1.0f }, { -1.0f, 1.0f } };
                // (Afinado hacia la punta: el atlas del boton es opaco entero.)
                cuadro(cabeza - d * 0.55f, cabeza + d * 0.55f, cabeza + d * 0.08f + arriba * alto, cabeza - d * 0.08f + arriba * alto, cB, fB, T, 0.95f, yCab, CABEZA);
            }
            return;
        }
        // De cerca: un ovoide de 5 gajos (la base estrecha, lo ancho a un 40 %,
        // la punta cerrada) y sus 5 sepalos abrazandolo.
        constexpr int G = 5;
        const float AN[3] = { 0.0f, 0.40f, 1.0f }, RA[3] = { 0.45f, 1.0f, 0.0f };
        for (int g = 0; g < G; ++g) {
            const float a0 = giro + 6.2832f * (float)g / G, a1 = giro + 6.2832f * (float)(g + 1) / G;
            for (int k = 0; k < 2; ++k) {
                const V3 A0 = cabeza + arriba * (alto * AN[k]) + enPlano(a0) * (r * RA[k]);
                const V3 A1 = cabeza + arriba * (alto * AN[k]) + enPlano(a1) * (r * RA[k]);
                const V3 B1 = cabeza + arriba * (alto * AN[k + 1]) + enPlano(a1) * (r * RA[k + 1]);
                const V3 B0 = cabeza + arriba * (alto * AN[k + 1]) + enPlano(a0) * (r * RA[k + 1]);
                const float T[4][2] = { { -1.0f, AN[k] }, { 1.0f, AN[k] }, { 1.0f, AN[k + 1] }, { -1.0f, AN[k + 1] } };
                cuadro(A0, A1, B1, B0, cB, fB, T, 0.80f + 0.20f * std::cos(a0 - 0.8f), yCab, CABEZA);
            }
            const float am = giro + 6.2832f * ((float)g + 0.5f) / G;
            const V3 sd = enPlano(am), sl = enPlano(am + 1.5708f);
            const V3 sb0 = cabeza + sd * (r * 0.50f), sp = cabeza + sd * (r * 1.12f) + arriba * (alto * 0.62f);
            const float ws = r * 0.45f;
            const float T[4][2] = { { -1.0f, 0.0f }, { 1.0f, 0.0f }, { 0.2f, 1.0f }, { -0.2f, 1.0f } };
            cuadro(sb0 - sl * ws, sb0 + sl * ws, sp + sl * (ws * 0.2f), sp - sl * (ws * 0.2f), cS, fS, T, 0.9f, yCab, CABEZA);
        }
        return;
    }
    // --- LA FLOR: coronas de petalos ---
    struct Corona { int n; float largo, ancho, alza; int tramos; bool concava; float vence; };   // alza: 0 tumbado, 1 de pie
    Corona cor[4];
    int nCor = 0;
    // (Un poco mayor que la real: a la escala del juego, 60 cm por bloque, se leeria como un punto.)
    const float R = 1.35f * (especie == NOCHEBUENA ? 0.30f : (especie == COSMOS ? 0.17f : 0.15f)) * (0.55f + 0.45f * H);
    switch (especie) {
        case CEMPASUCHIL:       // pompon: coronas cortas, rizadas, cada vez mas de pie
            cor[nCor++] = { 11, R * 0.95f, R * 0.58f, 0.18f, 2, true,  0.55f };
            cor[nCor++] = { 9,  R * 0.78f, R * 0.54f, 0.45f, 1, true,  0.45f };
            cor[nCor++] = { 7,  R * 0.58f, R * 0.48f, 0.70f, 1, false, 0.30f };
            cor[nCor++] = { 5,  R * 0.38f, R * 0.42f, 0.90f, 1, false, 0.20f };
            break;
        case NOCHEBUENA:        // bracteas grandes, la punta vencida
            cor[nCor++] = { 7, R * 1.00f, R * 0.42f, 0.10f, 2, true, 0.55f };
            cor[nCor++] = { 5, R * 0.70f, R * 0.36f, 0.28f, 2, false, 0.40f };
            break;
        case COSMOS:            // una corona de 8 ligulas anchas, casi planas
            cor[nCor++] = { 8, R * 1.00f, R * 0.44f, 0.12f, 2, true, 0.35f };
            break;
        default:                // dalia: muchas ligulas puntiagudas, las de fuera reflejas
            cor[nCor++] = { 12, R * 1.00f, R * 0.32f, 0.08f, 2, true,  0.70f };
            cor[nCor++] = { 10, R * 0.85f, R * 0.31f, 0.35f, 1, true,  0.45f };
            cor[nCor++] = { 8,  R * 0.65f, R * 0.29f, 0.60f, 1, false, 0.30f };
            cor[nCor++] = { 6,  R * 0.45f, R * 0.27f, 0.85f, 1, false, 0.20f };
            break;
    }
    int cP, fP;
    celdaPetalo(especie, cP, fP);
    // --- el involucro: una copa de sepalos verdes bajo la cabezuela ---
    if (fino && especie != NOCHEBUENA) {
        int cS, fS;
        celdaSepalo(cS, fS);
        const int NS = 6;
        const float rIn = r1 * 1.2f, rOut = R * (especie == CEMPASUCHIL ? 0.32f : 0.26f);
        const float hBaja = R * (especie == CEMPASUCHIL ? 0.42f : 0.20f);   // el de cempasuchil es un tubo alto
        for (int k = 0; k < NS; ++k) {
            const float a = giro + 6.2832f * ((float)k + 0.5f) / NS;
            const V3 d = enPlano(a), l = enPlano(a + 1.5708f);
            const V3 pb = cabeza - arriba * hBaja + d * rIn, pt = cabeza + arriba * (R * 0.04f) + d * rOut;
            const float wb = rIn * 0.9f, wt = rOut * 0.62f;
            const float T[4][2] = { { -0.6f, 0.0f }, { 0.6f, 0.0f }, { 1.0f, 0.95f }, { -1.0f, 0.95f } };
            cuadro(pb - l * wb, pb + l * wb, pt + l * wt, pt - l * wt, cS, fS, T, 0.80f, yCab, CABEZA);
        }
    }
    for (int k = 0; k < nCor; ++k) {
        const Corona& c = cor[k];
        // De lejos la mitad, pero nunca menos de 6 (el cosmos de 4 ligulas era una helice).
        int n = fino ? c.n : (c.n + 1) / 2;
        if (n < 6) n = c.n < 6 ? c.n : 6;
        const int TR = fino ? c.tramos : 1;
        const bool concava = fino && c.concava;
        const float desfase = azar(s) * 6.2832f + (float)k * 0.5f;
        const float yBase = (float)k * R * 0.06f;
        const float rBase = R * (especie == COSMOS ? 0.20f : (especie == NOCHEBUENA ? 0.10f : 0.12f * (1.0f - 0.2f * (float)k)));
        const float br = 0.86f + 0.14f * (float)k / (float)(nCor > 1 ? nCor - 1 : 1);
        for (int i = 0; i < n; ++i) {
            const float a = desfase + 6.2832f * (float)i / (float)n + (azar(s) - 0.5f) * 0.15f;
            const V3 dir = enPlano(a);
            const V3 lado = enPlano(a + 1.5708f);
            const float alza = (c.alza + (azar(s) - 0.5f) * 0.12f) * 1.4f;   // rad sobre el plano de la cabezuela
            const float vence = c.vence * (0.8f + 0.4f * azar(s));
            const float L = c.largo * (0.9f + 0.2f * azar(s));
            const float cubeta = 0.30f + 0.15f * azar(s);                    // lo concava que es
            const V3 base = cabeza + arriba * yBase + dir * rBase;
            V3 m = base;
            float gAnt = envolvente([&](float ss, float tt) { return anchoPetalo(especie, ss, tt); }, 0.0f, 0.5f / TR);
            V3 nAnt = unit(cruz(lado, unit(dir * std::cos(alza) + arriba * std::sin(alza))));
            for (int t = 0; t < TR; ++t) {
                const float sa = (float)t / TR, sb = (float)(t + 1) / TR, smid = 0.5f * (sa + sb);
                // De la base sale con su alza y se vence hacia la punta: la ligula se arquea.
                const float elev = alza - vence * smid * (TR > 1 ? 1.0f : 0.6f);
                const V3 tang = unit(dir * std::cos(elev) + arriba * std::sin(elev));
                const V3 mB = m + tang * (L * (sb - sa));
                const V3 nB = unit(cruz(lado, tang));                       // la cara de arriba del petalo
                const float gB = envolvente([&](float ss, float tt) { return anchoPetalo(especie, ss, tt); }, sb, 0.5f / TR);
                const float wA = c.ancho * 0.5f * gAnt, wB = c.ancho * 0.5f * gB;
                if (concava) {
                    const V3 bIA = m + lado * wA + nAnt * (cubeta * wA), bDA = m + lado * -wA + nAnt * (cubeta * wA);
                    const V3 bIB = mB + lado * wB + nB * (cubeta * wB), bDB = mB + lado * -wB + nB * (cubeta * wB);
                    const float TI[4][2] = { { 0.0f, sa }, { 0.0f, sb }, { gB, sb }, { gAnt, sa } };
                    cuadro(m, mB, bIB, bIA, cP, fP, TI, br, yCab, CABEZA);
                    const float TD[4][2] = { { -gAnt, sa }, { -gB, sb }, { 0.0f, sb }, { 0.0f, sa } };
                    cuadro(bDA, bDB, mB, m, cP, fP, TD, br * 0.90f, yCab, CABEZA);
                } else {
                    const float T[4][2] = { { -gAnt, sa }, { gAnt, sa }, { gB, sb }, { -gB, sb } };
                    cuadro(m + lado * -wA, m + lado * wA, mB + lado * wB, mB + lado * -wB, cP, fP, T, br, yCab, CABEZA);
                }
                m = mB; gAnt = gB; nAnt = nB;
            }
        }
    }
    // --- el disco (o los ciatios): una cupula de floretes ---
    {
        int cD, fD;
        celdaDisco(especie, cD, fD);
        const float rd = especie == COSMOS ? R * 0.28f : (especie == NOCHEBUENA ? R * 0.18f : R * 0.22f);
        const float yd = (float)nCor * R * 0.06f + (especie == CEMPASUCHIL || especie == DALIA ? R * 0.30f : R * 0.05f);
        const V3 c = cabeza + arriba * yd;
        if (fino) {
            const int NR = 5;
            const V3 cima = c + arriba * (rd * (especie == COSMOS ? 0.45f : 0.60f));
            for (int k = 0; k < NR; ++k) {
                const float a0 = giro + 6.2832f * (float)k / NR, a1 = giro + 6.2832f * (float)(k + 1) / NR;
                const V3 p0 = c + enPlano(a0) * rd, p1 = c + enPlano(a1) * rd;
                const float T[4][2] = { { std::cos(a0 - giro), 0.5f + 0.5f * std::sin(a0 - giro) },
                                        { std::cos(a1 - giro), 0.5f + 0.5f * std::sin(a1 - giro) },
                                        { 0.0f, 0.5f }, { 0.0f, 0.5f } };
                cuadro(p0, p1, cima, cima, cD, fD, T, 0.92f + 0.08f * std::cos(a0 - 0.8f), yCab, CABEZA);
            }
        } else {
            const float T[4][2] = { { -1.0f, 0.0f }, { 1.0f, 0.0f }, { 1.0f, 1.0f }, { -1.0f, 1.0f } };
            cuadro(c - e1 * rd - e2 * rd, c + e1 * rd - e2 * rd, c + e1 * rd + e2 * rd, c - e1 * rd + e2 * rd, cD, fD, T, 1.0f, yCab, CABEZA);
        }
    }
}

// El codigo del viento en la U (ver TerrenoGL.h): u + celda entera 1..15.
// (Lo sigue usando el follaje de los arboles, Follaje3D.h.)
inline float uConPeso(float u, float peso) {
    int k = (int)std::lround(peso * 14.0f) + 1;       // 1..15 (0 = "sin codigo")
    if (k < 1) k = 1;
    if (k > 15) k = 15;
    return u + (float)k;
}

// ============================================================================
// ⭐ EL ESQUELETO EN LA U (2026-12-15): raiz + ancla de cada vertice
// ============================================================================
// u + 1 + ancla + 64 * desp, con
//   ancla 0..63: la altura en el tallo a la que va cosido, cada 1/32 de bloque
//   desp  0..35: (dx+1) + 3*(dz+1) + 9*(dy+1): cuanto hay que restar a la
//                celda del vertice (floor de su posicion) para dar con la de la
//                raiz. dx, dz en -1..1 y dy en -1..2 (la flor no pasa de ahi).
// El mayor codigo es 2304: a esa magnitud el float guarda la U con 2,4e-4 de
// paso, 32 veces menos que un texel del atlas (1/128).
constexpr float PASO_ANCLA = 1.0f / 32.0f;
constexpr int N_ANCLA = 64;
// La longitud del tramo que se curva (encima, el tallo sigue recto).
constexpr float L0_DOBLEZ = 0.45f;
// Cuanto se dobla como mucho (rad): 75 grados, casi tumbada bajo el pie.
constexpr float DOBLEZ_MAX = 1.30f;

// `vx, vy, vz`: la posicion del vertice TAL CUAL va al VBO (float); `cx, cy,
// cz`: la esquina de la celda de la flor (enteros). Mismo floor que el shader.
inline float uFlora(float u, float ancla, float vx, float vy, float vz, float cx, float cy, float cz) {
    auto clampi = [](int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); };
    const int ox = clampi((int)std::floor(vx) - (int)std::floor(cx), -1, 1);
    const int oy = clampi((int)std::floor(vy) - (int)std::floor(cy), -1, 2);
    const int oz = clampi((int)std::floor(vz) - (int)std::floor(cz), -1, 1);
    const int a = clampi((int)std::lround(ancla / PASO_ANCLA), 0, N_ANCLA - 1);
    const int desp = (ox + 1) + 3 * (oz + 1) + 9 * (oy + 1);
    return u + (float)(1 + a + N_ANCLA * desp);
}
// Lo que hace el shader con esa U (aqui para los tests): la U limpia, la
// raiz (el pie del tallo: centro de su celda, al ras del suelo) y el ancla.
inline void desFlora(float uCod, float px, float py, float pz, float& u, float raiz[3], float& ancla) {
    const float cod = std::floor(uCod);
    u = uCod - cod;
    const float c = cod - 1.0f;
    const float desp = std::floor((c + 0.5f) / 64.0f);
    ancla = (c - desp * 64.0f) * PASO_ANCLA;
    const float oy = std::floor((desp + 0.5f) / 9.0f);
    const float r9 = desp - oy * 9.0f;
    const float oz = std::floor((r9 + 0.5f) / 3.0f);
    const float ox = r9 - oz * 3.0f;
    raiz[0] = std::floor(px) - ox + 1.5f;
    raiz[1] = std::floor(py) - oy + 1.0f;
    raiz[2] = std::floor(pz) - oz + 1.5f;
}

// ⭐ LA FLEXION (espejo EXACTO de doblarFlor en TerrenoGL.h). `o`: el vertice
// respecto a la raiz; `ancla`: su altura de cosido; (bx, bz): la flexion de
// toda la planta (direccion y angulo en radianes, ya limitado). Devuelve la
// posicion respecto a la raiz. Para un ancla fija es una rotacion + una
// traslacion: la pieza NO se deforma.
inline void doblar(const float o[3], float ancla, float bx, float bz, float out[3]) {
    const float ang = std::sqrt(bx * bx + bz * bz);
    const float ddx = ang > 1e-5f ? bx / ang : 1.0f, ddz = ang > 1e-5f ? bz / ang : 0.0f;
    const float kap = (ang > 1e-5f ? ang : 1e-5f) / L0_DOBLEZ;
    const float aa = ancla < L0_DOBLEZ ? ancla : L0_DOBLEZ;
    const float phi = kap * aa;
    const float sh = std::sin(0.5f * phi);
    const float sp = std::sin(phi), cp = std::cos(phi);
    // El eje: un arco de radio 1/kap hasta L0, y recto despues.
    const float resto = ancla - aa;
    const float cd = 2.0f * sh * sh / kap + resto * sp;
    const float cu = sp / kap + resto * cp;
    // El vertice, en el marco del eje en su ancla.
    const float rx = o[0], ry = o[1] - ancla, rz = o[2];
    const float od = rx * ddx + rz * ddz;
    const float lx = rx - ddx * od, lz = rz - ddz * od;
    const float od2 = od * cp + ry * sp;
    const float oy2 = ry * cp - od * sp;
    out[0] = lx + ddx * (cd + od2);
    out[1] = cu + oy2;
    out[2] = lz + ddz * (cd + od2);
}

} // namespace Flora3D
