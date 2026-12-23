#pragma once
// ============================================================================
// ⭐ LAS HOJAS DE LOS ARBOLES, HOJAS DE VERDAD (2026-12-13)
// ============================================================================
// PEDIDO: "cambia que las hojas no sean bloques, si que que sean literalmente
// hojas de arbol, con la forma real del arbol correspondiente y del color y
// textura, y que en eso las ramas se unan a las hojas y creen modelos 3D [...]
// al romperlo dara los items de hojas y ramas, si en el modelo se ve X
// cantidad de hojas y X cantidad de palos, al romperlos, los dara, y ademas
// que reaccionen al viento y a las entidades, items, bloques sueltos".
//
// Cada celda de hoja deja de ser un cubo y pasa a ser UNA RAMITA CON SUS
// RAMILLETES:
//
//   * LA RAMITA (un palo de 4 caras con la corteza) va del centro de la celda
//     al centro de la celda de la que cuelga: un tronco o una rama si la toca,
//     si no la hoja de debajo, si no una de al lado. Como cada celda tira la
//     suya hacia su "madre", las ramitas se ENCADENAN hasta la madera: la copa
//     es una red de ramas que termina en hojas, no cubos sueltos.
//   * LOS RAMILLETES salen de la ramita hacia fuera (hacia donde hay aire), en
//     direcciones y tamanos distintos en cada celda. Cada uno es una tarjeta
//     doblada por el nervio (una V, no un plano) con la FORMA REAL de la hoja
//     de su especie, rellena con el color y el grano de la textura de hojas de
//     esa especie:
//       PINOS (pino, patula, pinonero, de las alturas, pseudostrobus):
//         fasciculos de agujas largas en abanico; las del patula y el
//         pseudostrobus, colgantes (son "pinos lloron").
//       OYAMEL (Abies religiosa): ramilla plana con las agujas cortas en peine.
//       ENCINO (Quercus): hojas simples, oblongas, de borde ondulado.
//       MEZQUITE y PARKINSONIA: bipinnadas, de foliolos diminutos (plumosas).
//       DALBERGIA, CAMPECHE y GUAYACAN: pinnadas de foliolos ovalados
//         (obcordados en el campeche, pequenos y redondos en el guayacan).
//   * El OCOTE sigue con sus mechones de aciculas (AciculaOcote.h): ya eran
//     hojas de verdad.
//
// LO QUE SE VE ES LO QUE SE RECOGE: `ramilletes()` es la UNICA cuenta de
// cuantos ramilletes y palos tiene una celda; la usan el mallador para
// dibujarlos y la rotura para soltarlos (tantas hojas como ramilletes, un palo
// si tiene ramita).
//
// EL VIENTO: el atlas es una capa del array y el shader del terreno la mece
// como al pasto (uCapaFollaje), con el peso en la parte entera de la U, igual
// que las flores (Flora3D.h): la ramita casi quieta, la punta del ramillete
// la que mas. Y lo que pasa cerca (jugador, animales, items, bloques que caen)
// la aparta.
//
// Puro: sin OpenGL ni mundo.
// ============================================================================

#include "Flora3D.h"      // Cuadro y uConPeso
#include "BlockType.h"

#include <cmath>
#include <cstdint>
#include <vector>

namespace Follaje3D {

constexpr const char* NOMBRE_ATLAS = "#follaje3d";
constexpr int LADO = 128;
constexpr int CELDA = 32;

enum Especie {
    PINO = 0, ENCINO, OYAMEL, PATULA, PINONERO, ALTURAS, PSEUDOSTROBUS,
    MEZQUITE, DALBERGIA, CAMPECHE, PARKINSONIA, GUAYACAN, N_ESPECIES
};
constexpr int CELDA_CORTEZA = 12;           // la celda 12 del atlas: la corteza de la ramita
// ⭐ FPS (2026-12-22): lo que se oscurece el DORSO de un ramillete (le llega menos
// luz). Lo hornea main en la segunda copia de la tarjeta o, con el follaje de una
// cara, lo aplica el shader del terreno con gl_FrontFacing (uDorsoFollaje).
constexpr float DORSO = 0.80f;

// La especie de follaje de un bloque; -1 si no es hoja de las que se hacen
// 3D (el ocote va aparte, con sus mechones: AciculaOcote.h).
inline int especieDe(BlockType t) {
    if (esNivelParcial(t)) t = bloqueBaseDe(t);
    switch (t) {
        case BLOCK_LEAVES:               return PINO;
        case BLOCK_LEAVES_ENCINO:        return ENCINO;
        case BLOCK_LEAVES_OYAMEL:        return OYAMEL;
        case BLOCK_LEAVES_PATULA:        return PATULA;
        case BLOCK_LEAVES_PINONERO:      return PINONERO;
        case BLOCK_LEAVES_ALTURAS:       return ALTURAS;
        case BLOCK_LEAVES_PSEUDOSTROBUS: return PSEUDOSTROBUS;
        case BLOCK_LEAVES_MEZQUITE:      return MEZQUITE;
        case BLOCK_LEAVES_DALBERGIA:     return DALBERGIA;
        case BLOCK_LEAVES_CAMPECHE:      return CAMPECHE;
        case BLOCK_LEAVES_PARKINSONIA:   return PARKINSONIA;
        case BLOCK_LEAVES_GUAYACAN:      return GUAYACAN;
        default:                         return -1;
    }
}
// La textura de hojas de cada especie (de ella salen el color y el grano).
// El patula no tiene la suya: usa la del pseudostrobus, como el juego.
inline const char* texturaDe(int e) {
    static const char* const T[N_ESPECIES] = {
        "Hojas de Pino.png", "Hojas de encino.png", "Hojas de Oyame.png", "Hojas de Pseudostrobus.png",
        "Hojas de Pino pinonero mexicano.png", "Hojas de Pino de las alturas.png", "Hojas de Pseudostrobus.png",
        "Hojas de Mezquite.png", "Hojas de Dalbergia.png", "Hojas de Campeche.png", "Hojas de Parkinsonia.png",
        "Hojas de Guayacan.png" };
    return (e >= 0 && e < N_ESPECIES) ? T[e] : T[0];
}

enum Forma { AGUJAS, AGUJAS_COLGANTES, PEINE, SIMPLE, PINNADA, PLUMOSA };
inline Forma formaDe(int e) {
    switch (e) {
        case PINO: case PINONERO: case ALTURAS: return AGUJAS;
        case PATULA: case PSEUDOSTROBUS:        return AGUJAS_COLGANTES;
        case OYAMEL:                            return PEINE;
        case ENCINO:                            return SIMPLE;
        case MEZQUITE: case PARKINSONIA:        return PLUMOSA;
        default:                                return PINNADA;
    }
}
// Largo del ramillete (en bloques: 1 = 60 cm) y su ancho relativo.
inline float largoDe(int e) {
    switch (e) {
        // (Un ramillete, no una hoja: la tarjeta lleva varias hojas o agujas.
        // Mas largos que la celda a proposito: se solapan con los de al lado y
        // la copa se lee como una masa, no como una jaula.)
        case PATULA: case PSEUDOSTROBUS: return 0.90f;   // agujas de 20-30 cm, colgantes
        case PINO:                       return 0.74f;
        case PINONERO: case ALTURAS:     return 0.58f;   // agujas cortas
        case OYAMEL:                     return 0.68f;
        case ENCINO:                     return 0.66f;
        case PARKINSONIA:                return 0.84f;   // raquis largos y finos
        default:                         return 0.72f;
    }
}
inline float anchoDe(int e) {
    switch (formaDe(e)) {
        case AGUJAS: case AGUJAS_COLGANTES: return 0.75f;
        case PEINE:   return 0.55f;
        case SIMPLE:  return 0.80f;
        case PLUMOSA: return 0.60f;
        default:      return 0.70f;
    }
}

// ---------------------------------------------------------------------------
// EL ATLAS
// ---------------------------------------------------------------------------
// `patron[e]`: 32 x 32 RGBA con el color y el grano de la textura de hojas de
// esa especie (o nullptr: un verde por defecto). La forma la pone esto.
namespace detalle {
inline float ruido(int x, int y, uint32_t s) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + s * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (float)((h ^ (h >> 16)) & 0xFFFF) / 65535.0f;
}
// La distancia de (px, py) al segmento (ax, ay)-(bx, by).
inline float aSegmento(float px, float py, float ax, float ay, float bx, float by) {
    const float vx = bx - ax, vy = by - ay, wx = px - ax, wy = py - ay;
    float t = (vx * wx + vy * wy) / (vx * vx + vy * vy + 1e-6f);
    t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
    const float dx = wx - vx * t, dy = wy - vy * t;
    return std::sqrt(dx * dx + dy * dy);
}
// ¿Esta (px, py) dentro de una hoja eliptica de eje (ax,ay)->(bx,by) y semiancho w?
inline bool enElipse(float px, float py, float ax, float ay, float bx, float by, float w, float ondas = 0.0f) {
    const float vx = bx - ax, vy = by - ay, L = std::sqrt(vx * vx + vy * vy) + 1e-6f;
    const float ux = vx / L, uy = vy / L;
    const float s = ((px - ax) * ux + (py - ay) * uy) / L;       // 0..1 a lo largo
    if (s < 0.0f || s > 1.0f) return false;
    const float t = -(px - ax) * uy + (py - ay) * ux;            // de lado
    float ancho = w * std::sin(3.14159f * std::pow(s, 0.8f));
    if (ondas > 0.0f) ancho *= 1.0f - ondas * (0.5f + 0.5f * std::cos(s * 25.0f));
    return std::fabs(t) <= ancho;
}
} // namespace detalle

// Cuanto "es hoja" el texel (x, y) de la celda (coordenadas 0..1: x a lo
// ancho, y a lo largo, la base del ramillete en y = 0). 0 = nada, 1 = lamina,
// 2 = nervio o raquis (algo mas claro).
inline int paresPinnada(int e) { return e == GUAYACAN ? 3 : 4; }

// Cuantas hojas (foliolos, agujas) dibuja UNA tarjeta de esa especie: las de
// mascara(), contadas una a una. Es lo que suma cada ramillete a las hojas
// del arbol (hojasDelArbol en los tests).
inline int hojasPorRamillete(int e) {
    switch (formaDe(e)) {
        case AGUJAS: case AGUJAS_COLGANTES: return 11;        // un fasciculo en abanico
        case PEINE:   return 44;                               // 22 filas a los dos lados
        case SIMPLE:  return 15;                               // 3 brotes de 5
        case PLUMOSA: return 8 * 13;                           // 8 pinnas de 6 pares y la del final
        default:      return 3 * (2 * paresPinnada(e) + 1);    // 3 hojas compuestas
    }
}

// ⭐ 2026-12-13: UNA RAMITA CON SUS HOJAS. PEDIDO: "has con mas hojas los
// arboles, que tengan minimo 10,000 hojas". Cada tarjeta ya no es una hoja
// (o tres): es una RAMITA de 40-50 cm con todas las suyas, que es lo que de
// verdad cuelga de una copa. El eje de (ax,ay) a (bx,by), `pares` pares de
// hojas alternas a lo largo y una al final: 2*pares+1 hojas, contadas.
// 2 = eje (mas claro), 1 = hoja, 0 = hueco.
inline int ramitaConHojas(float x, float y, float ax, float ay, float bx, float by,
                          int pares, float largoHoja, float anchoHoja) {
    using namespace detalle;
    if (aSegmento(x, y, ax, ay, bx, by) < 0.020f) return 2;
    const float dx = bx - ax, dy = by - ay;
    const float L = std::sqrt(dx * dx + dy * dy) + 1e-6f;
    const float ux = dx / L, uy = dy / L;           // a lo largo
    const float px = -uy, py = ux;                  // de lado
    for (int k = 0; k < pares; ++k) {
        const float t = 0.22f + 0.70f * (float)k / (float)pares;
        const float cx = ax + dx * t, cy = ay + dy * t;
        for (int lado = -1; lado <= 1; lado += 2) {
            // Hacia fuera y algo hacia la punta (como sale una hoja).
            const float ox = px * (float)lado * 0.80f + ux * 0.60f, oy = py * (float)lado * 0.80f + uy * 0.60f;
            const float tx = cx + ox * largoHoja, ty = cy + oy * largoHoja;
            if (enElipse(x, y, cx, cy, tx, ty, anchoHoja)) return 1;
        }
    }
    if (enElipse(x, y, bx - ux * 0.02f, by - uy * 0.02f, bx + ux * largoHoja, by + uy * largoHoja, anchoHoja)) return 1;
    return 0;
}

inline int mascara(int e, float x, float y) {
    using namespace detalle;
    const float cx = 0.5f;
    switch (formaDe(e)) {
        case AGUJAS: case AGUJAS_COLGANTES: {
            // Un fasciculo: la vaina abajo y 14 agujas en abanico.
            if (aSegmento(x, y, cx, 0.0f, cx, 0.10f) < 0.035f) return 2;
            // (Agujas de 2 texeles: con una se perdian en el mipmap y el
            // fasciculo se leia como una hoja ancha.)
            for (int k = 0; k < 11; ++k) {
                const float a = -0.70f + 1.40f * (float)k / 10.0f + 0.05f * std::sin((float)k * 7.1f);
                const float L = 0.90f - 0.16f * std::fabs(a);
                if (aSegmento(x, y, cx, 0.08f, cx + std::sin(a) * L * 0.66f, 0.08f + std::cos(a) * L) < 0.034f) return 1;
            }
            return 0;
        }
        case PEINE: {
            // La ramilla del abeto: un eje y agujas cortas y planas a los dos lados.
            if (std::fabs(x - cx) < 0.035f && y < 0.95f) return 2;
            if (y < 0.08f || y > 0.92f) return 0;
            const float fase = std::fmod(y * 26.0f, 1.0f);
            const float largo = 0.36f * (1.0f - 0.55f * y);
            if (fase < 0.45f && std::fabs(x - cx) < largo + 0.04f) return 1;
            return 0;
        }
        case SIMPLE: {
            // Una ramita de encino: el eje y tres brotes de 5 hojas (15).
            if (aSegmento(x, y, cx, 0.0f, cx, 0.30f) < 0.024f) return 2;
            int m = ramitaConHojas(x, y, cx, 0.28f, cx, 0.80f, 2, 0.17f, 0.055f);
            if (m) return m;
            m = ramitaConHojas(x, y, cx, 0.22f, 0.16f, 0.58f, 2, 0.15f, 0.050f);
            if (m) return m;
            return ramitaConHojas(x, y, cx, 0.30f, 0.84f, 0.64f, 2, 0.15f, 0.050f);
        }
        case PLUMOSA: {
            // Bipinnada: un raquis y pinnas con foliolos diminutos (se ven como pluma).
            if (std::fabs(x - cx) < 0.025f && y < 0.98f) return 2;
            // (2026-12-13: los foliolos, CONTADOS: 6 pares por pinna, 96 en la
            // tarjeta. Antes eran motitas de ruido: no se podian contar.)
            for (int p = 0; p < 4; ++p) {
                const float y0 = 0.16f + 0.20f * (float)p;
                for (int lado = -1; lado <= 1; lado += 2) {
                    const float bx = cx + (float)lado * 0.42f, by = y0 + 0.16f;
                    const int m = ramitaConHojas(x, y, cx, y0, bx, by, 6, 0.045f, 0.022f);
                    if (m == 2) return 2;
                    if (m == 1) return 1;
                }
            }
            return 0;
        }
        default: {
            // Pinnada: raquis con pares de foliolos ovalados (y uno al final).
            if (std::fabs(x - cx) < 0.025f && y < 0.90f) return 2;
            // (2026-12-13: una ramita con TRES hojas compuestas, cada una con
            // sus foliolos: 3 x (2*pares+1), contados en hojasPorRamillete.)
            const int pares = paresPinnada(e);
            const float tam = e == GUAYACAN ? 0.11f : (e == CAMPECHE ? 0.10f : 0.085f);
            int m = ramitaConHojas(x, y, cx, 0.10f, cx, 0.86f, pares, tam, tam * 0.42f);
            if (m) return m;
            m = ramitaConHojas(x, y, cx, 0.18f, 0.14f, 0.62f, pares, tam * 0.9f, tam * 0.40f);
            if (m) return m;
            return ramitaConHojas(x, y, cx, 0.26f, 0.86f, 0.70f, pares, tam * 0.9f, tam * 0.40f);
        }
    }
}

inline void generarAtlas(std::vector<unsigned char>& px, const unsigned char* const* patron) {
    px.assign((size_t)LADO * LADO * 4, 0);
    for (int e = 0; e < N_ESPECIES; ++e) {
        const int c = e & 3, f = e >> 2;
        const unsigned char* pat = patron ? patron[e] : nullptr;
        for (int j = 1; j < CELDA - 1; ++j)
            for (int i = 1; i < CELDA - 1; ++i) {
                const float x = ((float)i - 1.0f + 0.5f) / (float)(CELDA - 2);
                const float y = ((float)j - 1.0f + 0.5f) / (float)(CELDA - 2);
                const int m = mascara(e, x, y);
                if (m == 0) continue;
                float r = 0.18f, g = 0.40f, b = 0.12f;
                if (pat) {
                    // El grano de SU textura de hojas: el texel mas cercano que sea hoja.
                    const unsigned char* q = &pat[((size_t)(j & 31) * 32 + (size_t)(i & 31)) * 4];
                    if (q[3] < 128) {
                        // donde su textura era hueco, el promedio de la especie
                        q = &pat[(32 * 32 - 1) * 4];
                    }
                    r = q[0] / 255.0f; g = q[1] / 255.0f; b = q[2] / 255.0f;
                }
                float k = (m == 2 ? 1.18f : 1.0f) * (0.92f + 0.08f * detalle::ruido(i, j, 17u + (uint32_t)e)) * (0.88f + 0.12f * y);
                if (m == 2) { r = r * 0.7f + 0.10f; g = g * 0.8f + 0.06f; b = b * 0.7f + 0.03f; }
                unsigned char* p = &px[((size_t)(f * CELDA + j) * LADO + (size_t)(c * CELDA + i)) * 4];
                p[0] = (unsigned char)(std::fmin(1.0f, r * k) * 255.0f);
                p[1] = (unsigned char)(std::fmin(1.0f, g * k) * 255.0f);
                p[2] = (unsigned char)(std::fmin(1.0f, b * k) * 255.0f);
                p[3] = 255;
            }
    }
    // La corteza de la ramita: pardo con vetas, opaca entera.
    {
        const int c = CELDA_CORTEZA & 3, f = CELDA_CORTEZA >> 2;
        for (int j = 0; j < CELDA; ++j)
            for (int i = 0; i < CELDA; ++i) {
                const float k = (0.80f + 0.20f * std::cos((float)i * 1.7f + detalle::ruido(i / 3, j, 3u) * 2.0f)) *
                                (0.90f + 0.10f * detalle::ruido(i, j, 4u));
                unsigned char* p = &px[((size_t)(f * CELDA + j) * LADO + (size_t)(c * CELDA + i)) * 4];
                p[0] = (unsigned char)(0.36f * k * 255.0f); p[1] = (unsigned char)(0.25f * k * 255.0f);
                p[2] = (unsigned char)(0.15f * k * 255.0f); p[3] = 255;
            }
    }
}

// ---------------------------------------------------------------------------
// CUANTO TIENE UNA CELDA (lo que se ve es lo que se recoge)
// ---------------------------------------------------------------------------
inline uint32_t hashCelda(int x, int y, int z) {
    uint32_t h = (uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u ^ (uint32_t)z * 83492791u;
    h ^= h >> 13; h *= 1274126177u; h ^= h >> 16;
    return h;
}
// `caras` = cuantas de sus 6 caras dan al aire. Una celda de dentro de la
// copa (0) lleva dos ramilletes: se ven entre los huecos de las de fuera.
inline int ramilletes(int x, int y, int z, int caras) {
    const uint32_t h = hashCelda(x, y, z);
    if (caras <= 0) return 3;
    // 7..10 (2026-12-13, PEDIDO: "mas hojas"; antes 6..9). Lo que se gasta de
    // mas aqui lo devuelven las celdas de DENTRO, que ya no se dibujan.
    return 7 + (int)(h % 3u) + (caras >= 3 ? 1 : 0);
}

// ---------------------------------------------------------------------------
// LA GEOMETRIA DE UNA CELDA
// ---------------------------------------------------------------------------
struct Celda {
    int especie = 0;
    int x = 0, y = 0, z = 0;            // en el mundo (para el azar estable)
    int madreX = 0, madreY = -1, madreZ = 0;   // hacia la celda de la que cuelga (-1..1); 0,0,0 = ninguna
    bool madreEsMadera = false;
    bool aire[6] = {};                  // +X -X +Y -Y +Z -Z: esa cara da al aire
    int detalle = 2;                    // 2 todo, 1 la mitad (mas lejos)
};

namespace detalle {
struct V3 { float x, y, z; };
inline V3 mas(V3 a, V3 b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
inline V3 por(V3 a, float k) { return { a.x * k, a.y * k, a.z * k }; }
inline V3 cruz(V3 a, V3 b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
inline V3 unit(V3 a) { const float l = std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); return l > 1e-6f ? por(a, 1.0f / l) : V3{ 0.0f, 1.0f, 0.0f }; }
inline float azar(uint32_t& s) { s = s * 1664525u + 1013904223u; return (float)(s >> 8) / 16777216.0f; }
inline void uvCelda(int celda, float t, float s, float& u, float& v) {
    const int c = celda & 3, f = celda >> 2;
    const float m = 1.0f / (float)LADO, w = 1.0f / 4.0f - 2.0f * m;
    u = (float)c / 4.0f + m + (t * 0.5f + 0.5f) * w;
    v = (float)f / 4.0f + m + s * w;
}
} // namespace detalle

// Las caras que dan al aire.
inline int carasAlAire(const Celda& c) {
    int n = 0;
    for (bool b : c.aire) n += b ? 1 : 0;
    return n;
}

// El nudo de la celda: donde se juntan su ramita y sus ramilletes. No en el
// centro exacto -- si no, las ramitas de una copa formarian una reja --, sino
// movido por el azar de la celda. La vecina calcula el mismo punto, asi que
// la ramita que llega desde ella acaba justo aqui.
inline void nudo(int x, int y, int z, float& nx, float& ny, float& nz) {
    uint32_t h = hashCelda(x, y, z) * 2246822519u + 0x27D4EB2Fu;
    auto r = [&]() { h ^= h >> 15; h *= 2654435761u; h ^= h >> 13; return (float)(h & 0xFFFF) / 65535.0f; };
    nx = 0.5f + (r() - 0.5f) * 0.56f;
    ny = 0.5f + (r() - 0.5f) * 0.56f;
    nz = 0.5f + (r() - 0.5f) * 0.56f;
    // ⭐ 2026-12-20: en la rejilla de 1/16 de bloque. El nudo es el ANCLA del
    // movimiento rigido (FollajeArbol.h): la celda y su vecina tienen que
    // llegar EXACTAMENTE al mismo numero, o la ramita que las une y los
    // ramilletes se moverian distinto. (Lo mueve 1/32 de bloque como mucho.)
    nx = std::round(nx * 16.0f) / 16.0f;
    ny = std::round(ny * 16.0f) / 16.0f;
    nz = std::round(nz * 16.0f) / 16.0f;
}

// ⭐ 2026-12-20: EL ANCLA DE CADA VERTICE (movimiento rigido, FollajeArbol.h).
// En coordenadas de la celda, como Cuadro::p. Va en paralelo a `out`.
struct Anclaje { float a[4][3]; float peso[4]; };

// El peso del nudo: cuanto se mueve una ramilla de esa especie con el viento.
// Depende SOLO de la especie: la celda y la vecina que cuelga de ella tienen
// que darle el mismo al nudo que comparten.
inline float pesoNudo(int e) {
    switch (formaDe(e)) {
        case AGUJAS_COLGANTES: return 0.75f;     // los pinos lloron
        case PLUMOSA: case PINNADA: return 0.65f; // foliolos finos, ramillas largas
        default: return 0.55f;
    }
}

inline void construir(const Celda& cel, std::vector<Flora3D::Cuadro>& out, std::vector<Anclaje>* anclas = nullptr) {
    using namespace detalle;
    out.clear();
    if (anclas) anclas->clear();
    const float PN = pesoNudo(cel.especie);
    auto anclar = [&](V3 a0, float p0, V3 a1, float p1) {
        // Las esquinas 0 y 1 a (a0, p0); la 2 y la 3 a (a1, p1).
        if (!anclas) return;
        Anclaje A;
        const V3 X[4] = { a0, a0, a1, a1 };
        const float P[4] = { p0, p0, p1, p1 };
        for (int i = 0; i < 4; ++i) { A.a[i][0] = X[i].x; A.a[i][1] = X[i].y; A.a[i][2] = X[i].z; A.peso[i] = P[i]; }
        anclas->push_back(A);
    };
    // ⭐ SOLO LO QUE SE VE. PEDIDO: "pero solo se renderizen las que esten a la
    // vista". Una celda con sus seis caras tapadas (hoja o madera alrededor)
    // no se ve desde ningun sitio: sus ramilletes siguen en el arbol (cuentan
    // en sus hojas y en lo que suelta al romperla), pero no se mandan a la GPU.
    // En una copa real es un tercio de las celdas.
    if (carasAlAire(cel) == 0) return;
    uint32_t s = hashCelda(cel.x, cel.y, cel.z) ^ 0xA5A5A5A5u;
    V3 centro;
    nudo(cel.x, cel.y, cel.z, centro.x, centro.y, centro.z);
    auto cuadro = [&](V3 a, V3 b, V3 c, V3 d, int celda, const float T[4][2], const float P[4], float brillo) {
        Flora3D::Cuadro q;
        const V3 V[4] = { a, b, c, d };
        for (int i = 0; i < 4; ++i) {
            q.p[i][0] = V[i].x; q.p[i][1] = V[i].y; q.p[i][2] = V[i].z;
            uvCelda(celda, T[i][0], T[i][1], q.uv[i][0], q.uv[i][1]);
            q.peso[i] = P[i];
        }
        q.brillo = brillo;
        out.push_back(q);
    };
    // --- LA RAMITA: del centro de esta celda al de su madre ---
    const bool conMadre = cel.madreX != 0 || cel.madreY != 0 || cel.madreZ != 0;
    // (Detalle 0, la copa lejana: sin ramita -- a esa distancia no se ve.)
    if (conMadre && cel.detalle > 0) {
        V3 fin;
        nudo(cel.x + cel.madreX, cel.y + cel.madreY, cel.z + cel.madreZ, fin.x, fin.y, fin.z);
        fin = mas(fin, V3{ (float)cel.madreX, (float)cel.madreY, (float)cel.madreZ });
        // (Contra la madera se queda en la cara: no se mete en el tronco.)
        const V3 hasta = cel.madreEsMadera ? V3{ 0.5f + 0.5f * (float)cel.madreX, 0.5f + 0.5f * (float)cel.madreY, 0.5f + 0.5f * (float)cel.madreZ } : fin;
        const V3 eje = unit(mas(hasta, por(centro, -1.0f)));
        V3 a1 = unit(cruz(eje, V3{ 0.0f, 1.0f, 0.0f }));
        if (std::fabs(eje.y) > 0.9f) a1 = V3{ 1.0f, 0.0f, 0.0f };
        const V3 a2 = unit(cruz(eje, a1));
        const float r0 = 0.013f, r1 = cel.madreEsMadera ? 0.030f : 0.018f;
        const float T[4][2] = { { -1.0f, 0.0f }, { 1.0f, 0.0f }, { 1.0f, 1.0f }, { -1.0f, 1.0f } };
        const float P[4] = { 0.30f, 0.30f, 0.05f, 0.05f };
        const V3 lados[4] = { a1, a2, por(a1, -1.0f), por(a2, -1.0f) };
        for (int k = 0; k < 4; ++k) {
            const V3 l0 = lados[k], l1 = lados[(k + 1) & 3];
            cuadro(mas(centro, por(l0, r0)), mas(centro, por(l1, r0)), mas(hasta, por(l1, r1)), mas(hasta, por(l0, r1)),
                   CELDA_CORTEZA, T, P, 0.80f + 0.12f * (float)(k & 1));
            // La punta de la ramita va con SU nudo; la otra, con el de la madre
            // (o quieta, clavada en la madera): se tiende entre los dos.
            anclar(centro, PN, cel.madreEsMadera ? hasta : fin, cel.madreEsMadera ? 0.0f : PN);
        }
    }
    // --- LOS RAMILLETES: hacia fuera ---
    const int caras = carasAlAire(cel);
    int n = ramilletes(cel.x, cel.y, cel.z, caras);
    if (cel.detalle < 2) n = (n + 1) / 2;
    // ⭐ DETALLE 0, LA COPA LEJANA (2026-12-20). PEDIDO: "que las hojas no sean
    // bloques": a lo lejos tampoco. Antes, pasado el anillo 2, la copa volvia
    // a ser cubos. Ahora son pocas tarjetas grandes hacia fuera (1 o 2 por
    // celda que da al aire, sin ramita): la silueta es de copa, no de caja.
    // CALCULADO: 2 o 4 cuadros (8-16 vertices) por celda que da al aire, del orden
    // de sus 2-3 caras de cubo (las de dentro no se dibujan: ver arriba).
    const bool lejos = cel.detalle <= 0;
    if (lejos) n = caras >= 3 ? 2 : 1;
    static const V3 DIRS[6] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
    V3 fuera{ 0.0f, 0.0f, 0.0f };
    for (int d = 0; d < 6; ++d) if (cel.aire[d]) fuera = mas(fuera, DIRS[d]);
    if (conMadre) fuera = mas(fuera, por(V3{ (float)cel.madreX, (float)cel.madreY, (float)cel.madreZ }, -0.8f));
    const Forma forma = formaDe(cel.especie);
    const float L0 = largoDe(cel.especie), W0 = anchoDe(cel.especie);
    const float caida = forma == AGUJAS_COLGANTES ? 0.75f : (forma == PLUMOSA || forma == PINNADA ? 0.30f : 0.18f);
    for (int k = 0; k < n; ++k) {
        // Direccion: hacia fuera, con mucho azar (no hay dos iguales).
        V3 d{ azar(s) * 2.0f - 1.0f, azar(s) * 2.0f - 1.0f, azar(s) * 2.0f - 1.0f };
        d = unit(mas(d, por(fuera, 0.9f)));
        if (forma == AGUJAS_COLGANTES) d = unit(mas(d, V3{ 0.0f, -0.6f, 0.0f }));
        const float L = L0 * (0.75f + 0.5f * azar(s)) * (lejos ? 1.55f : 1.0f);
        const float W = L * W0 * (0.8f + 0.4f * azar(s)) * (lejos ? 1.25f : 1.0f);
        // ⭐ EN PROFUNDIDAD (2026-12-13, PEDIDO: "haz mas profundo las hojas").
        // Dos capas: la de fuera nace cerca de la cara al aire; la de dentro,
        // hundida hacia la madre y mas oscura (le llega menos luz). Cada
        // ramillete, ademas, corrido de lado: la copa tiene grosor, no es una
        // piel de tarjetas en el mismo punto.
        const bool dentro = !lejos && (k & 1) != 0;
        const float hondo = dentro ? -(0.10f + 0.22f * azar(s)) : (0.12f + 0.22f * azar(s));
        V3 base = mas(centro, por(unit(fuera), hondo));
        base = mas(base, V3{ (azar(s) - 0.5f) * 0.36f, (azar(s) - 0.5f) * 0.30f, (azar(s) - 0.5f) * 0.36f });
        base = mas(base, por(d, 0.02f + 0.06f * azar(s)));
        // El lado de la tarjeta: casi horizontal (las hojas miran al cielo) con un giro propio.
        V3 lado = unit(cruz(d, V3{ 0.0f, 1.0f, 0.0f }));
        if (std::fabs(d.y) > 0.92f) lado = unit(V3{ azar(s) - 0.5f, 0.0f, azar(s) - 0.5f });
        const float giro = (azar(s) - 0.5f) * 1.2f;
        V3 normal = unit(cruz(lado, d));
        lado = unit(mas(por(lado, std::cos(giro)), por(normal, std::sin(giro))));
        normal = unit(cruz(lado, d));
        // La punta cae (peso de la hoja) y los bordes bajan: la V del nervio.
        const V3 punta = mas(mas(base, por(d, L)), V3{ 0.0f, -caida * L * (0.5f + 0.5f * azar(s)), 0.0f });
        const V3 medio = mas(mas(base, por(d, L * 0.5f)), V3{ 0.0f, -caida * L * 0.15f, 0.0f });
        const float hw = W * 0.5f;
        const V3 v = por(normal, -hw * 0.30f);
        const V3 bI = mas(mas(base, por(lado, hw)), v), bD = mas(mas(base, por(lado, -hw)), v);
        const V3 pI = mas(mas(punta, por(lado, hw)), v), pD = mas(mas(punta, por(lado, -hw)), v);
        (void)medio;
        const float Pb = 0.40f, Pt = 1.0f;
        const float TI[4][2] = { { 0.0f, 0.0f }, { 1.0f, 0.0f }, { 1.0f, 1.0f }, { 0.0f, 1.0f } };
        const float TD[4][2] = { { -1.0f, 0.0f }, { 0.0f, 0.0f }, { 0.0f, 1.0f }, { -1.0f, 1.0f } };
        const float PI_[4] = { Pb, Pb, Pt, Pt };
        const float br = (0.82f + 0.18f * (0.5f + 0.5f * d.y)) * (dentro ? 0.80f : 1.0f);   // arriba, claras; dentro, en sombra
        cuadro(base, bI, pI, punta, cel.especie, TI, PI_, br);
        cuadro(bD, base, punta, pD, cel.especie, TD, PI_, br * 0.92f);
        // El ramillete entero cuelga de SU nudo: se mueve rigido.
        anclar(centro, PN, centro, PN);
        anclar(centro, PN, centro, PN);
    }
}

// ============================================================================
// ⭐⭐ LAS RAMAS GRUESAS: DEL TRONCO A LA COPA (2026-12-20)
// ============================================================================
// PEDIDO: "que las hojas tengan un modelo que sea ramas pegadas al arbol o
// ramas muy gruesas y se expandan las ramas y las hojas esten en todo lo
// fisico posible". Las ramitas de cada nudo (construir) son finas: llegan a
// la madera, pero una copa de verdad cuelga de unas pocas RAMAS MAESTRAS que
// salen del tronco y se abren hacia donde esta el follaje. Esto las pone: en
// cada celda de tronco rodeada de copa, hasta tres ramas (separadas entre si
// alrededor del tronco, como los verticilos de un pino o la cruz de un
// encino), cada una hacia donde hay mas follaje y tan larga como el follaje
// que tiene delante (no se salen de la copa), de 0,15 bloques de radio en el
// tronco a 0,03 en la punta, con un codo y una horqueta.
//
// La subida de la rama depende de la hoja: los pinos las llevan casi
// horizontales (los colgantes, algo caidas) y los arboles de hoja ancha,
// subiendo.
//
// `hoja(dx, dy, dz)`: -2 nada; -1 follaje sin forma 3D propia (el ocote);
// >= 0 la especie de Follaje3D que hay en esa celda.
//
// Peso del viento: cero en el tronco (no se mueve), y crece hacia la punta,
// que llega con el mismo ancla que los ramilletes de alrededor.
template <class F>
inline void ramasDeTronco(int x, int y, int z, F hoja, std::vector<Flora3D::Cuadro>& out,
                          std::vector<Anclaje>* anclas = nullptr) {
    using namespace detalle;
    static const int D8[8][2] = { { 1, 0 }, { 1, 1 }, { 0, 1 }, { -1, 1 }, { -1, 0 }, { -1, -1 }, { 0, -1 }, { 1, -1 } };
    int largo[8], especie[8];
    bool alguna = false;
    for (int d = 0; d < 8; ++d) {
        largo[d] = 0; especie[d] = -1;
        for (int k = 1; k <= 4; ++k) {
            const int a = hoja(D8[d][0] * k, 0, D8[d][1] * k), b = hoja(D8[d][0] * k, 1, D8[d][1] * k);
            if (a == -2 && b == -2) break;
            largo[d] = k;
            if (especie[d] < 0) especie[d] = a >= 0 ? a : b;
        }
        if (largo[d] >= 2) alguna = true;
    }
    if (!alguna) return;
    const uint32_t h = hashCelda(x, y, z);
    // Los pinos, en verticilos: una de cada dos alturas lleva ramas.
    bool elegida[8] = {};
    int puestas = 0;
    const int inicio = (int)(h % 8u);
    for (int i = 0; i < 8 && puestas < 3; ++i) {
        const int d = (inicio + i * 3) & 7;
        if (largo[d] < 2) continue;
        if (elegida[(d + 1) & 7] || elegida[(d + 7) & 7]) continue;
        elegida[d] = true;
        ++puestas;
    }
    uint32_t s = h ^ 0x5bd1e995u;
    auto tubo = [&](V3 a, V3 b, float ra, float rb, float pa, float pb, float br) {
        const V3 eje = unit(mas(b, por(a, -1.0f)));
        V3 a1 = unit(cruz(eje, V3{ 0.0f, 1.0f, 0.0f }));
        if (std::fabs(eje.y) > 0.9f) a1 = V3{ 1.0f, 0.0f, 0.0f };
        const V3 a2 = unit(cruz(eje, a1));
        const V3 lados[4] = { a1, a2, por(a1, -1.0f), por(a2, -1.0f) };
        const float T[4][2] = { { -1.0f, 0.0f }, { 1.0f, 0.0f }, { 1.0f, 1.0f }, { -1.0f, 1.0f } };
        for (int k = 0; k < 4; ++k) {
            const V3 l0 = lados[k], l1 = lados[(k + 1) & 3];
            const V3 V[4] = { mas(a, por(l0, ra)), mas(a, por(l1, ra)), mas(b, por(l1, rb)), mas(b, por(l0, rb)) };
            Flora3D::Cuadro q;
            for (int i = 0; i < 4; ++i) {
                q.p[i][0] = V[i].x; q.p[i][1] = V[i].y; q.p[i][2] = V[i].z;
                uvCelda(CELDA_CORTEZA, T[i][0], T[i][1], q.uv[i][0], q.uv[i][1]);
                q.peso[i] = i < 2 ? pa : pb;
            }
            // La cara de abajo, algo mas oscura (la sombra de la propia rama).
            q.brillo = br * (lados[k].y < -0.3f ? 0.72f : (k & 1 ? 0.90f : 1.0f));
            out.push_back(q);
            if (anclas) {
                Anclaje A;
                for (int i = 0; i < 4; ++i) {
                    const V3 X = i < 2 ? a : b;
                    A.a[i][0] = X.x; A.a[i][1] = X.y; A.a[i][2] = X.z;
                    A.peso[i] = i < 2 ? pa : pb;
                }
                anclas->push_back(A);
            }
        }
    };
    for (int d = 0; d < 8; ++d) {
        if (!elegida[d]) continue;
        const int e = especie[d];
        const Forma f = e >= 0 ? formaDe(e) : AGUJAS;
        const float sube = f == SIMPLE || f == PINNADA || f == PLUMOSA ? 0.48f
                         : (f == AGUJAS_COLGANTES ? -0.10f : (f == PEINE ? 0.02f : 0.10f));
        const float diag = (D8[d][0] != 0 && D8[d][1] != 0) ? 1.41421f : 1.0f;
        V3 dir = unit(V3{ (float)D8[d][0], 0.0f, (float)D8[d][1] });
        // Un poco girada: no todas apuntan a los ocho rumbos exactos.
        const float g = (azar(s) - 0.5f) * 0.5f;
        dir = V3{ dir.x * std::cos(g) - dir.z * std::sin(g), 0.0f, dir.x * std::sin(g) + dir.z * std::cos(g) };
        const V3 lado = V3{ -dir.z, 0.0f, dir.x };
        const float L = (std::fmin)(4.2f, 0.85f * (float)largo[d] * diag);
        const V3 B = mas(V3{ 0.5f, 0.30f + 0.40f * azar(s), 0.5f }, por(dir, 0.28f));
        const V3 M = mas(mas(B, por(dir, L * 0.5f)), V3{ 0.0f, sube * L * 0.55f, 0.0f });
        const V3 E = mas(mas(mas(B, por(dir, L)), V3{ 0.0f, sube * L * 0.80f, 0.0f }), por(lado, (azar(s) - 0.5f) * 0.4f));
        const float rB = 0.15f, rM = 0.085f, rE = 0.030f;
        const float pM = 0.15f, pE = 0.30f;
        tubo(B, M, rB, rM, 0.0f, pM, 0.86f);
        tubo(M, E, rM, rE, pM, pE, 0.86f);
        // La horqueta: del codo, hacia un lado y algo arriba.
        const float lf = (azar(s) < 0.5f ? -1.0f : 1.0f);
        const V3 H = mas(mas(M, por(unit(mas(dir, por(lado, lf * 1.1f))), L * 0.42f)), V3{ 0.0f, 0.12f + sube * L * 0.3f, 0.0f });
        tubo(M, H, rM * 0.7f, rE * 0.9f, pM, pE, 0.82f);
    }
}

// ¿De quien cuelga y que caras dan al aire? `tipo(dx, dy, dz)` dice que hay
// al lado: 0 aire (o nada que tape), 1 hoja, 2 madera (tronco o rama), 3 otra
// cosa maciza. La madre: la madera si la toca (primero la de abajo), si no la
// hoja de al lado que lleva al tronco (a dos), si no la hoja de debajo, si no una hoja de al lado (elegida por el azar de la celda).
template <class F>
inline void vecindad(Celda& c, F tipo) {
    static const int D[6][3] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
    int t[6];
    for (int d = 0; d < 6; ++d) { t[d] = tipo(D[d][0], D[d][1], D[d][2]); c.aire[d] = t[d] == 0; }
    c.madreX = c.madreY = c.madreZ = 0;
    c.madreEsMadera = false;
    static const int ORDEN_MADERA[6] = { 3, 0, 1, 4, 5, 2 };       // abajo, los lados, arriba
    for (int k = 0; k < 6; ++k) {
        const int d = ORDEN_MADERA[k];
        if (t[d] == 2) { c.madreX = D[d][0]; c.madreY = D[d][1]; c.madreZ = D[d][2]; c.madreEsMadera = true; return; }
    }
    // A dos de distancia, de lado (o en diagonal, abajo): el tronco esta ahi,
    // asi que la ramita va hacia el por la hoja de en medio.
    static const int LADOS[4] = { 0, 1, 4, 5 };
    for (int k = 0; k < 4; ++k) {
        const int d = LADOS[k];
        if (t[d] == 1 && (tipo(2 * D[d][0], 0, 2 * D[d][2]) == 2 || tipo(2 * D[d][0], -1, 2 * D[d][2]) == 2)) {
            c.madreX = D[d][0]; c.madreZ = D[d][2]; return;
        }
    }
    if (t[3] == 1) { c.madreY = -1; return; }
    const uint32_t h = hashCelda(c.x, c.y, c.z);
    for (int k = 0; k < 4; ++k) {
        const int d = LADOS[(k + (int)(h >> 5)) & 3];
        if (t[d] == 1) { c.madreX = D[d][0]; c.madreZ = D[d][2]; return; }
    }
    if (t[2] == 1) c.madreY = 1;
}

// Lo que suelta al romperse: tantas hojas como ramilletes se dibujan de cerca,
// y un palo si tiene ramita.
struct Botin { int hojas = 0, palos = 0; };
inline Botin botin(const Celda& c) {
    Botin b;
    b.hojas = ramilletes(c.x, c.y, c.z, carasAlAire(c));
    b.palos = (c.madreX != 0 || c.madreY != 0 || c.madreZ != 0) ? 1 : 0;
    return b;
}

} // namespace Follaje3D
