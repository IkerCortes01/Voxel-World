#pragma once
// ============================================================================
// ⭐ LA MATA DE PASTO EN 3D: HIERBA, HELECHOS Y HOJITAS SOBRE CADA BLOQUE
// ============================================================================
// PEDIDO (2026-12-05): "quiero que añadas al pasto algo nuevo, un modelo 3D de
// hierba del pasto real con helechos y todo con estas texturas como base [...]
// elimina este bloque [Pasto corto] y cambia que todo el pasto tenga estos
// modelos 3D".
//
// QUE ES. Cada bloque de pasto con aire encima lleva una mata: unos planos
// verticales cruzados (como los sprites de siempre, que es lo que aguanta una
// UHD 620) con una textura GENERADA AQUI, sin archivo, de cuatro variantes:
//
//   0  hierba tupida      -- briznas finas, curvas, de base oscura
//   1  helecho            -- frondas arqueadas con pinnas alternas
//   2  hierba con hojitas -- briznas + hojas redondas tipo trebol/hiedra
//   3  mezcla             -- helecho joven, briznas y hojarasca seca
//
// DE DONDE SALEN LOS COLORES. MEDIDO sobre las dos imagenes de referencia
// (resourcepacks/Modelos/pasto 3D.png y pasto_2 3D.png, 1536x1024): se
// muestrearon ~19.000 pixeles por imagen y se agruparon por luminancia. Los
// verdes dominantes y la hojarasca son estos (media de las dos imagenes):
//
//   verde-0 sombra   (13,20,1)     verde-3 luz      (108,144,28)
//   verde-1 oscuro   (37,54,3)     verde-4 brillo   (135,172,67)
//   verde-2 medio    (74,104,9)    verde-5 reflejo  (164,200,105)
//   hojarasca        (82,73,27) / (42,37,9)
//
// Los helechos de las fotos son mas claros que la hierba (verde-3/4), la
// hierba va de verde-1 a verde-3, y la base de todo esta en sombra (verde-0).
// Asi lo pinta el generador.
//
// POR QUE NO UN MODELO DE MILES DE TRIANGULOS. Hay una mata por bloque de
// pasto visible: decenas de miles en pantalla. El detalle va en la TEXTURA
// (alfa recortada, 128 px por bloque) y la geometria se queda en 2-3 planos.
// Y por distancia baja: 3 planos cerca y
// 2 en el resto (ver planosDe).
//
// Todo es puro y determinista: la misma posicion da siempre la misma mata.
// No hay estado, no hay memoria por bloque, no toca el guardado.
// ============================================================================

#include <cmath>
#include <cstdint>
#include <vector>

namespace MataPasto {

constexpr int CELDA     = 128;              // px por variante (un bloque)
constexpr int VARIANTES = 4;
constexpr int ANCHO     = CELDA * VARIANTES;
constexpr int ALTO      = CELDA;
constexpr const char* NOMBRE_TEXTURA = "#mata_pasto";

// ----------------------------------------------------------------------------
// LA PALETA (MEDIDO, ver arriba)
// ----------------------------------------------------------------------------
struct RGB { float r, g, b; };
constexpr RGB V0{ 13,  20,   1}, V1{ 37,  54,   3}, V2{ 74, 104,   9},
              V3{108, 144,  28}, V4{135, 172,  67}, V5{164, 200, 105},
              SECA0{ 42, 37, 9}, SECA1{ 82, 73, 27}, SECA2{123, 106, 52};

inline RGB mezclar(RGB a, RGB b, float t) {
    return { a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t };
}

// Azar determinista y barato (xorshift).
struct Azar {
    uint32_t s;
    explicit Azar(uint32_t semilla) : s(semilla ? semilla : 0x9E3779B9u) {}
    uint32_t u() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float f() { return (float)(u() & 0xFFFFFF) / (float)0x1000000; }    // [0,1)
    float r(float a, float b) { return a + (b - a) * f(); }
};

// ----------------------------------------------------------------------------
// EL LIENZO: escribe en una celda del atlas con fila 0 ABAJO (como OpenGL),
// para que "y" crezca hacia arriba igual que la planta.
// ----------------------------------------------------------------------------
struct Lienzo {
    std::vector<unsigned char>& px;
    int celda;
    void punto(int x, int y, RGB c, float a = 1.0f) {
        if (x < 0 || x >= CELDA || y < 0 || y >= ALTO) return;
        unsigned char* p = &px[((size_t)y * ANCHO + (size_t)(celda * CELDA + x)) * 4];
        // Lo que se pinta despues queda DELANTE (pintor): se pisa sin mezclar
        // si es opaco, que es lo que el recorte por alfa necesita.
        if (a >= 0.5f) {
            p[0] = (unsigned char)std::fmin(255.f, std::fmax(0.f, c.r));
            p[1] = (unsigned char)std::fmin(255.f, std::fmax(0.f, c.g));
            p[2] = (unsigned char)std::fmin(255.f, std::fmax(0.f, c.b));
            p[3] = 255;
        }
    }
    // Disco relleno (el "pincel").
    void disco(float cx, float cy, float rad, RGB c) {
        const int x0 = (int)std::floor(cx - rad), x1 = (int)std::ceil(cx + rad);
        const int y0 = (int)std::floor(cy - rad), y1 = (int)std::ceil(cy + rad);
        const float r2 = rad * rad;
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) {
                const float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
                if (dx * dx + dy * dy <= r2) punto(x, y, c);
            }
    }
};

// ----------------------------------------------------------------------------
// UNA BRIZNA: curva cuadratica que se estrecha hacia la punta. La base nace en
// sombra (V0/V1) y la punta sale a la luz: asi se lee la profundidad de la
// mata aunque sea un plano.
// ----------------------------------------------------------------------------
inline void brizna(Lienzo& L, Azar& a, float bx, float alto, float ancho0,
                   RGB base, RGB punta) {
    const float curva = a.r(-0.45f, 0.45f) * alto;      // hacia donde se vence
    const float tx = bx + curva, ty = alto;
    const float mx = bx + curva * 0.15f + a.r(-4.f, 4.f), my = alto * 0.55f;
    const int pasos = (int)(alto * 1.4f) + 4;
    for (int i = 0; i <= pasos; ++i) {
        const float t = (float)i / (float)pasos;
        const float u = 1.0f - t;
        const float x = u * u * bx + 2 * u * t * mx + t * t * tx;
        const float y = u * u * 0.0f + 2 * u * t * my + t * t * ty;
        const float w = ancho0 * (1.0f - t * 0.92f);
        // Nervio central un poco mas claro: da volumen.
        RGB c = mezclar(base, punta, t * t * 0.9f + 0.1f * t);
        L.disco(x, y, w * 0.5f + 0.35f, c);
        if (w > 1.6f) L.punto((int)x, (int)y, mezclar(c, V5, 0.18f));
    }
}

// ----------------------------------------------------------------------------
// UNA FRONDA DE HELECHO: raquis arqueado y pinnas alternas que se acortan
// hacia la punta. Es la silueta que domina las dos imagenes de referencia.
// ----------------------------------------------------------------------------
inline void fronda(Lienzo& L, Azar& a, float bx, float alto, float lado) {
    const float abre = a.r(0.35f, 0.75f) * lado;        // cuanto se abre al lado
    const int pasos = (int)(alto * 1.3f) + 6;
    float px = bx, py = 0;
    const RGB raq = mezclar(V2, V3, 0.4f);
    int alterna = 0;
    for (int i = 1; i <= pasos; ++i) {
        const float t = (float)i / (float)pasos;
        // Arco: sube recto y se vence hacia el lado al final.
        const float x = bx + abre * alto * t * t;
        const float y = alto * (std::sin(t * 1.35f) / std::sin(1.35f)) * (1.0f - 0.18f * t * t);
        L.disco(x, y, 0.9f, raq);
        // Pinnas cada pocos pasos, alternas, perpendiculares al raquis.
        if (t > 0.12f && (i % 3) == 0) {
            const float dx = x - px, dy = y - py;
            const float ln = std::sqrt(dx * dx + dy * dy) + 1e-4f;
            float nx = -dy / ln, ny = dx / ln;                 // normal
            const float s = (alterna++ & 1) ? 1.f : -1.f;
            nx *= s; ny *= s;
            const float largo = (1.0f - t) * alto * 0.36f + 2.5f;
            const RGB c0 = mezclar(V3, V4, a.f());
            // La pinna: hojuela alargada con dientes (segmentos).
            const int seg = (int)largo + 2;
            for (int k = 0; k <= seg; ++k) {
                const float q = (float)k / (float)seg;
                // Se curva hacia la punta de la fronda (dx,dy).
                const float ex = x + nx * largo * q + (dx / ln) * largo * q * q * 0.5f;
                const float ey = y + ny * largo * q + (dy / ln) * largo * q * q * 0.5f;
                const float w = (1.0f - q) * 2.2f + 0.6f + ((k & 1) ? 0.5f : 0.f);
                L.disco(ex, ey, w, mezclar(c0, V5, q * 0.25f));
            }
        }
        px = x; py = y;
    }
}

// Una hoja redonda (trebol, hiedra) con su nervio.
inline void hojita(Lienzo& L, Azar& a, float cx, float cy, float rad) {
    const RGB c = mezclar(V2, V3, a.f());
    L.disco(cx, cy, rad, c);
    L.disco(cx - rad * 0.3f, cy + rad * 0.3f, rad * 0.45f, mezclar(c, V4, 0.35f));
    for (int k = 0; k < (int)rad; ++k) L.punto((int)cx, (int)(cy - rad * 0.6f + k), mezclar(c, V1, 0.6f));
    // El peciolo hasta el suelo.
    for (int y = 0; y < (int)(cy - rad * 0.6f); ++y) L.punto((int)cx + ((y / 5) & 1), y, V1);
}

// Hojarasca seca al pie (las manchas pardas de las fotos).
inline void hojarasca(Lienzo& L, Azar& a, float cx) {
    const RGB c = mezclar(SECA0, SECA2, a.f());
    const float w = a.r(3.f, 6.f);
    for (int k = 0; k < (int)(w * 2); ++k)
        L.disco(cx + k * 0.5f - w * 0.5f, 1.5f + std::sin(k * 0.7f) * 1.2f, 1.4f, c);
}

// ----------------------------------------------------------------------------
// LA TEXTURA ENTERA (ANCHO x ALTO RGBA, fila 0 abajo). Determinista.
// ----------------------------------------------------------------------------
inline void generar(std::vector<unsigned char>& px) {
    px.assign((size_t)ANCHO * ALTO * 4, 0);
    for (int v = 0; v < VARIANTES; ++v) {
        Lienzo L{ px, v };
        Azar a(0xC0FFEEu + (uint32_t)v * 7919u);
        const float H = (float)ALTO;
        switch (v) {
        case 0:   // hierba tupida
            for (int i = 0; i < 46; ++i) {
                const float alto = H * a.r(0.35f, 0.95f);
                brizna(L, a, a.r(8.f, CELDA - 8.f), alto, a.r(2.2f, 4.0f),
                       mezclar(V0, V1, a.f()), mezclar(V2, V4, a.f()));
            }
            break;
        case 1:   // helecho
            for (int i = 0; i < 10; ++i)
                brizna(L, a, a.r(10.f, CELDA - 10.f), H * a.r(0.25f, 0.5f), 2.4f, V1, V3);
            for (int i = 0; i < 5; ++i)
                fronda(L, a, CELDA * 0.5f + a.r(-14.f, 14.f), H * a.r(0.55f, 0.9f),
                       (i & 1) ? 1.f : -1.f);
            break;
        case 2:   // hierba con hojitas
            for (int i = 0; i < 26; ++i)
                brizna(L, a, a.r(8.f, CELDA - 8.f), H * a.r(0.3f, 0.85f), a.r(2.f, 3.4f),
                       mezclar(V0, V1, a.f()), mezclar(V2, V3, a.f()));
            for (int i = 0; i < 9; ++i)
                hojita(L, a, a.r(12.f, CELDA - 12.f), H * a.r(0.12f, 0.4f), a.r(4.5f, 7.5f));
            break;
        default:  // mezcla con hojarasca
            for (int i = 0; i < 5; ++i) hojarasca(L, a, a.r(10.f, CELDA - 10.f));
            for (int i = 0; i < 22; ++i)
                brizna(L, a, a.r(8.f, CELDA - 8.f), H * a.r(0.3f, 0.8f), a.r(2.f, 3.6f),
                       mezclar(V0, V1, a.f()), mezclar(V2, V4, a.f()));
            for (int i = 0; i < 2; ++i)
                fronda(L, a, CELDA * 0.5f + a.r(-20.f, 20.f), H * a.r(0.45f, 0.7f),
                       (i & 1) ? 1.f : -1.f);
            for (int i = 0; i < 4; ++i)
                hojita(L, a, a.r(14.f, CELDA - 14.f), H * a.r(0.1f, 0.3f), a.r(4.f, 6.f));
            break;
        }
        // Las columnas de los bordes, transparentes: con mipmaps y CLAMP, un
        // pixel opaco en el borde sangraria al vecino del atlas.
        for (int y = 0; y < ALTO; ++y)
            for (int x : { 0, 1, CELDA - 2, CELDA - 1 })
                px[((size_t)y * ANCHO + (size_t)(v * CELDA + x)) * 4 + 3] = 0;
    }
    // ⭐ EL COLOR DE LOS PIXELES TRANSPARENTES = el de su vecino opaco.
    // Los mipmaps promedian tambien el RGB de los pixeles con alfa 0; si son
    // negros, la silueta de lejos sale con un halo oscuro. Se rellenan con el
    // verde medio, que es el que mejor casa con todo.
    for (size_t i = 0; i < px.size(); i += 4)
        if (px[i + 3] == 0) { px[i] = (unsigned char)V1.r; px[i + 1] = (unsigned char)V1.g; px[i + 2] = (unsigned char)V1.b; }
}

// ----------------------------------------------------------------------------
// LOS PLANOS DE UNA MATA
// ----------------------------------------------------------------------------
struct Plano {
    float cx, cz;     // centro dentro del voxel (0..1)
    float ang;        // orientacion (radianes)
    float ancho;      // en bloques
    float alto;       // en bloques
    float u0, u1;     // tramo del atlas (variante)
};
constexpr int MAX_PLANOS = 3;

inline uint32_t hashCelda(int wx, int wy, int wz) {
    uint32_t h = (uint32_t)wx * 73856093u ^ (uint32_t)wy * 19349663u ^ (uint32_t)wz * 83492791u;
    h ^= h >> 13; h *= 1274126177u; h ^= h >> 16;
    return h;
}

// `d2` es la distancia horizontal al jugador al cuadrado (bloques^2). Devuelve
// cuantos planos escribio en `out` (0 = sin mata a esa distancia).
//
// Los cortes de distancia son los mismos que usa la copa del ocote (32 / 64)
// mas uno lejano: asi el detalle de la vegetacion baja a la vez en todo el
// paisaje y no se ve una frontera distinta para cada planta.
inline int planosDe(int wx, int wy, int wz, float d2, Plano* out) {
    // ⚠️ NUNCA 0 POR DISTANCIA: la malla de un chunk se hace UNA vez, cuando
    // entra en el radio (lejos), y no se rehace al acercarse. Un corte a 0
    // dejaria sin mata justo el pasto al que el jugador llega andando. Por eso
    // lejos van 2 planos en X (lo que tenia la hierba alta) y solo los chunks
    // mallados cerca -- los que el jugador toca o recorre -- ganan el tercero.
    const int n = (d2 < 24.f * 24.f) ? 3 : 2;

    Azar a(hashCelda(wx, wy, wz));
    a.u();   // (antes: un 8 % sin mata. PEDIDO: "este por todo el bloque de pasto")
    const int variante = (int)(a.u() % (uint32_t)VARIANTES);
    const float alto  = a.r(0.55f, 0.95f);
    const float ang0  = a.r(0.f, 3.14159265f);
    const float cx = 0.5f + a.r(-0.12f, 0.12f), cz = 0.5f + a.r(-0.12f, 0.12f);
    for (int i = 0; i < n; ++i) {
        Plano& p = out[i];
        p.cx = cx; p.cz = cz;
        p.ang = ang0 + (3.14159265f / (float)n) * (float)i;
        p.ancho = a.r(1.0f, 1.25f);
        p.alto  = alto * a.r(0.85f, 1.1f);
        // Cada plano puede llevar otra variante: mezcla hierba y helecho
        // dentro de la misma mata sin texturas nuevas.
        const int var = (i == 0) ? variante : (int)(a.u() % (uint32_t)VARIANTES);
        p.u0 = (float)var / (float)VARIANTES + 0.5f / (float)ANCHO;
        p.u1 = (float)(var + 1) / (float)VARIANTES - 0.5f / (float)ANCHO;
    }
    return n;
}


// ============================================================================
// ⭐⭐ HIERBA 3D DE VERDAD: BRIZNAS CON VOLUMEN Y HELECHOS CON PINNAS
// ============================================================================
// PEDIDO (2026-12-05): "mejora el modelo 3D de las hierbas y que sea realmente
// 3D, no 2.5D o 2D, y que reaccione y se mueva o aplaste con el jugador o
// items y este por todo el bloque de pasto, no solo por bioma, este siempre
// arriba del bloque de pasto".
//
// LO QUE CAMBIA. Los planos cruzados con una foto de hierba encima eran 2.5D:
// de lado se veian como laminas. Ahora cada brizna es GEOMETRIA:
//   - una tira curva (2-3 tramos) que se estrecha hasta la punta,
//   - con seccion en V (nervio central adelantado): tiene volumen y la luz
//     cae distinta en cada mitad, asi que se lee 3D desde cualquier angulo,
//   - y el helecho es un raquis arqueado con PINNAS a los dos lados, cada una
//     su propio quad inclinado.
// El color sale de la geometria y del tinte del bioma; la textura (#hoja_pasto)
// es OPACA -- sin recorte por alfa --, asi que entra en el programa macizo del
// terreno y la GPU descarta lo tapado antes de pintarlo (early-Z).
//
// CUANTO DETALLE Y DONDE (nivelPorDistancia). El mallado se rehace cuando un
// chunk cambia de anillo (World::actualizarDetalleMata), asi que el pasto que
// el jugador pisa SIEMPRE es el de detalle completo:
//   3  hasta ~28 bloques  10 briznas en V, 2-3 tramos, helechos con pinnas
//   2  hasta ~56          6 briznas planas de un tramo
//   1  hasta ~96          2 planos cruzados (la textura de siempre)
//   0  mas lejos          nada: a esa distancia lo pinta la niebla y la
//                         textura del suelo, y no se paga ni un vertice.
//
// PRESUPUESTO (calculado, no medido todavia): anillo 3 = ~10 chunks x 256
// columnas x ~45 quads = ~460.000 vertices; anillo 2 ~150.000; anillo 1
// ~150.000. Menos que la mata vieja en todo el radio 32 (16 vertices por
// columna hasta 512 bloques).
// ============================================================================

constexpr const char* NOMBRE_HOJA = "#hoja_pasto";
constexpr int LADO_HOJA = 128;

// La textura de la hoja: mitad izquierda (u 0..0.5) la brizna vista de frente
// -- bordes en sombra, nervio claro, estrias --; mitad derecha (u 0.5..1) la
// pinna del helecho a lo largo (base a punta). Verde muy claro: el color de
// verdad lo pone el tinte del bioma en el vertice, igual que al suelo.
inline void generarHoja(std::vector<unsigned char>& px) {
    px.assign((size_t)LADO_HOJA * LADO_HOJA * 4, 255);
    Azar a(0x5EEDu);
    float estria[LADO_HOJA];
    for (float& e : estria) e = 0.92f + 0.08f * a.f();
    for (int y = 0; y < LADO_HOJA; ++y)
        for (int x = 0; x < LADO_HOJA; ++x) {
            const float u = (x + 0.5f) / (float)LADO_HOJA;
            float b, r, g, bl;
            if (u < 0.5f) {
                const float s = u / 0.5f;                       // 0..1 de borde a borde
                const float centro = 1.0f - std::fabs(s - 0.5f) * 2.0f;
                b = 0.70f + 0.30f * centro;
                if (std::fabs(s - 0.5f) < 0.05f) b += 0.08f;    // el nervio
                b *= estria[x];
                r = 0.80f; g = 0.93f; bl = 0.60f;
            } else {
                const float s = (u - 0.5f) / 0.5f;              // de la base a la punta
                b = 0.74f + 0.26f * s;
                if ((x % 9) == 0) b *= 0.88f;                   // venas
                b *= 0.95f + 0.05f * estria[(x * 7) % LADO_HOJA];
                r = 0.76f; g = 0.94f; bl = 0.56f;
            }
            unsigned char* p = &px[((size_t)y * LADO_HOJA + x) * 4];
            p[0] = (unsigned char)std::fmin(255.f, r * b * 255.f);
            p[1] = (unsigned char)std::fmin(255.f, g * b * 255.f);
            p[2] = (unsigned char)std::fmin(255.f, bl * b * 255.f);
            p[3] = 255;
        }
}

// Anillo de detalle segun la distancia horizontal (bloques) del jugador al
// centro del chunk. `margen` desplaza los cortes (histeresis, ver World).
inline int nivelPorDistancia(float d, float margen = 0.0f) {
    if (d <= 28.0f + margen) return 3;
    if (d <= 56.0f + margen) return 2;
    if (d <= 96.0f + margen) return 1;
    return 0;
}

// Un vertice de la mata. `luz`: sombreado propio (cara de la V, oclusion de la
// base). `seco`: 0 verde, 1 paja -- el mallador mezcla el tinte hacia paja.
struct VtxH { float x, y, z, u, v, luz, seco; };

// Construye la mata de una columna. `emitir(const VtxH (&q)[4], bool tarjeta)`
// recibe cada quad; tarjeta = usa la textura vieja de planos (#mata_pasto).
template <class F>
// conBriznas = false: sin las briznas (las pone el cesped denso de la GPU,
// CespedDenso.h); los helechos y la hojarasca siguen.
inline void construir(int nivel, float wx, float yBase, float wz, F&& emitir, bool conBriznas = true) {
    if (nivel <= 0) return;
    Azar a(hashCelda((int)std::floor(wx), (int)std::floor(yBase * 8.0f), (int)std::floor(wz)));
    constexpr float PI2 = 6.2831853f;

    if (nivel == 1) {
        // Lejos: los planos cruzados de siempre (la mata vieja).
        Plano pl[MAX_PLANOS];
        const int np = planosDe((int)std::floor(wx), (int)std::floor(yBase), (int)std::floor(wz), 1e9f, pl);
        for (int i = 0; i < np; ++i) {
            const Plano& p = pl[i];
            const float hx = std::cos(p.ang) * p.ancho * 0.5f, hz = std::sin(p.ang) * p.ancho * 0.5f;
            const float y1 = yBase + p.alto * 0.8f;
            const VtxH q[4] = {
                { wx + p.cx - hx, yBase, wz + p.cz - hz, p.u0, 0.0f, 0.78f, 0.0f },
                { wx + p.cx + hx, yBase, wz + p.cz + hz, p.u1, 0.0f, 0.78f, 0.0f },
                { wx + p.cx + hx, y1,    wz + p.cz + hz, p.u1, 1.0f, 1.0f,  0.0f },
                { wx + p.cx - hx, y1,    wz + p.cz - hz, p.u0, 1.0f, 1.0f,  0.0f } };
            emitir(q, true);
        }
        return;
    }

    const bool cerca = (nivel >= 3);
    const bool helecho = cerca && (a.u() % 100u) < 22u;
    const int nBriznas = !conBriznas ? 0 : cerca ? (helecho ? 6 : 10) : 6;

    // --- LAS BRIZNAS: repartidas por TODO el bloque (rejilla 4x3 con jitter) ---
    for (int i = 0; i < nBriznas; ++i) {
        const float cx = ((float)(i % 4) + a.r(0.1f, 0.9f)) / 4.0f;
        const float cz = ((float)((i / 4) % 3) + a.r(0.1f, 0.9f)) / 3.0f;
        float H = a.r(0.30f, 0.72f);
        if (a.f() < 0.12f) H *= 1.35f;                       // alguna espiga alta
        const float w0 = a.r(0.055f, 0.085f);
        const float ang = a.r(0.0f, PI2);
        const float sx = std::cos(ang), sz = std::sin(ang);  // el ancho de la hoja
        const float caida = (a.f() < 0.5f ? 1.0f : -1.0f);
        const float fx = -sz * caida, fz = sx * caida;       // hacia donde se vence
        const float L = a.r(0.10f, 0.38f) * H;
        const float tono = a.r(0.86f, 1.08f);
        const float seco = (a.f() < 0.10f) ? a.r(0.5f, 0.9f) : 0.0f;
        const float bx = wx + cx, bz = wz + cz;

        const int S = cerca ? (H > 0.6f ? 3 : 2) : 1;
        float px[4], py[4], pz[4], pw[4], pt[4];
        for (int k = 0; k <= S; ++k) {
            const float t = (float)k / (float)S;
            px[k] = bx + fx * L * t * t;
            pz[k] = bz + fz * L * t * t;
            py[k] = yBase + H * t * (1.0f - 0.20f * t * (L / H));
            pw[k] = w0 * (1.0f - 0.88f * t);
            pt[k] = t;
        }
        for (int k = 0; k < S; ++k) {
            const float ao0 = 0.52f + 0.48f * pt[k], ao1 = 0.52f + 0.48f * pt[k + 1];
            if (!cerca) {
                // Plana, un tramo: base ancha, punta fina.
                const VtxH q[4] = {
                    { px[k] - sx * pw[k] * 0.5f, py[k], pz[k] - sz * pw[k] * 0.5f, 0.0f, pt[k], tono * ao0, seco },
                    { px[k] + sx * pw[k] * 0.5f, py[k], pz[k] + sz * pw[k] * 0.5f, 0.5f, pt[k], tono * ao0, seco },
                    { px[k+1] + sx * pw[k+1] * 0.5f, py[k+1], pz[k+1] + sz * pw[k+1] * 0.5f, 0.5f, pt[k+1], tono * ao1, seco },
                    { px[k+1] - sx * pw[k+1] * 0.5f, py[k+1], pz[k+1] - sz * pw[k+1] * 0.5f, 0.0f, pt[k+1], tono * ao1, seco } };
                emitir(q, false);
                continue;
            }
            // Seccion en V: el nervio va adelantado respecto a los bordes.
            auto borde = [&](int kk, float lado, float& ox, float& oy, float& oz) {
                ox = px[kk] + sx * pw[kk] * 0.5f * lado - fx * pw[kk] * 0.38f;
                oy = py[kk];
                oz = pz[kk] + sz * pw[kk] * 0.5f * lado - fz * pw[kk] * 0.38f;
            };
            float l0x, l0y, l0z, l1x, l1y, l1z, r0x, r0y, r0z, r1x, r1y, r1z;
            borde(k, -1.0f, l0x, l0y, l0z); borde(k + 1, -1.0f, l1x, l1y, l1z);
            borde(k, +1.0f, r0x, r0y, r0z); borde(k + 1, +1.0f, r1x, r1y, r1z);
            const VtxH izq[4] = {
                { l0x, l0y, l0z, 0.00f, pt[k], tono * ao0, seco },
                { px[k], py[k], pz[k], 0.25f, pt[k], tono * ao0, seco },
                { px[k+1], py[k+1], pz[k+1], 0.25f, pt[k+1], tono * ao1, seco },
                { l1x, l1y, l1z, 0.00f, pt[k+1], tono * ao1, seco } };
            const float sombra = 0.80f;                      // la otra mitad de la V
            const VtxH der[4] = {
                { px[k], py[k], pz[k], 0.25f, pt[k], tono * ao0 * sombra, seco },
                { r0x, r0y, r0z, 0.50f, pt[k], tono * ao0 * sombra, seco },
                { r1x, r1y, r1z, 0.50f, pt[k+1], tono * ao1 * sombra, seco },
                { px[k+1], py[k+1], pz[k+1], 0.25f, pt[k+1], tono * ao1 * sombra, seco } };
            emitir(izq, false);
            emitir(der, false);
        }
    }

    // --- LA HOJARASCA: hojas secas tiradas sobre el pasto ---
    // PEDIDO (2026-12-06): "y que tenga helechos, basura [hojarasca]". En 1 de
    // cada 3 bloques, de 2 a 5 hojas caidas, planas y un pelo levantadas (cada
    // una sobre la anterior, para que al montarse no parpadeen). Usan la pinna
    // de la textura de hojas con el tono seco de la paja: pardas, no verdes.
    // V = 0: en el shader la V es la altura de la brizna (h), asi que con 0 ni
    // el viento ni el pie la mueven: una hoja tirada no se hunde al pisarla.
    if ((a.u() % 100u) < 34u) {
        const int nHojas = 2 + (int)(a.u() % 4u);
        for (int i = 0; i < nHojas; ++i) {
            const float cx = wx + a.r(0.10f, 0.90f), cz = wz + a.r(0.10f, 0.90f);
            const float ang = a.r(0.0f, PI2);
            const float dx = std::cos(ang), dz = std::sin(ang), lx = -dz, lz = dx;
            const float largo = a.r(0.10f, 0.17f), ancho = a.r(0.045f, 0.075f);
            const float y = yBase + 0.016f + 0.003f * (float)i;
            const float seco = a.r(0.65f, 1.0f), luz = a.r(0.70f, 0.95f);
            const float bx = cx - dx * largo * 0.5f, bz = cz - dz * largo * 0.5f;   // pecíolo
            const float tx = cx + dx * largo * 0.5f, tz = cz + dz * largo * 0.5f;   // punta
            const VtxH q[4] = {
                { bx - lx * ancho * 0.5f, y, bz - lz * ancho * 0.5f, 0.50f, 0.0f, luz, seco },
                { bx + lx * ancho * 0.5f, y, bz + lz * ancho * 0.5f, 0.50f, 0.0f, luz, seco },
                { tx + lx * ancho * 0.5f, y, tz + lz * ancho * 0.5f, 1.00f, 0.0f, luz, seco },
                { tx - lx * ancho * 0.5f, y, tz - lz * ancho * 0.5f, 1.00f, 0.0f, luz, seco } };
            emitir(q, false);
        }
    }

    if (!helecho) return;

    // --- EL HELECHO: frondas arqueadas desde el centro, con pinnas ---
    const float hx0 = wx + 0.5f + a.r(-0.12f, 0.12f), hz0 = wz + 0.5f + a.r(-0.12f, 0.12f);
    const int nFrondas = 5;
    const float phi0 = a.r(0.0f, PI2);
    for (int f = 0; f < nFrondas; ++f) {
        const float phi = phi0 + PI2 * (float)f / (float)nFrondas + a.r(-0.3f, 0.3f);
        const float dx = std::cos(phi), dz = std::sin(phi);
        const float lx = -dz, lz = dx;                      // a los lados del raquis
        const float R = a.r(0.40f, 0.58f), Hf = a.r(0.32f, 0.50f);
        const float tono = a.r(0.95f, 1.10f);
        auto P = [&](float t, float& ox, float& oy, float& oz) {
            ox = hx0 + dx * R * t; oz = hz0 + dz * R * t;
            oy = yBase + Hf * (2.2f * t - 1.6f * t * t);
        };
        // El raquis: dos tramos finos.
        for (int k = 0; k < 2; ++k) {
            const float t0 = 0.5f * k, t1 = 0.5f * (k + 1);
            float ax, ay, az, bx, by, bz;
            P(t0, ax, ay, az); P(t1, bx, by, bz);
            const float w = 0.016f;
            const VtxH q[4] = {
                { ax - lx * w, ay, az - lz * w, 0.20f, t0, 0.62f * tono, 0.0f },
                { ax + lx * w, ay, az + lz * w, 0.30f, t0, 0.62f * tono, 0.0f },
                { bx + lx * w, by, bz + lz * w, 0.30f, t1, 0.75f * tono, 0.0f },
                { bx - lx * w, by, bz - lz * w, 0.20f, t1, 0.75f * tono, 0.0f } };
            emitir(q, false);
        }
        // Las pinnas: 4 pares, mas cortas hacia la punta, un poco caidas.
        for (int k = 0; k < 4; ++k) {
            const float t = 0.22f + 0.2f * (float)k;
            float bx, by, bz;
            P(t, bx, by, bz);
            const float len = 0.19f * (1.0f - 0.5f * t);
            const float w = 0.05f * (1.0f - 0.35f * t);
            for (int s = -1; s <= 1; s += 2) {
                const float tx = bx + lx * len * (float)s + dx * len * 0.35f;
                const float tz = bz + lz * len * (float)s + dz * len * 0.35f;
                const float ty = by - len * 0.28f;
                const float luz = (s > 0 ? 1.0f : 0.86f) * (0.62f + 0.38f * t) * tono;
                const VtxH q[4] = {
                    { bx - dx * w * 0.5f, by, bz - dz * w * 0.5f, 0.50f, t, luz * 0.9f, 0.0f },
                    { bx + dx * w * 0.5f, by, bz + dz * w * 0.5f, 0.50f, t, luz * 0.9f, 0.0f },
                    { tx + dx * w * 0.12f, ty, tz + dz * w * 0.12f, 1.00f, t, luz, 0.0f },
                    { tx - dx * w * 0.12f, ty, tz - dz * w * 0.12f, 1.00f, t, luz, 0.0f } };
                emitir(q, false);
            }
        }
    }
}

// Los bloques que llevan mata: TODO pasto, en cualquier bioma -- el entero,
// el mojado por la lluvia y sus siete niveles de ladera.
inline bool llevaMata(int tipo, int grass, int grassMojada, int grassL1) {
    return tipo == grass || tipo == grassMojada || (tipo >= grassL1 && tipo < grassL1 + 7);
}

} // namespace MataPasto
