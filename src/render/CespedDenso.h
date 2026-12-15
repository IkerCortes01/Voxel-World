#pragma once
// ============================================================================
// ⭐⭐ EL CESPED DENSO: 100 000 FIBRAS ARRIBA Y 1000 EN CADA PARED, NACIDAS DE
// LOS PIXELES VERDES DE LA TEXTURA
// ============================================================================
// PEDIDO (2026-12-06, 1o): "el modelo de pasto debe ser de 1000 hierbas en un
// solo bloque pegadas a la cara [de arriba] del bloque de pasto, y que se mueva
// con el juego y con la colision de objetos, items, entitys, y el jugador".
// PEDIDO (2026-12-06, 2o): "10,000 fibras que rodean toda la textura e incluso
// salga del bloque en las paredes solo visibles y se conecten [...] en todo el
// pasto por defecto".
// PEDIDO (2026-12-06, 3o): "que el modelo de pasto suba todos los pixeles
// verdes del bloque de pasto desde arriba [...] y que el pasto ahora sean
// 100,000 fibras, 1000 en cada cara norte, sur, este, oeste".
//
// ⭐ DE LOS PIXELES VERDES. Cada fibra nace en un pixel VERDE de la textura del
// bloque (la de arriba para la cara de arriba, la del costado para las
// paredes) y lleva SU color. Donde la textura tiene tierra o una piedrita no
// sale fibra: el cesped es la propia textura levantada en 3D. En las paredes
// es la franja verde de arriba del costado: de ahi salen las 1000 fibras de
// cada cara, hacia fuera y curvandose hacia arriba. Solo en paredes al aire.
//
// ⭐ UN PARCHE, MILES DE COPIAS (INSTANCING). El parche (100 000 + 4 x 1000
// fibras, un triangulo cada una) se sube UNA vez a la GPU. Cada bloque de
// pasto es una INSTANCIA de 8 floats (esquina, lados al aire, color con su
// luz). Dos llamadas por anillo de distancia (arriba y paredes).
//
// ⭐ EL DETALLE BAJA CON LA DISTANCIA. Las fibras estan BARAJADAS: las N
// primeras son un muestreo uniforme de la cara, asi que un anillo lejano
// dibuja solo el principio del parche, con fibras mas anchas.
//
//   anillo   hasta   arriba    cada pared   anchura
//     0      1.5 m   100 000     1000         x1
//     1      3 m      20 000     1000         x1.6
//     2      5.5 m     6 000      600         x2.4
//     3      9 m       2 000      300         x3.5
//     4     16 m         600      120         x5
//     5     28 m         180       40         x8
//     6     40 m          60       15         x12
//
// Las 100 000 van solo en los bloques a tus pies: alli una fibra mide un par
// de pixeles. Mas lejos, 100 000 por bloque serian millones de triangulos de
// menos de un pixel -- invisibles y a precio completo.
//
// ⭐ LA FISICA: viento con rafagas que viajan, temblor por fibra, y el empuje
// de quien la toca. Los empujes llegan de dos clases (signo del radio):
//   radio > 0  cilindro vertical (items, animales, la huella): toca lo que
//              este cerca en planta.
//   radio < 0  ESFERA: el cuerpo del jugador hueso a hueso (tobillos, puntas
//              de los pies, rodillas, pelvis, pecho, manos, cabeza). Toca solo
//              lo que de verdad alcanza, en 3D: la hitbox con su forma.
// La fibra GIRA sobre su raiz (conserva su largo) y bajo el pie se aplasta.
//
// La geometria es pura y la prueban tests/test_cesped_denso.cpp sin OpenGL.
// ============================================================================

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace Cesped {

// 2026-12-07, PEDIDO: "que el pasto solo tenga 1000 fibras de pasto en cada cara
// expuesta del bloque, y que no coma tanta ram, espacio y optimizacion". De 100 000
// a 1000 (arriba y cada pared): el parche pasa de ~29 MB a ~290 KB, y la GPU
// procesa 100 veces menos vertices de cerca. Fibras algo mas anchas (ANILLOS.ancho)
// para que el campo siga cubierto, y el suelo horneado debajo tapa la tierra.
// 2026-12-09, PEDIDO: "mejora mas los fps a 300 fps y simplifica el modelo 3D del
// pasto y no coma ram y fps". Modelo simplificado: 300 fibras arriba y 120 por
// pared (de 1000 y 1000), mas anchas, y solo hasta 24 m (de 40): mas alla el suelo
// horneado ya se ve igual. Parche ~60 KB; de cerca, ~3 veces menos vertices, y
// de lejos la mitad de bloques con fibras.
// ⭐⭐ 2026-12-15, PEDIDO: "quiero que mejores el detalle de las fibras y que sean
// mas detalladas pero en el sentido de mas". El DOBLE de fibras (600 arriba, 200
// por pared), mas finas (ANILLOS.ancho baja de 6.0 a 3.0) y, de cerca, con FORMA:
// hoja afilada de 3 tramos que se CURVA (Bezier), nervio central, haz y enves de
// distinto tono y puntas secas. Ver "LA FIBRA CON FORMA" mas abajo.
constexpr int   FIBRAS = 600;            // las de arriba, por bloque
constexpr int   HIERBAS = FIBRAS;        // (nombre viejo)
// 2026-12-06, PEDIDO: "elimina el bloque de pasto [...] que este por todos lados
// encima de la tierra": el bloque se pinta como tierra y las paredes al aire se
// cubren ENTERAS (antes solo la franja de arriba), asi que llevan 3000.
// 2026-12-06, PEDIDO: "aumenta el volumen del pasto en las caras norte, sur, este,
// oeste para que sean igual de masivas cantidades como en la cara [de arriba]".
// Las mismas 100 000 que arriba. Para no quintuplicar el parche (72 MB), hay UNA
// pared (la -X) y el shader la gira a la que toque (uniform uCara): 29 MB.
constexpr int   FIBRAS_PARED = 200;      // cada pared al aire (se ve de lado: basta menos)
constexpr int   FLOATS_INSTANCIA = 8;    // x y z lados | r g b libre
constexpr int   MAX_EMPUJES = 24;
constexpr float ALTO_MAX = 0.56f;      // 9 px: la fibra mas alta

// ⭐ LA FIBRA CON FORMA (2026-12-15). Cada anillo dibuja sus fibras con `seg`
// tramos: 1 = el triangulo de siempre (lejos), 2 o 3 = hoja afilada que se curva
// (cerca). Las hojas con tramos van en una seccion aparte del parche (MISMAS
// fibras, mismo orden) y se dibujan INDEXADAS: los 7 vertices de una hoja de 3
// tramos se comparten entre sus 5 triangulos (la cache de vertices de la GPU
// los procesa una vez), y la de 2 tramos usa los mismos vertices saltandose el
// nivel del medio. Asi el cambio de anillo no cambia la fibra, solo su forma.
//   anillo   hasta   arriba  pared  anchura  tramos   (antes: arriba pared anchura)
//     0      1.5 m    600    200     x3.0      3        300   120   x6.0
//     1      3 m      600    200     x3.2      3        300   120   x6.4
//     2      5.5 m    300    100     x5.2      1        220    90   x7.2
//     3      9 m      150     64     x8.4      1        140    60   x8.8
//     4     16 m       70     30     x11.5     1         70    30   x11.5
//     5     24 m       30     12     x16       1         30    12   x16
// El DOBLE de fibras donde se ven (hasta 3 m), mas finas (la cobertura, fibras x
// anchura x area de la hoja, solo un 20 % mayor: no se pinta mucho mas, mas fino);
// de 3 a 5.5 m, 300 (antes 220); lejos, las de antes: alli una fibra mide menos de
// un pixel y el suelo horneado ya da el color.
// MEDIDO (A/B dentro del MISMO proceso alternando cada 2 s, consulta de tiempo de
// GPU alrededor del cesped, escena de pasto, UHD 620, calidad fija 1):
//   primer intento (600/600/420/260/120/45, x4.2..x12, 2-3 tramos hasta 5.5 m)
//                                  2.25 ms contra 1.30 del modelo de 300  (+73 %)
//   mas finas (x3.0/x3.2/x4.0)    1.87 contra 1.23   (no era el relleno: eran vertices)
//   anillo 2 en triangulos        1.70 contra 1.21
//   + una sola matriz por vertice (gl_ModelViewProjectionMatrix) y 300 en el anillo 2
//                                  1.57 contra 1.17   (+0.4 ms de GPU, +34 % del cesped)
// Las hojas con tramos solo valen la pena a menos de 3 m (3 vs 2 tramos: 0.06 ms).
struct Anillo { float hasta; int fibras; int pared; float ancho; int seg; };
constexpr int NUM_ANILLOS = 6;
constexpr Anillo ANILLOS[NUM_ANILLOS] = {
    {  1.5f,  600, 200,  3.0f, 3 },
    {  3.0f,  600, 200,  3.2f, 3 },
    {  5.5f,  300, 100,  5.2f, 1 },
    {  9.0f,  150,  64,  8.4f, 1 },
    { 16.0f,   70,  30, 11.5f, 1 },
    { 24.0f,   30,  12, 16.0f, 1 },
};
constexpr float RADIO = 24.0f;

// Los niveles de la hoja con tramos: t a lo largo (0 raiz, 1 punta) y cuanto de
// la anchura de la raiz le queda (se afila hacia la punta).
constexpr int   NIVELES_DET = 3;                         // + la punta
constexpr float T_NIVEL[NIVELES_DET]     = { 0.0f, 0.38f, 0.70f };
constexpr float AFILA_NIVEL[NIVELES_DET] = { 1.0f, 0.78f, 0.50f };
constexpr int   VTX_DET = 2 * NIVELES_DET + 1;           // 7 vertices por hoja
constexpr int   indicesPorFibra(int seg) { return seg <= 1 ? 3 : 6 * (seg - 1) + 3; }
// Donde empieza la seccion de hojas con tramos (en vertices) y cada tramo de
// indices (en indices, no en bytes) dentro del buffer de indices.
constexpr int   primeroDetalle() { return (FIBRAS + FIBRAS_PARED) * 3; }
constexpr int   primerIndice(int seg, bool pared) {
    return (seg >= 3 ? 0 : (FIBRAS + FIBRAS_PARED) * indicesPorFibra(3))
         + (pared ? FIBRAS * indicesPorFibra(seg) : 0);
}
// ⭐ EL CONTROL DE CALIDAD. Con la calidad adaptativa baja (GPU debil: la UHD 620
// en bateria, por ejemplo) la forma se simplifica ANTES que quitar mas fibras:
// por debajo de 0.70 las hojas de 3 tramos pasan a 2, por debajo de 0.45 todo es
// triangulo (el coste de antes por fibra). `segMax` (VW_CESPED_SEG) para A/B.
inline int segmentosConCalidad(int seg, float q, int segMax = 3) {
    if (q < 0.45f) seg = 1;
    else if (q < 0.70f && seg > 2) seg = 2;
    return (std::max)(1, (std::min)(seg, segMax));
}

inline int anilloDe(float d) {
    for (int i = 0; i < NUM_ANILLOS; ++i) if (d <= ANILLOS[i].hasta) return i;
    return -1;
}
inline int hierbasPorDistancia(float d) {
    const int a = anilloDe(d);
    return a < 0 ? 0 : ANILLOS[a].fibras;
}

// Un vertice, en coordenadas LOCALES al bloque (0..1 en x/z; y desde la cara de
// arriba, negativa bajando por la pared). 2026-12-15: TODOS los vertices de una
// fibra llevan su raiz y su punta (antes la raiz llevaba la anchura en lx,lz):
// el shader calcula la curva una vez por vertice, en cualquier nivel.
//   x,y,z  la RAIZ de la fibra
//   h      t a lo largo: 0 raiz, 1 punta (los niveles del medio, 0.38 y 0.70)
//   tono   variacion propia de la fibra
//   lx,lz  punta - raiz en planta
//   ry     punta - raiz en altura
//   r,g,b  el color en ese nivel (el del pixel; las puntas secas, amarillean)
//   cara   0 arriba, 1 -X, 2 +X, 3 -Z, 4 +Z
//   ax,az  media anchura EN ESE NIVEL (ya afilada), con su signo de lado
//   lado   -1 / +1 los bordes, 0 la punta (el nervio central, en el fragmento)
struct Vtx { float x, y, z, h, tono, lx, lz, ry, r, g, b, cara, ax, az, lado; };

// La textura de la que nacen: RGBA de 8 bits, fila 0 = arriba de la imagen.
// Sin imagen (pixels == nullptr) todo cuenta como verde de un tono medio.
struct Imagen { int w = 0, h = 0; const uint8_t* pixels = nullptr; };

inline uint32_t mezclar(uint32_t v) {
    v ^= v >> 16; v *= 0x7feb352dU; v ^= v >> 15; v *= 0x846ca68bU; v ^= v >> 16;
    return v;
}
inline float azar(uint32_t& s) { s = mezclar(s + 0x9E3779B9u); return (float)(s & 0xFFFFFF) / 16777216.0f; }

// ¿Es verde el pixel (u,v)? Devuelve su color (0..1). "Verde": el verde manda
// sobre el rojo y el azul y no es casi negro. Asi la tierra (roja), las
// piedritas (grises) y la sombra honda no echan fibra.
inline bool pixelVerde(const Imagen& im, float u, float v, float& r, float& g, float& b) {
    if (!im.pixels || im.w <= 0 || im.h <= 0) { r = 0.55f; g = 0.75f; b = 0.40f; return true; }
    int x = (int)(u * (float)im.w), y = (int)(v * (float)im.h);
    x = x < 0 ? 0 : (x >= im.w ? im.w - 1 : x);
    y = y < 0 ? 0 : (y >= im.h ? im.h - 1 : y);
    const uint8_t* p = im.pixels + ((size_t)y * (size_t)im.w + (size_t)x) * 4u;
    if (p[3] < 128) return false;                       // transparente: no hay pasto
    r = p[0] / 255.0f; g = p[1] / 255.0f; b = p[2] / 255.0f;
    return g > 0.10f && g >= r * 1.02f && g >= b * 1.02f;
}

// Que parte de la imagen es verde (0..1). Para las pruebas y el registro.
inline float fraccionVerde(const Imagen& im) {
    if (!im.pixels) return 1.0f;
    int n = 0, verdes = 0;
    float r, g, b;
    for (int y = 0; y < im.h; y += 2)
        for (int x = 0; x < im.w; x += 2) {
            ++n;
            if (pixelVerde(im, (x + 0.5f) / im.w, (y + 0.5f) / im.h, r, g, b)) ++verdes;
        }
    return n ? (float)verdes / (float)n : 0.0f;
}

// Una fibra: raiz (x,y,z) con su eje de anchura (ax,az), punta = raiz + (dx,dy,dz),
// el color de la raiz (r,g,b) y el de la punta (pr,pg,pb: las puntas secas).
struct Fibra { float x, y, z, ax, az, dx, dy, dz, tono, r, g, b, pr, pg, pb, cara; };

// El vertice de la fibra `f` en el nivel t, con la anchura `afila` y el lado.
inline Vtx vertice(const Fibra& f, float t, float afila, float lado) {
    const float k = t * t;   // el color seco se nota hacia la punta
    return { f.x, f.y, f.z, t, f.tono, f.dx, f.dz, f.dy,
             f.r + (f.pr - f.r) * k, f.g + (f.pg - f.g) * k, f.b + (f.pb - f.b) * k, f.cara,
             f.ax * afila * lado, f.az * afila * lado, lado };
}
// El triangulo de siempre (3 vertices): raiz izquierda, raiz derecha, punta.
inline void fibraSimple(std::vector<Vtx>& v, const Fibra& f) {
    v.push_back(vertice(f, 0.0f, 1.0f, -1.0f));
    v.push_back(vertice(f, 0.0f, 1.0f, +1.0f));
    v.push_back(vertice(f, 1.0f, 0.0f,  0.0f));
}
// La hoja con tramos (VTX_DET vertices): izquierda y derecha de cada nivel, y la punta.
inline void fibraDetalle(std::vector<Vtx>& v, const Fibra& f) {
    for (int j = 0; j < NIVELES_DET; ++j) {
        v.push_back(vertice(f, T_NIVEL[j], AFILA_NIVEL[j], -1.0f));
        v.push_back(vertice(f, T_NIVEL[j], AFILA_NIVEL[j], +1.0f));
    }
    v.push_back(vertice(f, 1.0f, 0.0f, 0.0f));
}

// El parche: [FIBRAS de arriba, barajadas][FIBRAS_PARED de la pared -X] en
// triangulos (3 vertices cada una), y detras la MISMA lista como hojas con
// tramos (VTX_DET vertices cada una, ver primeroDetalle y construirIndices).
// Donde empieza cada pared en el parche (en vertices). cara: 1..4.
inline int primeroDePared(int cara) { (void)cara; return FIBRAS * 3; }   // una sola pared, girada en el shader

// Los indices de las hojas con tramos: [3 tramos: arriba, pared][2 tramos:
// arriba, pared]. Absolutos (apuntan a la seccion de detalle del parche).
inline std::vector<uint16_t> construirIndices() {
    std::vector<uint16_t> ix;
    const int total = FIBRAS + FIBRAS_PARED;
    ix.reserve((size_t)total * (indicesPorFibra(3) + indicesPorFibra(2)));
    for (int seg = 3; seg >= 2; --seg) {
        // Los niveles que usa: con 3 tramos, todos; con 2, la raiz y el ultimo.
        int nv[NIVELES_DET]; int n = 0;
        for (int j = 0; j < NIVELES_DET; ++j) if (seg >= 3 || j == 0 || j == NIVELES_DET - 1) nv[n++] = j;
        for (int f = 0; f < total; ++f) {
            const int b = primeroDetalle() + f * VTX_DET;
            for (int k = 0; k + 1 < n; ++k) {
                const int l0 = b + nv[k] * 2, r0 = l0 + 1, l1 = b + nv[k + 1] * 2, r1 = l1 + 1;
                ix.push_back((uint16_t)l0); ix.push_back((uint16_t)r0); ix.push_back((uint16_t)l1);
                ix.push_back((uint16_t)l1); ix.push_back((uint16_t)r0); ix.push_back((uint16_t)r1);
            }
            const int lu = b + nv[n - 1] * 2;
            ix.push_back((uint16_t)lu); ix.push_back((uint16_t)(lu + 1)); ix.push_back((uint16_t)(b + VTX_DET - 1));
        }
    }
    return ix;
}

inline std::vector<Vtx> construirParche(const Imagen& arriba = Imagen(), const Imagen& costado = Imagen()) {
    std::vector<Fibra> fs;
    fs.reserve((size_t)(FIBRAS + FIBRAS_PARED));
    auto fibra = [&fs](float x, float y, float z, float ax, float az, float dx, float dy, float dz,
                       float tono, float r, float g, float b, float cara, float seca) {
        // ⭐ PUNTAS SECAS (2026-12-15): `seca` > 0 amarillea la punta hacia la paja.
        fs.push_back({ x, y, z, ax, az, dx, dy, dz, tono, r, g, b,
                       r + (0.80f - r) * seca, g + (0.70f - g) * seca, b + (0.40f - b) * seca, cara });
    };
    uint32_t s = 0xC35Du;

    // --- ARRIBA: rejilla estratificada con temblor; donde la textura no es
    // verde se busca otro sitio verde (y si no lo hay, no se pone).
    {
        const int LADO = (int)std::ceil(std::sqrt((double)FIBRAS));   // 317
        struct Sitio { float x, z, r, g, b; };
        std::vector<Sitio> sitios;
        sitios.reserve((size_t)LADO * LADO);
        for (int i = 0; i < LADO; ++i)
            for (int k = 0; k < LADO; ++k) {
                float x = (i + azar(s)) / (float)LADO, z = (k + azar(s)) / (float)LADO;
                float r, g, b;
                bool ok = pixelVerde(arriba, x, z, r, g, b);
                for (int t = 0; t < 24 && !ok; ++t) {
                    x = azar(s); z = azar(s);
                    ok = pixelVerde(arriba, x, z, r, g, b);
                }
                if (ok) sitios.push_back({ x, z, r, g, b });
            }
        for (int i = (int)sitios.size() - 1; i > 0; --i) {       // Fisher-Yates
            const int j = (int)(azar(s) * (float)(i + 1)) % (i + 1);
            const Sitio t = sitios[i]; sitios[i] = sitios[j]; sitios[j] = t;
        }
        // Siempre FIBRAS (si la textura casi no tiene verde, se repiten sitios).
        for (int n = 0; n < FIBRAS; ++n) {
            const Sitio p = sitios.empty() ? Sitio{ azar(s), azar(s), 0.55f, 0.75f, 0.4f }
                                           : sitios[(size_t)n % sitios.size()];
            // 2026-12-06, PEDIDO: "que cubra 9x9x9 px del bloque desde arriba [...] el
            // pasto debe cubrir la mitad del bloque": de 5 a 9 px de alto (0.32 a
            // 0.56 bloques), casi todas por encima de la mitad.
            // ⭐ MILES DE FORMAS, COMO EN EL CAMPO. Cada fibra es de una clase:
            //   hoja ancha (14 %)  2,6 veces mas ancha, mas baja y caida
            //   tallo fino (10 %)  delgado, alto y casi recto
            //   seca       (5 %)   color paja
            //   brizna     (resto)
            // y crece en MACOLLOS: cada sexto de bloque tiene un centro (movido
            // al azar) y sus fibras se abren hacia fuera desde el, que es como
            // crece el pasto de verdad (no cada pelo hacia un lado distinto).
            const float clase = azar(s);
            float alto  = 0.32f + 0.24f * std::sqrt(azar(s));
            float ancho = 0.0024f + 0.0020f * azar(s);
            float lejosF = 0.03f + 0.10f * azar(s);
            float cr = p.r, cg = p.g, cb = p.b;
            if (clase < 0.14f)      { ancho *= 2.6f; alto *= 0.75f; lejosF += 0.22f; }
            else if (clase < 0.24f) { ancho *= 0.6f; alto = 0.48f + 0.08f * azar(s); lejosF *= 0.4f; }
            else if (clase < 0.29f) { const float k = 0.55f + 0.3f * azar(s);
                                      cr += (0.78f - cr) * k; cg += (0.70f - cg) * k; cb += (0.38f - cb) * k; }
            const float giro  = 6.2831853f * azar(s);
            // El macollo: centro de la celda de 1/6, movido por un hash de la celda.
            const int mx = (int)(p.x * 6.0f), mz = (int)(p.z * 6.0f);
            uint32_t hm = (uint32_t)(mx * 73856093) ^ (uint32_t)(mz * 19349663) ^ 0xA5A5u;
            const float ccx = (mx + 0.25f + 0.5f * azar(hm)) / 6.0f, ccz = (mz + 0.25f + 0.5f * azar(hm)) / 6.0f;
            const float dxm = p.x - ccx, dzm = p.z - ccz;
            const float caida = (std::fabs(dxm) + std::fabs(dzm) > 1e-4f ? std::atan2(dzm, dxm) : 6.2831853f * azar(s))
                              + (azar(s) - 0.5f) * 1.1f;
            const float lejos = lejosF * alto;
            const float tono  = azar(s);
            // 2026-12-15: 1 de cada 6 (de las verdes) con la punta seca, como el
            // pasto de verdad al sol; y una anchura algo mas variada (x0.8-1.25).
            const float seca = (clase >= 0.29f && azar(s) < 0.17f) ? 0.35f + 0.40f * azar(s) : 0.0f;
            ancho *= 0.8f + 0.45f * azar(s);
            fibra(p.x, 0.0f, p.z, std::cos(giro) * ancho, std::sin(giro) * ancho,
                  std::cos(caida) * lejos, alto, std::sin(caida) * lejos, tono, cr, cg, cb, 0.0f, seca);
        }
    }

    // --- LAS PAREDES: 1000 por cara, de la franja verde del costado. Se
    // intercalan (-X, +X, -Z, +Z, -X, ...) para que cualquier principio del
    // tramo tenga de las cuatro por igual.
    // AGRUPADAS POR CARA (antes intercaladas): asi se dibuja SOLO la pared que da
    // al aire y a la camara. MEDIDO: con las 4 juntas la GPU procesaba 36 000
    // vertices por bloque con una sola pared abierta (de 108 a 37 FPS).
    for (int cara = 1; cara <= 1; ++cara) {   // solo la -X: el shader la gira (uCara)
        for (int n = 0; n < FIBRAS_PARED; ++n) {
            float u = 0.0f, vv = 0.0f, r = 0.5f, g = 0.7f, b = 0.4f;
            bool ok = false;
            // El color, de un pixel verde del costado (la franja de arriba); el sitio,
            // en las 9 px de arriba de la pared: "que el pasto cubra la mitad del
            // bloque" tambien por los lados al aire.
            for (int t = 0; t < 64 && !ok; ++t) {
                u = azar(s);
                const float vc = azar(s) * 0.6f;
                ok = pixelVerde(costado, u, vc, r, g, b);
            }
            if (!ok) { r = 0.5f; g = 0.7f; b = 0.4f; }
            u = azar(s);
            vv = 0.985f * azar(s);   // la pared ENTERA (el bloque ya es tierra)
            // Sobre la pared: `u` a lo largo, `vv` hacia abajo desde el borde.
            float x = 0, z = 0, nx = 0, nz = 0;
            switch (cara) {
                case 1: x = 0.0f; z = u; nx = -1; break;
                case 2: x = 1.0f; z = u; nx = +1; break;
                case 3: x = u; z = 0.0f; nz = -1; break;
                default: x = u; z = 1.0f; nz = +1; break;
            }
            const float alto   = 0.10f + 0.16f * azar(s);
            const float ancho  = 0.0028f + 0.0020f * azar(s);
            const float tono   = azar(s);
            const float tx = (nx != 0.0f) ? 0.0f : 1.0f, tz = (nx != 0.0f) ? 1.0f : 0.0f;  // a lo largo
            // 2026-12-06, "que no quede flotando": se pega a la pared (antes 0.45-0.80 del
            // largo hacia fuera: un cepillo de pelos al aire) y nace DENTRO de ella.
            const float afuera = alto * (0.16f + 0.20f * azar(s));
            const float sube   = alto * (0.55f + 0.40f * azar(s));
            const float ladeo  = (azar(s) - 0.5f) * alto * 0.5f;
            // La raiz, medio centimetro DENTRO de la pared: plantada en la tierra.
            const float seca = azar(s) < 0.12f ? 0.30f + 0.40f * azar(s) : 0.0f;
            fibra(x - nx * 0.006f, -vv, z - nz * 0.006f, tx * ancho, tz * ancho,
                  nx * afuera + tx * ladeo, sube, nz * afuera + tz * ladeo, tono, r, g, b, (float)cara, seca);
        }
    }
    // Primero los triangulos (los lee el horneado y los anillos lejanos), luego
    // las mismas fibras como hojas con tramos (los anillos cercanos).
    std::vector<Vtx> v;
    v.reserve(fs.size() * (3 + VTX_DET));
    for (const Fibra& f : fs) fibraSimple(v, f);
    for (const Fibra& f : fs) fibraDetalle(v, f);
    return v;
}

// ============================================================================
// ⭐⭐ EL SUELO HORNEADO DESDE LAS FIBRAS (adios a las texturas de pasto)
// ============================================================================
// PEDIDO (2026-12-06): "que la textura de [Bloque de Pasto UP.png] [Bloque de
// pasto.png] ya no se vean y se remplazen por el pasto 3D".
//
// LA TECNICA (la de los "impostores" de los juegos AAA): la cara del bloque ya
// no muestra un dibujo hecho a mano, sino una FOTO del propio cesped 3D. Al
// arrancar se rasterizan en la CPU las mismas fibras del parche (las mismas
// clases, colores, macollos y caidas) sobre la tierra, vistas desde arriba (la
// cara de arriba) y de frente (la pared). Asi:
//   - de cerca, las fibras 3D tapan una cara que es su propia proyeccion: no
//     hay costura entre lo 3D y lo plano, ni un dibujo distinto entre fibras;
//   - de lejos (mas alla de RADIO), donde ya no se dibujan fibras, el campo se
//     ve EXACTAMENTE como el cesped 3D, y no cuesta ni un vertice mas;
//   - en el inventario, la mano y los bloques que caen, igual.
// Los PNG viejos solo se leen para sacar los verdes de las fibras.
//
// Pintor: de la mas baja a la mas alta (la alta tapa a la baja), cada fibra un
// trazo que adelgaza de la raiz a la punta y se aclara hacia ella (la raiz, en
// la sombra del colchon). Coordenadas en modulo N: la textura empalma sola.
// Salida RGBA de N x N, fila 0 = ABAJO (como la quiere OpenGL).
// Puro (sin OpenGL): lo prueba tests/test_cesped_denso.cpp.
inline const char* const NOMBRE_ARRIBA  = "Cesped 3D horneado arriba";
inline const char* const NOMBRE_COSTADO = "Cesped 3D horneado costado";
constexpr int HORNEO_N = 128;

namespace detalle {
inline void tierraEn(const Imagen& t, float u, float v, float& r, float& g, float& b) {
    if (!t.pixels || t.w <= 0 || t.h <= 0) { r = 0.36f; g = 0.25f; b = 0.16f; return; }
    int x = (int)(u * t.w), y = (int)(v * t.h);
    x = ((x % t.w) + t.w) % t.w; y = ((y % t.h) + t.h) % t.h;
    const uint8_t* p = t.pixels + ((size_t)y * (size_t)t.w + (size_t)x) * 4u;
    r = p[0] / 255.0f; g = p[1] / 255.0f; b = p[2] / 255.0f;
}
// Un trazo de (x0,y0) a (x1,y1) en pixeles, de radio r0 a r1, color c0 a c1.
inline void trazo(std::vector<float>& lienzo, int N, bool envolverY,
                  float x0, float y0, float x1, float y1, float r0, float r1,
                  const float c0[3], const float c1[3]) {
    const float largo = std::sqrt((x1 - x0) * (x1 - x0) + (y1 - y0) * (y1 - y0));
    const int pasos = (std::max)(1, (int)(largo * 2.0f));
    for (int k = 0; k <= pasos; ++k) {
        const float t = (float)k / (float)pasos;
        const float cx = x0 + (x1 - x0) * t, cy = y0 + (y1 - y0) * t, r = r0 + (r1 - r0) * t;
        const float c[3] = { c0[0] + (c1[0] - c0[0]) * t, c0[1] + (c1[1] - c0[1]) * t, c0[2] + (c1[2] - c0[2]) * t };
        const int ix0 = (int)std::floor(cx - r), ix1 = (int)std::floor(cx + r);
        const int iy0 = (int)std::floor(cy - r), iy1 = (int)std::floor(cy + r);
        for (int iy = iy0; iy <= iy1; ++iy)
            for (int ix = ix0; ix <= ix1; ++ix) {
                const float dx = ix + 0.5f - cx, dy = iy + 0.5f - cy;
                if (dx * dx + dy * dy > r * r + 0.15f) continue;
                int px = ((ix % N) + N) % N, py = iy;
                if (envolverY) py = ((py % N) + N) % N;
                else if (py < 0 || py >= N) continue;
                float* d = &lienzo[((size_t)py * N + px) * 4];
                d[0] = c[0]; d[1] = c[1]; d[2] = c[2]; d[3] = 1.0f;   // d[3]: cubierto
            }
    }
}
inline std::vector<uint8_t> aBytes(const std::vector<float>& l) {
    std::vector<uint8_t> out(l.size());
    for (size_t i = 0; i < l.size(); i += 4) {
        for (int c = 0; c < 3; ++c) {
            const float v = l[i + c] < 0.0f ? 0.0f : (l[i + c] > 1.0f ? 1.0f : l[i + c]);
            out[i + c] = (uint8_t)(v * 255.0f + 0.5f);
        }
        out[i + 3] = 255;
    }
    return out;
}
} // namespace detalle

// La cara de ARRIBA: las fibras de arriba del parche, vistas desde lo alto.
// `cubierto` (opcional) devuelve la fraccion de pixeles con fibra encima.
inline std::vector<uint8_t> hornearArriba(const std::vector<Vtx>& parche, const Imagen& tierra,
                                          int N = HORNEO_N, int maxFibras = 24000, float* cubierto = nullptr) {
    std::vector<float> l((size_t)N * N * 4, 0.0f);
    // La tierra, en la sombra del colchon: oscura y algo verdosa (luz filtrada).
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            float r, g, b;
            detalle::tierraEn(tierra, (x + 0.5f) / N, (y + 0.5f) / N, r, g, b);
            float* d = &l[((size_t)y * N + x) * 4];
            d[0] = r * 0.42f; d[1] = g * 0.50f; d[2] = b * 0.36f; d[3] = 0.0f;
        }
    const int n = (std::min)(maxFibras, (std::min)(FIBRAS, (int)parche.size() / 3));
    std::vector<int> orden((size_t)n);
    for (int i = 0; i < n; ++i) orden[(size_t)i] = i;
    std::sort(orden.begin(), orden.end(), [&](int a, int b) {
        return parche[(size_t)a * 3 + 2].ry < parche[(size_t)b * 3 + 2].ry; });
    // Con 1000 fibras por bloque no basta para tapar la imagen: cada fibra se
    // estampa en varias copias desplazadas (como si fuera el cesped de varios
    // bloques encimados), hasta `maxFibras` trazos.
    const int copias = (std::max)(1, maxFibras / (std::max)(1, n));
    for (int c = 0; c < copias; ++c)
    for (int i : orden) {
        const Vtx& raiz = parche[(size_t)i * 3];
        const Vtx& punta = parche[(size_t)i * 3 + 2];
        uint32_t hc = mezclar((uint32_t)c * 0x9E3779B9u + 0x51u);
        const float ox = c == 0 ? 0.0f : azar(hc) * N, oy = c == 0 ? 0.0f : azar(hc) * N;
        const float x0 = raiz.x * N + ox, y0 = raiz.z * N + oy;
        const float x1 = x0 + punta.lx * N * 1.7f, y1 = y0 + punta.lz * N * 1.7f;
        const float alto = punta.ry / ALTO_MAX;                       // 0..1
        const float ancho = std::sqrt(raiz.ax * raiz.ax + raiz.az * raiz.az);   // (2026-12-15: la anchura, en ax,az)
        const float r0 = 0.55f + ancho * N * 0.9f;
        const float tono = 0.88f + 0.24f * raiz.tono;
        const float c0[3] = { raiz.r * 0.55f * tono, raiz.g * 0.60f * tono, raiz.b * 0.50f * tono };
        const float luz = (0.85f + 0.35f * alto) * tono;
        const float c1[3] = { punta.r * luz, punta.g * luz, punta.b * luz };
        detalle::trazo(l, N, true, x0, y0, x1, y1, r0, 0.45f, c0, c1);
    }
    if (cubierto) {
        size_t c = 0;
        for (size_t k = 3; k < l.size(); k += 4) c += l[k] > 0.5f;
        *cubierto = (float)c / (float)(N * N);
    }
    return detalle::aBytes(l);
}

// La PARED: la tierra con las fibras de pared del parche (las de la cara -X),
// vistas de frente. Fila N-1 = el borde de arriba del bloque.
inline std::vector<uint8_t> hornearCostado(const std::vector<Vtx>& parche, const Imagen& tierra,
                                           int N = HORNEO_N, float* cubierto = nullptr) {
    std::vector<float> l((size_t)N * N * 4, 0.0f);
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            float r, g, b;   // la imagen de tierra tiene la fila 0 arriba; el lienzo, abajo
            detalle::tierraEn(tierra, (x + 0.5f) / N, 1.0f - (y + 0.5f) / N, r, g, b);
            float* d = &l[((size_t)y * N + x) * 4];
            d[0] = r * 0.80f; d[1] = g * 0.80f; d[2] = b * 0.80f; d[3] = 0.0f;
        }
    const int ini = primeroDePared(1) / 3;
    const int n = (std::min)((std::min)(FIBRAS_PARED, 14000), (int)parche.size() / 3 - ini);
    std::vector<int> orden;
    for (int i = 0; i < n; ++i) orden.push_back(ini + i);
    // Las de mas abajo primero: las de arriba caen por encima (como en la pared).
    std::sort(orden.begin(), orden.end(), [&](int a, int b) {
        return parche[(size_t)a * 3].y < parche[(size_t)b * 3].y; });
    const int copias = (std::max)(1, 14000 / (std::max)(1, n));   // ver hornearArriba
    for (int c = 0; c < copias; ++c)
    for (int i : orden) {
        const Vtx& raiz = parche[(size_t)i * 3];
        const Vtx& punta = parche[(size_t)i * 3 + 2];
        uint32_t hc = mezclar((uint32_t)c * 0x85EBCA6Bu + 0x77u);
        const float ox = c == 0 ? 0.0f : azar(hc) * N;
        const float x0 = raiz.z * N + ox, y0 = (1.0f + raiz.y) * N;
        const float x1 = x0 + punta.lz * N, y1 = y0 + punta.ry * N;
        const float tono = 0.86f + 0.26f * raiz.tono;
        const float c0[3] = { raiz.r * 0.55f * tono, raiz.g * 0.60f * tono, raiz.b * 0.50f * tono };
        const float c1[3] = { punta.r * 1.05f * tono, punta.g * 1.05f * tono, punta.b * 1.05f * tono };
        detalle::trazo(l, N, false, x0, y0, x1, y1, 1.1f, 0.45f, c0, c1);
    }
    // Y lo que asoma por el borde de arriba: las puntas del cesped de encima.
    uint32_t s = 0xB0DEu;
    for (int k = 0; k < N * 3; ++k) {
        const float x = azar(s) * N, y0 = N - 1 - azar(s) * N * 0.05f;
        const float c0[3] = { 0.20f, 0.34f, 0.12f }, c1[3] = { 0.42f, 0.62f, 0.24f };
        const float g = 0.85f + 0.3f * azar(s);
        const float c1g[3] = { c1[0] * g, c1[1] * g, c1[2] * g };
        detalle::trazo(l, N, false, x, y0, x + (azar(s) - 0.5f) * 6.0f, y0 - 4.0f - azar(s) * N * 0.12f,
                       0.9f, 0.4f, c0, c1g);
    }
    if (cubierto) {
        size_t c = 0;
        for (size_t k = 3; k < l.size(); k += 4) c += l[k] > 0.5f;
        *cubierto = (float)c / (float)(N * N);
    }
    return detalle::aBytes(l);
}


// ⭐ LAS MANCHAS DEL CAMPO (como en los juegos AAA): zonas de varios metros mas
// claras, mas oscuras o mas amarillas. Ruido de valor en metros, continuo, una
// vez POR BLOQUE en el mallador: en el shader costaba 8 hashes por vertice de
// 100 000 fibras. MEDIDO: el swap paso de ~5 ms a 16-49 ms en una UHD 620.
inline float ruidoCampo(float x, float z) {
    auto h = [](int i, int k) {
        uint32_t v = (uint32_t)i * 0x8DA6B343u ^ (uint32_t)k * 0xD8163841u;
        v ^= v >> 13; v *= 0x5BD1E995u; v ^= v >> 15;
        return (float)(v & 0xFFFF) / 65535.0f;
    };
    const float fx = std::floor(x), fz = std::floor(z);
    const int i = (int)fx, k = (int)fz;
    float tx = x - fx, tz = z - fz;
    tx = tx * tx * (3.0f - 2.0f * tx); tz = tz * tz * (3.0f - 2.0f * tz);
    const float a = h(i, k), b = h(i + 1, k), c = h(i, k + 1), d = h(i + 1, k + 1);
    return (a + (b - a) * tx) + ((c + (d - c) * tx) - (a + (b - a) * tx)) * tz;
}
inline void manchaCampo(int wx, int wz, float& r, float& g, float& b) {
    const float m1 = ruidoCampo(wx * 0.11f, wz * 0.11f);
    const float m2 = ruidoCampo(wx * 0.29f + 17.0f, wz * 0.29f + 5.0f);
    const float k = 0.90f + 0.20f * m2;
    r *= (0.86f + 0.24f * m1) * k;
    g *= (0.95f + 0.09f * m1) * k;
    b *= (0.80f - 0.02f * m1) * k;
}

// ⭐ ZONAS DE ALTO. PEDIDO (2026-12-06): "que el pasto pueda haber partes de pasto
// muy largo o semi largo o muy corto o solo corto". Un ruido de ~25 m reparte el
// campo en cuatro clases y las orillas se funden en ~2 m (sin escalones):
//   muy corto 0.40   corto 0.75   semi largo 1.30   muy largo 1.85
// (x la fibra de 0.32-0.56: el muy largo pasa de medio metro, hasta 1 m).
// Va en el 8o float de la instancia y lo usa tambien el sonido de la pisada.
constexpr float ALTOS_ZONA[4] = { 0.40f, 0.75f, 1.30f, 1.85f };
inline float altoZona(int wx, int wz) {
    const float m = 0.80f * ruidoCampo(wx * 0.030f + 91.0f, wz * 0.030f - 37.0f)
                  + 0.20f * ruidoCampo(wx * 0.07f - 11.0f, wz * 0.07f + 63.0f);
    // m ~ 0.1..0.9: cuatro bandas; la orilla se funde en 0.12 de m (~3 bloques).
    const float cortes[3] = { 0.36f, 0.50f, 0.64f };
    float a = ALTOS_ZONA[0];
    for (int i = 0; i < 3; ++i) {
        float t = (m - (cortes[i] - 0.06f)) / 0.12f;
        t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
        t = t * t * (3.0f - 2.0f * t);
        a += (ALTOS_ZONA[i + 1] - ALTOS_ZONA[i]) * t;
    }
    return a;
}

// Bits de "lado al aire" (el 4o float de la instancia).
constexpr int LADO_XMENOS = 1, LADO_XMAS = 2, LADO_ZMENOS = 4, LADO_ZMAS = 8;

// ---------------------------------------------------------------------------
// Los shaders. GLSL 130 como el del terreno; las matrices, las fijas de GL.
// La instancia llega en dos atributos con divisor 1 (o, sin instancing, como
// atributo constante por llamada: el mismo shader vale para los dos caminos).
// ---------------------------------------------------------------------------
inline const char* VERTEX_SHADER = R"(#version 130
in vec3 aPos;              // la RAIZ de la fibra, local, en reposo (todos sus vertices)
in vec2 aDatos;            // x: t a lo largo de la fibra (0 raiz, 1 punta), y: tono propio
in vec3 aLado;             // punta - raiz en reposo (x,z,y)
in vec4 aColor;            // rgb: el color en este nivel; a: la cara (0 arriba, 1..4 paredes)
in vec3 aAncho;            // xy: media anchura en este nivel (afilada, con su lado); z: lado (-1, 0, +1)
in vec4 aInst0;            // esquina del bloque (sobre su cara de arriba) y lados al aire
in vec4 aInst1;            // color del pasto con la luz ya puesta
uniform float uTiempo;
uniform float uAncho;      // cuanto se ensancha la fibra en este anillo
uniform float uCara;       // la pared que se dibuja (1..4): el parche trae solo la -X
uniform int   uNumEmpuje;
uniform vec4  uEmpuje[24];
uniform vec4  uForma[24];  // caja: (medio ancho x, +-medio alto [signo del seno del giro], medio largo z, coseno del giro); x = 0: no es caja
out vec3 vColor;
out float vDist;          // distancia al ojo (la niebla)
out float vLado;          // -1..1 a lo ancho de la hoja (el nervio, en el centro)

float bit(float bits, float b) { return mod(floor(bits / b), 2.0); }
// ⭐ PLANTADA, NO POSADA. PEDIDO (2026-12-06): "que el modelo de pasto este
// incrustado en el bloque y nivel [...] y no quede flotando y este realmente
// plantado". La fibra de arriba nace 2.5 cm DENTRO de la tierra: de canto no
// queda la rendija de luz entre su raiz y el suelo, y el tramo que se ve sale
// de la tierra, como una hoja de verdad.
const float HUNDE = 0.025;

void main() {
    float h = aDatos.x;
    // La pared del parche es la -X (x = 0, a lo largo de z); se gira a la que toque.
    float cara = aColor.a > 0.5 ? uCara : 0.0;
    vec3 pos = aPos;
    vec3 lado = aLado;
    vec2 eje = aAncho.xy;
    if (cara > 1.5) {
        if (cara < 2.5)      { pos.x = 1.0 - pos.x; lado.x = -lado.x; eje.x = -eje.x; }          // +X
        else if (cara < 3.5) { pos.xz = pos.zx; lado.xy = lado.yx; eje = eje.yx; }               // -Z
        else                 { pos.xz = vec2(pos.z, 1.0 - pos.x); lado.xy = vec2(lado.y, -lado.x);
                               eje = vec2(eje.y, -eje.x); }                                       // +Z
    }
    vLado = aAncho.z;
    // ⭐ ANCLADA AL BLOQUE (2026-12-15). aInst0.w = lados (4 bits) + 16 x (8 - nivel).
    float bits = mod(aInst0.w, 16.0);
    float hBloque = (8.0 - floor(aInst0.w / 16.0)) / 8.0;
    // La pared del parche recorre la pared ENTERA de un bloque; se encoge a la
    // mitad de arriba de la pared del PROPIO bloque (su nivel). PEDIDO: fibras
    // "ancladas al bloque y nivel", no colgando por la tierra del hueco.
    if (cara > 0.5) pos.y *= 0.5 * hBloque;
    vec3 esquina = aInst0.xyz;

    // Una pared que NO da al aire no lleva fibras: el triangulo se va fuera
    // de la pantalla y no rasteriza nada.
    if (cara > 0.5) {
        float b = cara < 1.5 ? 1.0 : (cara < 2.5 ? 2.0 : (cara < 3.5 ? 4.0 : 8.0));
        if (bit(bits, b) < 0.5) {
            gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
            vColor = vec3(0.0); vDist = 0.0; vLado = 0.0;
            return;
        }
    }

    vec3 p;
    vec3 raiz = esquina + pos;
    if (cara < 0.5) raiz.y -= HUNDE;   // plantada: la raiz entra en la tierra
    vec3 ancho = vec3(eje.x, 0.0, eje.y) * uAncho;   // de lejos, mas ancha
    if (h < 0.01) {
        // La raiz no se mueve: ni viento ni empujes (2 de los 3 vertices del
        // triangulo, 2 de los 7 de la hoja con tramos).
        p = raiz + ancho;
    } else {
        vec3 tip0 = vec3(lado.x, lado.z, lado.y);          // raiz -> punta en reposo
        // La zona de alto (altoZona): muy corto ... muy largo. Las de las paredes,
        // algo menos (cuelgan de una orilla, no crecen en llano).
        tip0 *= cara < 0.5 ? aInst1.w : 1.0;   // las de pared, sin estirar: pegadas a su bloque
        float alto = length(tip0);

        // Las ORILLAS al aire: la fibra de arriba a menos de 9 cm de un lado
        // abierto se asoma y cuelga, y se junta con las de la pared.
        float asoma = 0.0;
        vec2 fuera = vec2(0.0);
        if (cara < 0.5 && bits > 0.5) {
            vec3 rl = pos;   // la raiz, local al bloque
            float m = 0.09;
            float dxm = bit(bits, 1.0) * (1.0 - clamp(rl.x / m, 0.0, 1.0));
            float dxM = bit(bits, 2.0) * (1.0 - clamp((1.0 - rl.x) / m, 0.0, 1.0));
            float dzm = bit(bits, 4.0) * (1.0 - clamp(rl.z / m, 0.0, 1.0));
            float dzM = bit(bits, 8.0) * (1.0 - clamp((1.0 - rl.z) / m, 0.0, 1.0));
            fuera = vec2(dxM - dxm, dzM - dzm);
            asoma = max(max(dxm, dxM), max(dzm, dzM));
        }

        // Viento: rafagas que viajan en la direccion del viento y un temblor
        // propio de cada fibra. 2026-12-06, PEDIDO: "que no se mueva tan
        // exagerado con el viento": de 0.25-1.05 del largo a 0.05-0.25 (una
        // brisa mece el pasto, no lo peina), y el temblor de 0.15 a 0.04.
        vec2 dirViento = normalize(vec2(0.82, 0.57));
        float frente = dot(raiz.xz, dirViento) * 0.18 - uTiempo * 1.1;
        float rafaga = 0.5 + 0.5 * sin(frente) * sin(frente * 0.37 + 1.3);
        rafaga = rafaga * rafaga;
        float temblor = sin(uTiempo * 3.1 + raiz.x * 9.1 + raiz.z * 7.3 + aDatos.y * 6.28);
        vec2 o = dirViento * (0.05 + 0.20 * rafaga) * alto
               + vec2(-dirViento.y, dirViento.x) * temblor * 0.04 * alto;

        // ⭐⭐ LOS EMPUJES, CON LA FORMA DE LO QUE EMPUJA. PEDIDO (2026-12-06): "que
        // el pasto reaccione realista y se aplaste con la forma del item u objetos
        // y entidades y jugador". Tres formas:
        //   CAJA girada (uForma.x > 0): items, bloques dejados, animales, huella.
        //   ESFERA (uEmpuje.w < 0): el cuerpo del jugador, hueso a hueso.
        //   CILINDRO (lo demas): colibries.
        // Y la FISICA del aplaste: lo que hay encima es un TECHO. La fibra no lo
        // atraviesa: si su punta pasaria por encima de la cara de abajo del
        // objeto, se TUMBA (girando sobre su raiz, sin estirarse) hasta quedar
        // bajo ella, hacia la orilla mas cercana. Bajo un item tirado queda
        // aplastada justo con su silueta; bajo la panza de un pecari, solo la
        // alta se dobla; la que roza la orilla se aparta.
        float aplaste = 0.0;
        float techo = 1.0e5;
        vec2 tumba = vec2(0.0);
        vec3 medio = raiz + tip0 * 0.6;
        for (int i = 0; i < 24; ++i) {
            if (i >= uNumEmpuje) break;
            vec4 e = uEmpuje[i];
            vec4 f = uForma[i];
            float k = 0.0;
            vec2 dir = vec2(0.0, 1.0);
            if (f.x > 0.0) {
                vec2 d = raiz.xz - e.xz;
                float c = f.w, s = sign(f.y) * sqrt(max(1.0 - c * c, 0.0));   // el giro, ya hecho en la CPU
                vec2 l = vec2(c * d.x - s * d.y, s * d.x + c * d.y);   // al espacio de la caja
                vec2 q = abs(l) - f.xz;
                float dist = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0);   // < 0: dentro
                float hy = abs(f.y);
                float base = e.y - hy;
                float alcance = 0.05 + 0.30 * alto;
                if (dist < alcance && base < raiz.y + alto + 0.05 && e.y + hy > raiz.y - 0.2) {
                    vec2 nl = dist > 0.0 ? max(q, 0.0) * sign(l)
                                         : (q.x > q.y ? vec2(sign(l.x), 0.0) : vec2(0.0, sign(l.y)));
                    vec2 nw = vec2(c * nl.x + s * nl.y, -s * nl.x + c * nl.y);
                    if (dot(nw, nw) > 1e-8) dir = normalize(nw);
                    if (dist <= 0.0) { techo = min(techo, base); tumba += dir; }
                    else k = 1.0 - dist / alcance;
                }
            } else if (e.w < 0.0) {
                float rad = -e.w;
                vec2 d = raiz.xz - e.xz;
                float dh = length(d);
                if (dh > 0.001) dir = d / dh;
                if (dh < rad) {                    // bajo la esfera: su punto mas bajo es el techo
                    float base = e.y - sqrt(rad * rad - dh * dh);
                    if (base < raiz.y + alto) { techo = min(techo, base); tumba += dir; }
                }
                float dist = length(medio - e.xyz), r2 = rad + 0.25 * alto;
                if (dist < r2) k = 1.0 - dist / r2;
            } else {
                vec2 d = medio.xz - e.xz;
                float dist = length(d);
                float sobre = medio.y - e.y;
                if (dist < e.w && sobre > -0.8 && sobre < 2.2) {
                    k = 1.0 - dist / e.w;
                    if (dist > 0.001) dir = d / dist;
                    aplaste = max(aplaste, smoothstep(0.45, 0.95, k));
                }
            }
            if (k > 0.0) {
                k = k * k * (3.0 - 2.0 * k);
                o += dir * k * alto * 1.2;
            }
        }
        // ⭐ 2026-12-15: la orilla ya no saca la fibra al vacio. MEDIDO (captura): con
        // alto hasta ~1 m, 0.55 x alto eran ~50 cm flotando sobre el hueco. Ahora se
        // asoma 4 cm como mucho: se dobla sobre el canto, no vuela.
        o += fuera * asoma * min(alto * 0.55, 0.04);

        // La fibra GIRA sobre su raiz: la punta se aparta y baja, sin estirarse.
        vec2 hz = tip0.xz + o;
        float lmax = alto * 0.97;
        float lh = length(hz);
        if (lh > lmax) hz *= lmax / lh;
        float y = sqrt(max(alto * alto - dot(hz, hz), 0.0));
        y *= (1.0 - 0.85 * aplaste);
        // El techo: si no cabe de pie, se tumba bajo el objeto (mismo largo).
        float hMax = max(techo - raiz.y, 0.04 * alto);
        if (y > hMax) {
            y = hMax;
            vec2 td = dot(tumba, tumba) > 1e-8 ? normalize(tumba) : vec2(0.0, 1.0);
            vec2 hd = dot(hz, hz) > 1e-8 ? normalize(hz) : td;
            vec2 m = hd + td * 1.5;
            hz = (dot(m, m) > 1e-6 ? normalize(m) : td) * sqrt(max(alto * alto - y * y, 0.0));
        }
        y -= asoma * min(alto * 0.9, 0.05);       // se dobla sobre el canto, sin colgar al vacio
        // ⭐ LA CURVA (2026-12-15). La punta queda donde siempre; los niveles del
        // medio siguen una Bezier cuadratica con el control a la ALTURA de la
        // punta pero solo al 30 % de su desvio: la hoja sube casi recta y se
        // arquea hacia donde cae (viento, empuje, su propia caida). Con t = 1 es
        // la punta exacta: el triangulo de los anillos lejanos no cambia.
        vec3 punta = vec3(hz.x, y, hz.y);
        vec3 control = vec3(hz.x * 0.30, y, hz.y * 0.30);
        p = raiz + (2.0 * h * (1.0 - h)) * control + (h * h) * punta + ancho;
    }
    // 2026-12-15: una sola matriz por vertice (la MVP ya multiplicada por el driver)
    // y la distancia al ojo desde su posicion (la inversa de la vista, por llamada).
    // La vista no escala: es la misma distancia que length(ojo.xyz).
    gl_Position = gl_ModelViewProjectionMatrix * vec4(p, 1.0);
    vDist = length(p - gl_ModelViewMatrixInverse[3].xyz);
    // El color de su pixel, con el tinte del bioma y la luz del bloque; oscura
    // en la raiz (la sombra de las demas), clara en la punta.
    // (Las manchas del campo ya vienen en aInst1: ver manchaCampo.)
    vColor = aInst1.rgb * aColor.rgb * mix(0.55, 1.28, h * h * (3.0 - 2.0 * h)) * (0.86 + 0.28 * aDatos.y);
}
)";

inline const char* FRAGMENT_SHADER = R"(#version 130
in vec3 vColor;
in float vDist;
in float vLado;
// ⭐ LA MISMA NIEBLA QUE LOS BLOQUES (TerrenoGL.h), y con ella el filtro de
// debajo del agua. PEDIDO (2026-12-06): "que el pasto visto desde dentro del
// agua se le coloque el filtro como los demas bloques". Antes el pasto no
// tenia niebla: bajo el agua se veia nitido y con su verde de superficie.
uniform vec3  uNieblaColor;
uniform float uNieblaIni, uNieblaFin, uNieblaDensidad;
uniform int   uNieblaModo;   // 0 lineal, 1 exp, 2 exp2, 3 sin niebla
void main() {
    float f = 0.0;
    if (uNieblaModo == 0)      f = smoothstep(0.0, 1.0, (vDist - uNieblaIni) / max(uNieblaFin - uNieblaIni, 0.001));
    else if (uNieblaModo == 1) f = 1.0 - exp(-uNieblaDensidad * vDist);
    else if (uNieblaModo == 2) { float d = uNieblaDensidad * vDist; f = 1.0 - exp(-d * d); }
    // ⭐ EL NERVIO Y LAS DOS CARAS (2026-12-15). El centro de la hoja, algo mas
    // claro (el nervio) y los bordes mas oscuros; el enves (la cara de atras)
    // mas apagado que el haz: dos tonos por hoja. Dos productos por fragmento.
    float nervio = 1.0 - abs(vLado);
    vec3 c = vColor * (0.88 + 0.20 * nervio * nervio) * (gl_FrontFacing ? 1.0 : 0.82);
    gl_FragColor = vec4(mix(min(c, vec3(1.0)), uNieblaColor, clamp(f, 0.0, 1.0)), 1.0);
}
)";

} // namespace Cesped
