#pragma once
// ============================================================================
// ⭐⭐ MUSGO Y ENREDADERAS EN LA GPU: 9000 FIBRAS, FORMAS SIN FIN, CRECEN SOLAS
// ============================================================================
// PEDIDO (2026-12-06): "el musgo y enredadera sea de 9000 fibras y formas
// infinitamente aleatorias y realistas y que crezcan poco a poco".
//
// Antes (MusgoEnredadera.h) eran unos 60 quads por cara, hechos en el
// mallador. 9000 fibras por cara en el mallador harian chunks de cientos de
// miles de vertices; asi que van como el cesped (CespedDenso.h): UN parche de
// 9000 fibras subido una vez a la GPU, y cada cara con musgo o enredadera es
// una INSTANCIA (12 floats).
//
// ⭐ FORMAS INFINITAMENTE ALEATORIAS. La forma no esta en el parche: la decide
// el shader con la SEMILLA de la instancia. El musgo es ruido de valor en 3
// octavas sobre la cara, desplazado por la semilla: cada mancha tiene su
// propio contorno, sus huecos y sus islas, y no hay dos iguales (la semilla
// sale de un hash de la posicion: 2^32 formas). La enredadera reparte sus
// fibras en 1-4 tallos que ondulan con la altura del MUNDO (empalman de un
// bloque al de abajo) y en hojas alternas a los dos lados.
//
// ⭐ CRECEN POCO A POCO, con la hora del mundo (sin guardar nada):
//   musgo       cada mancha nace un dia distinto y tarda ~3 dias de juego en
//               cubrir lo suyo: se extiende desde sus centros hacia fuera, y
//               las fibras salen cortas y se alargan.
//   enredadera  baja ~1 bloque por dia de juego desde lo alto de la pared;
//               el bloque N de la columna empieza cuando el de arriba acabo.
// La mitad de todo ya esta crecido al empezar el mundo (nacio "antes").
//
// ⭐ LA FISICA: el mismo viento y los mismos empujes que el cesped (cilindros
// y las esferas del cuerpo, hueso a hueso).
//
// La geometria y el crecimiento son puros: los prueba
// tests/test_musgo_gpu.cpp sin OpenGL.
// ============================================================================

#include <cmath>
#include <cstdint>
#include <vector>

#include "MusgoEnredadera.h"

namespace MusgoGPU {

constexpr int FIBRAS = 9000;
constexpr int FLOATS_INSTANCIA = 12;   // x y z cara | tipo semilla prof tronco | r g b nace

struct Anillo { float hasta; int fibras; };
constexpr int NUM_ANILLOS = 6;
constexpr Anillo ANILLOS[NUM_ANILLOS] = {
    {  3.0f, 9000 }, {  6.0f, 4000 }, { 10.0f, 1800 },
    { 18.0f,  700 }, { 24.0f,  250 }, { 28.0f,   90 },
};
// 2026-12-09, PEDIDO: "mejora mas los fps a 300 fps": el musgo llega a 28 m (de 40).
constexpr float RADIO = 28.0f;
inline int anilloDe(float d) {
    for (int i = 0; i < NUM_ANILLOS; ++i) if (d <= ANILLOS[i].hasta) return i;
    return -1;
}

constexpr float SEG_DIA = 1200.0f;     // un dia de juego (20 min), como SEGUNDOS_POR_DIA

// Un vertice del parche, en coordenadas de la CARA: s a lo largo (0..1), y
// hacia arriba (0..1); h = 0 raiz, 1 punta; a, b: dos azares de la fibra
// (los mismos en sus 3 vertices); lado: -1/+1 en los dos de la raiz, 0 punta.
struct Vtx { float s, y, h, a, b, lado; };

inline uint32_t mezclar(uint32_t v) {
    v ^= v >> 16; v *= 0x7feb352dU; v ^= v >> 15; v *= 0x846ca68bU; v ^= v >> 16;
    return v;
}
inline float azar(uint32_t& s) { s = mezclar(s + 0x9E3779B9u); return (float)(s & 0xFFFFFF) / 16777216.0f; }

// El parche: FIBRAS triangulos repartidos por la cara (rejilla 95x95
// estratificada), barajados para que cualquier principio sea uniforme.
inline std::vector<Vtx> construirParche() {
    const int LADO = (int)std::ceil(std::sqrt((double)FIBRAS));   // 95
    struct Sitio { float s, y; };
    std::vector<Sitio> sitios;
    uint32_t r = 0x6D75u;
    for (int i = 0; i < LADO; ++i)
        for (int k = 0; k < LADO; ++k)
            sitios.push_back({ (i + azar(r)) / (float)LADO, (k + azar(r)) / (float)LADO });
    for (int i = (int)sitios.size() - 1; i > 0; --i) {
        const int j = (int)(azar(r) * (float)(i + 1)) % (i + 1);
        const Sitio t = sitios[i]; sitios[i] = sitios[j]; sitios[j] = t;
    }
    std::vector<Vtx> v;
    v.reserve((size_t)FIBRAS * 3);
    for (int n = 0; n < FIBRAS; ++n) {
        const Sitio& p = sitios[(size_t)n];
        const float a = azar(r), b = azar(r);
        v.push_back({ p.s, p.y, 0.0f, a, b, -1.0f });
        v.push_back({ p.s, p.y, 0.0f, a, b, +1.0f });
        v.push_back({ p.s, p.y, 1.0f, a, b,  0.0f });
    }
    return v;
}

// ---------------------------------------------------------------------------
// EL CRECIMIENTO (lo mismo que hace el shader, aqui para las pruebas y para
// quien quiera saber cuanto le falta a una cara).
// ---------------------------------------------------------------------------
// Cuando nacio la instancia, en dias de juego (negativo: antes de empezar el
// mundo, o sea ya crecida). `nace` va en la instancia.
inline float diaDeNacer(uint32_t semilla) {
    const float u = (float)(mezclar(semilla ^ 0xB0B0u) & 0xFFFF) / 65535.0f;
    return -6.0f + 12.0f * u;          // la mitad, nacida "antes" de empezar
}
// Cuanto lleva crecido el musgo (0..1) a los `dias` del mundo.
inline float crecimientoMusgo(float dias, float nace) {
    const float t = (dias - nace) / 3.0f;
    return t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
}
// ---------------------------------------------------------------------------
// ⭐ SE PROPAGAN (2026-12-13). PEDIDO: "y el musgo y enredaderas se propaguen".
// ---------------------------------------------------------------------------
// Hasta hoy cada mancha crecia en SU cara y ahi se quedaba: una pared sin
// semilla seguia limpia para siempre. Ahora una cara sin semilla propia
// hereda la de la semilla mas cercana de la MISMA pared, con retraso: nace
// cuando la semilla ya cubrio lo suyo (3 dias) mas DIAS_POR_BLOQUE por cada
// bloque de distancia. Asi el musgo avanza por la pared en dias de juego y la
// enredadera se abre a las columnas de al lado.
//
// Sin estado: sale de las mismas semillas (hash de la posicion) y el shader
// ya oculta lo que aun no ha nacido (uDias < nace), asi que no hace falta
// guardar nada ni remallar: la pared se va cubriendo sola con el reloj.
// Una cara CON semilla propia sigue exactamente como antes.
constexpr float DIAS_POR_BLOQUE = 2.0f;
constexpr int ALCANCE_MUSGO = 3;        // bloques (en rombo, por la pared)
constexpr int ALCANCE_ENREDADERA = 2;   // columnas a cada lado

struct Propagado {
    bool musgo = false, enredadera = false;
    float naceMusgo = 0.0f, naceEnredadera = 0.0f;
    int distMusgo = 0, distEnredadera = 0;     // 0 = semilla propia
};
inline float naceSemilla(int wx, int yS, int wz, int cara, int tipo) {
    return diaDeNacer(Musgo::hash(wx, yS, wz, 0xA6E0u + (uint32_t)(cara * 2 + tipo)));
}
inline Propagado propagado(int wx, int wy, int wz, int cara, bool tronco) {
    Propagado p;
    float nx, nz, tx, tz, ox, oz;
    Musgo::ejes(cara, nx, nz, tx, tz, ox, oz);
    const int ti = (int)tx, tk = (int)tz;
    const Musgo::Cubierta propia = Musgo::queLleva(wx, wy, wz, cara, tronco);
    // --- Musgo ---
    if (propia.musgo) {
        p.musgo = true;
        p.naceMusgo = naceSemilla(wx, wy, wz, cara, 0);
    } else {
        float mejor = 1e9f;
        for (int i = -ALCANCE_MUSGO; i <= ALCANCE_MUSGO; ++i)
            for (int j = -ALCANCE_MUSGO; j <= ALCANCE_MUSGO; ++j) {
                const int d = (i < 0 ? -i : i) + (j < 0 ? -j : j);
                if (d == 0 || d > ALCANCE_MUSGO) continue;
                const int sx = wx + ti * i, sy = wy + j, sz = wz + tk * i;
                if (!Musgo::queLleva(sx, sy, sz, cara, tronco).musgo) continue;
                const float jitter = (float)(Musgo::hash(wx, wy, wz, 0x5A5Au + (uint32_t)cara) & 0xFF) / 255.0f;
                const float n = naceSemilla(sx, sy, sz, cara, 0) + 3.0f + DIAS_POR_BLOQUE * (float)(d - 1) + jitter;
                if (n < mejor) { mejor = n; p.distMusgo = d; }
            }
        if (mejor < 1e8f) { p.musgo = true; p.naceMusgo = mejor; }
    }
    // --- Enredadera (por columna) ---
    if (propia.enredadera) {
        p.enredadera = true;
        p.naceEnredadera = naceSemilla(wx, 0, wz, cara, 1);
    } else {
        float mejor = 1e9f;
        for (int i = -ALCANCE_ENREDADERA; i <= ALCANCE_ENREDADERA; ++i) {
            if (i == 0) continue;
            const int sx = wx + ti * i, sz = wz + tk * i;
            if (!Musgo::queLleva(sx, 0, sz, cara, tronco).enredadera) continue;
            const int d = i < 0 ? -i : i;
            const float n = naceSemilla(sx, 0, sz, cara, 1) + 2.0f + DIAS_POR_BLOQUE * (float)(d - 1);
            if (n < mejor) { mejor = n; p.distEnredadera = d; }
        }
        if (mejor < 1e8f) { p.enredadera = true; p.naceEnredadera = mejor; }
    }
    return p;
}

// Cuantos bloques ha bajado la enredadera desde lo alto de su pared.
inline float bloquesEnredadera(float dias, float nace) {
    const float t = dias - nace;
    return t < 0.0f ? 0.0f : t;        // ~1 bloque por dia
}

// ---------------------------------------------------------------------------
// Los shaders. GLSL 130, las matrices fijas de GL. Instancia en tres atributos
// con divisor 1 (o constantes por llamada, sin instancing).
// ---------------------------------------------------------------------------
inline const char* VERTEX_SHADER = R"(#version 130
in vec3 aCara;             // s, y en la cara; h (0 raiz, 1 punta)
in vec3 aAzar;             // a, b de la fibra; lado (-1/+1 raiz, 0 punta)
in vec4 aInst0;            // esquina del bloque y cara (1 -X, 2 +X, 3 -Z, 4 +Z)
in vec4 aInst1;            // tipo (0 musgo, 1 enredadera), semilla, profundidad, tronco
in vec4 aInst2;            // luz rgb y dia en que nacio
uniform float uTiempo;     // segundos (viento)
uniform float uDias;       // dias de juego (crecimiento)
uniform float uAncho;      // de lejos, fibras mas anchas
uniform int   uNumEmpuje;
uniform vec4  uEmpuje[24];
out vec3 vColor;
out float vDist;          // distancia al ojo (la niebla)

// Hash sin seno (Dave Hoskins): mucho mas barato que fract(sin(...)) en GPUs
// integradas. MEDIDO: el musgo costaba un 25 % del cuadro en una UHD 620.
float hash1(vec3 p) { p = fract(p * 0.1031); p += dot(p, p.zyx + 31.32); return fract((p.x + p.y) * p.z); }
float ruido(vec3 p) {                         // ruido de valor, trilineal suave
    vec3 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    float n000 = hash1(i), n100 = hash1(i + vec3(1,0,0)), n010 = hash1(i + vec3(0,1,0)), n110 = hash1(i + vec3(1,1,0));
    float n001 = hash1(i + vec3(0,0,1)), n101 = hash1(i + vec3(1,0,1)), n011 = hash1(i + vec3(0,1,1)), n111 = hash1(i + vec3(1,1,1));
    return mix(mix(mix(n000, n100, f.x), mix(n010, n110, f.x), f.y),
               mix(mix(n001, n101, f.x), mix(n011, n111, f.x), f.y), f.z);
}

void fuera() { gl_Position = vec4(2.0, 2.0, 2.0, 1.0); vColor = vec3(0.0); vDist = 0.0; }

void main() {
    float s = aCara.x, y = aCara.y, h = aCara.z;
    float a = aAzar.x, b = aAzar.y, lado = aAzar.z;
    float cara = aInst0.w;
    float tipo = aInst1.x, semilla = aInst1.y, prof = aInst1.z, tronco = aInst1.w;

    // Los ejes de la cara: n (hacia el aire), t (a lo largo) y la esquina.
    vec3 n, t, o;
    if (cara < 1.5)      { n = vec3(-1,0,0); t = vec3(0,0,1); o = vec3(0,0,0); }
    else if (cara < 2.5) { n = vec3( 1,0,0); t = vec3(0,0,1); o = vec3(1,0,0); }
    else if (cara < 3.5) { n = vec3(0,0,-1); t = vec3(1,0,0); o = vec3(0,0,0); }
    else                 { n = vec3(0,0, 1); t = vec3(1,0,0); o = vec3(0,0,1); }
    vec3 esquina = aInst0.xyz + o;
    float dias = uDias - aInst2.w;           // lo que lleva vivo

    vec3 raiz, punta;                         // en (s, y, d) de la cara
    vec3 color;
    float ancho;
    if (tipo < 0.5) {
        // ---- MUSGO: la forma es ruido con la semilla; crece desde sus centros.
        float crece = clamp(dias / 3.0, 0.0, 1.0);
        vec3 q = vec3(s * 2.6, y * 2.6, semilla * 0.001);
        float forma = ruido(q) * 0.62 + ruido(q * 2.7 + 7.1) * 0.38;   // 2 octavas bastan a 1 bloque
        if (tronco > 0.5) forma += (0.45 - y) * 0.35;         // en el tronco, mas abajo
        float umbral = 1.0 - 0.62 * crece;                    // al crecer, entra mas
        if (crece <= 0.0 || forma < umbral) { fuera(); return; }
        float borde = clamp((forma - umbral) * 6.0, 0.0, 1.0);   // cortas en el borde
        float largo = (0.010 + 0.050 * b * b) * (0.35 + 0.65 * borde) * (0.4 + 0.6 * crece);
        ancho = (0.0040 + 0.0050 * a);
        raiz = vec3(s, y, 0.004);
        punta = vec3(s + (a - 0.5) * largo * 0.8, y + largo * (0.2 + 0.5 * b), 0.004 + largo);
        color = mix(vec3(0.24, 0.40, 0.12), vec3(0.42, 0.58, 0.20), b) * (0.75 + 0.35 * borde);
    } else {
        // ---- ENREDADERA: 1-4 tallos que ondulan con la altura del mundo; la
        // fibra es un tramo del tallo (18 %) o una hoja (el resto).
        float ntal = 1.0 + floor(fract(semilla * 0.000137) * 4.0);
        float k = floor(a * ntal);
        float s0 = 0.12 + 0.76 * fract(semilla * 0.000391 + k * 0.618);
        float onda = 0.03 + 0.05 * fract(semilla * 0.000713 + k * 0.37);
        float fase = 6.2831 * fract(semilla * 0.000251 + k * 0.29);
        float yw = esquina.y + y;
        float sEn = s0 + onda * sin(yw * 3.1 + fase);
        // Lo que ha bajado: prof = bloques que tiene encima con enredadera.
        float bajado = max(dias, 0.0) - prof;            // en bloques, para ESTE bloque
        float hasta = 1.0 - clamp(bajado, 0.0, 1.0);     // se ve de y = hasta a y = 1
        if (y < hasta) { fuera(); return; }
        if (b < 0.18) {
            float y1 = min(y + 0.07, 1.0);
            float s1 = s0 + onda * sin((esquina.y + y1) * 3.1 + fase);
            raiz = vec3(sEn, y, 0.016);
            punta = vec3(s1, y1, 0.016);
            ancho = 0.008;
            color = vec3(0.30, 0.36, 0.16);
        } else {
            float lad = fract(b * 7.31) < 0.5 ? -1.0 : 1.0;
            float largo = 0.035 + 0.06 * fract(b * 3.7);
            raiz = vec3(sEn, y, 0.018);
            punta = vec3(sEn + lad * largo * 0.8, y - largo * 0.25, 0.03 + largo * 0.5);
            ancho = 0.010 + 0.012 * fract(b * 5.3);
            color = mix(vec3(0.20, 0.45, 0.14), vec3(0.40, 0.66, 0.24), fract(b * 11.7));
        }
    }

    // A coordenadas del mundo.
    vec3 R = esquina + t * raiz.x + vec3(0.0, raiz.y, 0.0) + n * raiz.z;
    vec3 P = esquina + t * punta.x + vec3(0.0, punta.y, 0.0) + n * punta.z;
    vec3 eje = normalize(P - R + vec3(1e-5));
    vec3 lat = normalize(cross(eje, n) + vec3(1e-5));
    vec3 p;
    if (h < 0.5) {
        p = R + lat * lado * ancho * uAncho;
    } else {
        // La punta se mece y se aparta (cilindros y esferas, como el cesped).
        vec3 d = P - R;
        float alto = length(d);
        vec2 dirViento = normalize(vec2(0.82, 0.57));
        float temblor = sin(uTiempo * 3.9 + R.x * 7.1 + R.z * 5.3 + a * 6.28);
        vec3 o2 = vec3(dirViento.x, 0.0, dirViento.y) * temblor * 0.10 * alto;   // 2026-12-06: "que no se mueva tan exagerado" (antes 0.25)
        for (int i = 0; i < 24; ++i) {
            if (i >= uNumEmpuje) break;
            vec4 e = uEmpuje[i];
            float k2 = 0.0;
            vec3 dir = n;
            if (e.w > 0.0) {
                vec2 dd = P.xz - e.xz;
                float dist = length(dd);
                float sobre = P.y - e.y;
                if (dist < e.w && sobre > -0.8 && sobre < 2.2) {
                    k2 = 1.0 - dist / e.w;
                    if (dist > 0.001) dir = vec3(dd.x / dist, 0.0, dd.y / dist);
                }
            } else {
                vec3 dd = P - e.xyz;
                float dist = length(dd);
                if (dist < -e.w) { k2 = 1.0 + dist / e.w; if (dist > 0.001) dir = dd / dist; }
            }
            if (k2 > 0.0) { k2 = k2 * k2 * (3.0 - 2.0 * k2); o2 += dir * k2 * alto * 1.5; }
        }
        p = R + normalize(d + o2) * alto;      // gira sobre su raiz, sin estirarse
    }
    vec4 ojo = gl_ModelViewMatrix * vec4(p, 1.0);
    gl_Position = gl_ProjectionMatrix * ojo;
    vDist = length(ojo.xyz);
    vColor = aInst2.rgb * color * mix(0.70, 1.15, h);
}
)";

inline const char* FRAGMENT_SHADER = R"(#version 130
in vec3 vColor;
in float vDist;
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
    gl_FragColor = vec4(mix(min(vColor, vec3(1.0)), uNieblaColor, clamp(f, 0.0, 1.0)), 1.0);
}
)";

} // namespace MusgoGPU
