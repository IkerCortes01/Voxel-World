#pragma once
// ============================================================================
// ⭐ EL OCEANO: OLAS, LUNA Y MAREA (la matematica pura, sin OpenGL)
// ============================================================================
// PEDIDO (2026-12-15): "un nuevo codigo para el oceano, que se generen
// proceduralmente olas, tendre 1 bloque hasta incluso 5 bloques o mas
// dependiendo del clima o de la profundidad, entre menos profundidad menos
// olas, y entre mas, mas olas y mas grandes [...] con espuma [...] y muevan
// entidades, items o bloques tirados y el jugador [...] tambien sea afectado
// por las estaciones de la luna, en luna nueva casi no mueva, pero en luna
// llena llegue hasta 8 metros olas y una nueva funcion, subida y bajada del
// nivel del mar".
//
// QUE HAY AQUI
//   - La ALTURA DE OLA del mar abierto (H, de valle a cresta, en bloques = m):
//     la luna la escala (nueva ~0,3 m, llena 5 m) y el temporal la multiplica
//     hasta x1,6: luna llena + tormenta tropical = 8 m, el tope.
//   - La HONDURA: H se reduce con el fondo (1 - e^(-d/8)) y ademas nunca pasa
//     de 0,8 * fondo (el criterio de rotura de las olas de verdad: una ola mas
//     alta que eso rompe). Las dos cuentas crecen con el fondo: es monotona.
//   - LA FORMA: cuatro olas de Gerstner (trocoidales) que viajan con la
//     dispersion de aguas profundas (w^2 = g k). Las crestas se afilan y los
//     valles se abren, como en el mar.
//   - LA MAREA: semidiurna (dos pleamares por dia del juego), con mareas
//     VIVAS en luna nueva y llena y MUERTAS en los cuartos, como la de verdad.
//   - La VELOCIDAD ORBITAL del agua en la superficie: es lo que empuja al
//     jugador, a los animales, a los items y a los bloques que caen.
//
// ⚠️ LA MISMA OLA EN DOS SITIOS: aqui (la fisica, en CPU) y en el shader del
// oceano (render/OceanoGL.h). El shader NO copia cifras a mano: su texto se
// FABRICA con fuenteGLSL(), que escribe las constantes de este archivo. Asi
// no pueden divergir (tests/test_oceano_olas.cpp lo vigila).
//
// El reloj de las olas da la vuelta cada PERIODO_RELOJ segundos SIN SALTO:
// las frecuencias estan cuantizadas a multiplos de 2*pi/PERIODO_RELOJ, asi
// que en t = PERIODO_RELOJ todas las olas estan en la misma fase que en 0.
// (Un float con la hora sin acotar perderia precision en unas horas.)
// ============================================================================

#include <cmath>
#include <cstdio>
#include <string>

namespace Oceano {

constexpr float PI2 = 6.28318530718f;
constexpr float G = 9.81f;                 // bloques/s^2 (1 bloque = 1 m)
constexpr int   NUM_OLAS = 4;
constexpr float PERIODO_RELOJ = 600.0f;    // s: el reloj de las olas da la vuelta aqui sin salto

// La cota del mar: SEA_LEVEL = 62 y la lamina llena acaba en y = 63.
constexpr int   COTA_AGUA = 62;
constexpr float SUPERFICIE = 63.0f;

// Las cuatro olas: longitud (bloques), giro sobre la direccion del oleaje
// (radianes) y reparto de la altura (suma 1).
constexpr float LONGITUD[NUM_OLAS] = { 61.0f, 37.0f, 23.0f, 13.0f };
constexpr float GIRO[NUM_OLAS]     = { 0.0f, 0.52f, -0.61f, 1.15f };
constexpr float PESO[NUM_OLAS]     = { 0.50f, 0.28f, 0.15f, 0.07f };
constexpr float FASE0[NUM_OLAS]    = { 0.0f, 1.7f, 4.1f, 2.6f };
// La direccion de la que viene el mar de fondo (fija: girarla con el viento
// barreria las fases a miles de bloques del origen y el mar "correria").
constexpr float RUMBO = 0.65f;
// Cuanto se afila la cresta (Gerstner Q): suma de Q*k*A por debajo de 1.
constexpr float AFILADO = 0.80f;

// Altura de ola (m, valle a cresta)
constexpr float H_LUNA_NUEVA = 0.30f;      // PEDIDO: "en luna nueva casi no mueva"
constexpr float H_LUNA_LLENA = 5.00f;      // "1 bloque hasta incluso 5 bloques"
constexpr float TEMPORAL_MAX = 1.60f;      // la tormenta multiplica hasta esto
constexpr float H_MAX = 8.00f;             // PEDIDO: "en luna llena llegue hasta 8 metros"
constexpr float FONDO_ESCALA = 8.0f;       // bloques: a 8 de fondo, 63 % de la ola
constexpr int   FONDO_MAX = 24;            // lo que se mide hacia abajo (mas, ya es "hondo")
constexpr float ROMPE = 0.80f;             // H <= 0,8 * fondo (la ola rompe)

// Marea (bloques sobre/bajo la cota). Visual + fisica, acotada para que en
// la orilla no se vea roto (no se ponen ni quitan bloques de agua).
constexpr float MAREA_MUERTA = 0.20f;
constexpr float MAREA_VIVA = 0.60f;
constexpr float MAREA_TOPE = 0.65f;
constexpr double MES_LUNAR = 29.530588;    // = Atmosfera::MES_LUNAR

// ----------------------------------------------------------------------------
// LAS OLAS, PRECALCULADAS
// ----------------------------------------------------------------------------
struct Ola { float dx, dz, k, w, peso, fase0; };

inline float cuantizar(float w) {
    const float paso = PI2 / PERIODO_RELOJ;
    return std::floor(w / paso + 0.5f) * paso;
}
inline const Ola* olas() {
    static const Ola* t = [] {
        static Ola o[NUM_OLAS];
        for (int i = 0; i < NUM_OLAS; ++i) {
            const float a = RUMBO + GIRO[i];
            o[i].dx = std::cos(a); o[i].dz = std::sin(a);
            o[i].k = PI2 / LONGITUD[i];
            o[i].w = cuantizar(std::sqrt(G * o[i].k));
            o[i].peso = PESO[i];
            o[i].fase0 = FASE0[i];
        }
        return o;
    }();
    return t;
}

// ----------------------------------------------------------------------------
// LUNA, TEMPORAL Y MAREA
// ----------------------------------------------------------------------------
inline float sat(float x) { return x < 0.0f ? 0.0f : (x > 1.0f ? 1.0f : x); }

// Cuanta luna hay (0 nueva .. 1 llena) con los dias de luna (0..29,53).
inline float luzDeLuna(double edad) {
    return (float)(0.5 - 0.5 * std::cos(edad / MES_LUNAR * 6.283185307179586));
}
// Lo que pesa el temporal (0 calma .. 1 tormenta tropical / ventisca), con el
// viento y la lluvia del clima (Clima::Perfil: viento 0,15 despejado .. 1).
inline float temporal(float viento, float lluvia) {
    return sat((viento - 0.15f) / 0.85f * 0.85f + 0.15f * sat(lluvia));
}
// H del mar abierto y hondo (m, valle a cresta). `escala`: la opcion OLEAJE.
inline float alturaMarAbierto(float luna, float temporal01, float escala = 1.0f) {
    const float l = sat(luna);
    const float h = (H_LUNA_NUEVA + (H_LUNA_LLENA - H_LUNA_NUEVA) * l * l) *
                    (1.0f + (TEMPORAL_MAX - 1.0f) * sat(temporal01));
    const float r = h * (escala < 0.0f ? 0.0f : escala);
    return r > H_MAX ? H_MAX : r;
}
// Cuanto de esa ola llega con este fondo (0..1), monotona creciente.
inline float factorFondo(float fondo) {
    if (fondo <= 0.0f) return 0.0f;
    const float tope = 1.0f - std::exp(-(float)FONDO_MAX / FONDO_ESCALA);
    const float f = (1.0f - std::exp(-fondo / FONDO_ESCALA)) / tope;
    return f > 1.0f ? 1.0f : f;
}
// La H que tiene una columna con ese fondo.
inline float alturaLocal(float hAbierto, float fondo) {
    const float h = hAbierto * factorFondo(fondo);
    const float rompe = ROMPE * (fondo < 0.0f ? 0.0f : fondo);
    return h < rompe ? h : rompe;
}
// Cuanto rompe la ola ahi (0 nada .. 1 rompiendo): H cerca del limite.
inline float rotura(float hAbierto, float fondo) {
    if (fondo <= 0.0f) return 0.0f;
    const float libre = hAbierto * factorFondo(fondo);
    return sat((libre / (ROMPE * fondo) - 0.55f) / 0.45f);
}
// La marea (bloques), con los dias de mundo y la edad de la luna. Dos
// pleamares por dia; viva (grande) en luna nueva y llena, muerta en cuartos.
inline float marea(double diasMundo, double edadLuna) {
    const float viva = (float)std::fabs(std::cos(edadLuna / MES_LUNAR * 6.283185307179586));
    const float a = MAREA_MUERTA + (MAREA_VIVA - MAREA_MUERTA) * viva;
    // La pleamar se retrasa ~50 min al dia como la real: sigue a la luna.
    const double fase = (diasMundo * 2.0 - edadLuna / MES_LUNAR * 2.0) * 6.283185307179586;
    float m = a * (float)std::sin(fase);
    if (m > MAREA_TOPE) m = MAREA_TOPE;
    if (m < -MAREA_TOPE) m = -MAREA_TOPE;
    return m;
}

// ----------------------------------------------------------------------------
// LA SUPERFICIE
// ----------------------------------------------------------------------------
// Las fases van RELATIVAS A UN CENTRO (cx, cz), que es donde esta la camara:
// el shader trabaja con coordenadas pequenas y la CPU usa la misma cuenta.
// faseCentro[i] = k (D . centro) - w t + fase0 (en doble, reducida a 2*pi).
struct Estado {
    float hAbierto = 0.0f;     // H del mar abierto (m)
    float marea = 0.0f;        // bloques
    float tiempo = 0.0f;       // s, en [0, PERIODO_RELOJ)
    double cx = 0.0, cz = 0.0; // el centro de las fases
    float faseCentro[NUM_OLAS] = { 0, 0, 0, 0 };
};

inline void fijarCentro(Estado& e, double cx, double cz, float tiempo) {
    const Ola* o = olas();
    e.cx = cx; e.cz = cz; e.tiempo = tiempo;
    for (int i = 0; i < NUM_OLAS; ++i) {
        double f = (double)o[i].k * ((double)o[i].dx * cx + (double)o[i].dz * cz)
                 - (double)o[i].w * (double)tiempo + (double)o[i].fase0;
        f = std::fmod(f, 6.283185307179586);
        if (f < 0.0) f += 6.283185307179586;
        e.faseCentro[i] = (float)f;
    }
}

// La amplitud de cada ola (la mitad de su parte de H) y su afilado Q.
inline float amplitud(int i, float hLocal) { return 0.5f * hLocal * olas()[i].peso; }
inline float afilado(int i, float a) {
    if (a <= 1e-5f) return 0.0f;
    const float q = AFILADO / (olas()[i].k * a * (float)NUM_OLAS);
    return q > 1.0f ? 1.0f : q;
}

struct Punto {
    float y = 0.0f;            // lo que sube la lamina sobre la cota (sin marea)
    float dx = 0.0f, dz = 0.0f;// desplazamiento horizontal de Gerstner
    float vx = 0.0f, vy = 0.0f, vz = 0.0f;   // velocidad orbital del agua (bloques/s)
    float cresta = 0.0f;       // 0..1: lo alto de la ola (para la espuma)
};

// Evalua la ola en la posicion de REPOSO (x, z) relativa al centro.
inline Punto evaluarReposo(const Estado& e, float lx, float lz, float hLocal) {
    Punto p;
    if (hLocal <= 0.0f) return p;
    const Ola* o = olas();
    for (int i = 0; i < NUM_OLAS; ++i) {
        const float a = amplitud(i, hLocal);
        const float q = afilado(i, a);
        const float th = o[i].k * (o[i].dx * lx + o[i].dz * lz) + e.faseCentro[i];
        const float s = std::sin(th), c = std::cos(th);
        p.y  += a * s;
        p.dx += q * a * o[i].dx * c;
        p.dz += q * a * o[i].dz * c;
        // Velocidad de una particula de Gerstner (Q = 1: la fisica de verdad).
        p.vx += a * o[i].w * o[i].dx * s;
        p.vz += a * o[i].w * o[i].dz * s;
        p.vy -= a * o[i].w * c;
    }
    p.cresta = sat(p.y / (0.5f * hLocal) * 1.4f - 0.35f);
    return p;
}

// La altura de la lamina sobre la cota en el punto de MUNDO (x, z): la ola
// mueve el agua tambien de lado, asi que se busca de que punto de reposo
// viene lo que ahora esta en (x, z) (una iteracion de punto fijo basta).
inline Punto evaluar(const Estado& e, double x, double z, float hLocal) {
    const float lx = (float)(x - e.cx), lz = (float)(z - e.cz);
    Punto p0 = evaluarReposo(e, lx, lz, hLocal);
    if (hLocal <= 0.0f) return p0;
    return evaluarReposo(e, lx - p0.dx, lz - p0.dz, hLocal);
}

// ----------------------------------------------------------------------------
// LO QUE EMPUJA EL MAR A UN CUERPO
// ----------------------------------------------------------------------------
// La velocidad horizontal que el mar quiere imponerle a un cuerpo que flota
// ahi: la orbital, mas un tiron hacia la costa donde la ola rompe ("tiren con
// fuerza"). La inercia la pone quien la use: v += (meta - v) * (1 - e^-k dt).
inline void arrastre(const Punto& p, float hLocal, float rompe01, float& vx, float& vz) {
    vx = p.vx; vz = p.vz;
    if (rompe01 > 0.0f && hLocal > 0.0f) {
        const Ola& o = olas()[0];
        const float empuje = rompe01 * 0.6f * std::sqrt(G * hLocal) * sat(p.cresta * 1.5f);
        vx += o.dx * empuje; vz += o.dz * empuje;
    }
}
// Un paso de inercia hacia la velocidad del agua (k: 1/s, mas = mas ligero).
inline float seguir(float v, float meta, float k, float dt) {
    return v + (meta - v) * (1.0f - std::exp(-k * dt));
}

// ----------------------------------------------------------------------------
// EL TEXTO GLSL CON LAS MISMAS CIFRAS
// ----------------------------------------------------------------------------
// Devuelve las constantes y la funcion `olaGerstner` para el shader del
// oceano. Mismos numeros, misma cuenta que evaluarReposo.
inline std::string numeroGLSL(float v) {
    char b[48];
    std::snprintf(b, sizeof(b), "%.9g", (double)v);
    std::string s = b;
    if (s.find('.') == std::string::npos && s.find('e') == std::string::npos) s += ".0";
    return s;
}
inline std::string fuenteGLSL() {
    const Ola* o = olas();
    std::string s;
    s += "const int NUM_OLAS = " + std::to_string(NUM_OLAS) + ";\n";
    auto vec4De = [&](const char* nombre, float a, float b, float c, float d) {
        s += std::string("const vec4 ") + nombre + " = vec4(" + numeroGLSL(a) + ", " + numeroGLSL(b) +
             ", " + numeroGLSL(c) + ", " + numeroGLSL(d) + ");\n";
    };
    vec4De("OLA_DX", o[0].dx, o[1].dx, o[2].dx, o[3].dx);
    vec4De("OLA_DZ", o[0].dz, o[1].dz, o[2].dz, o[3].dz);
    vec4De("OLA_K", o[0].k, o[1].k, o[2].k, o[3].k);
    vec4De("OLA_PESO", o[0].peso, o[1].peso, o[2].peso, o[3].peso);
    s += "const float OLA_AFILADO = " + numeroGLSL(AFILADO) + ";\n";
    s += "const float FONDO_ESCALA = " + numeroGLSL(FONDO_ESCALA) + ";\n";
    s += "const float FONDO_MAX = " + numeroGLSL((float)FONDO_MAX) + ";\n";
    s += "const float ROMPE = " + numeroGLSL(ROMPE) + ";\n";
    s += R"(
float factorFondo(float fondo) {
    if (fondo <= 0.0) return 0.0;
    float tope = 1.0 - exp(-FONDO_MAX / FONDO_ESCALA);
    return min((1.0 - exp(-fondo / FONDO_ESCALA)) / tope, 1.0);
}
float alturaLocal(float hAbierto, float fondo) {
    return min(hAbierto * factorFondo(fondo), ROMPE * max(fondo, 0.0));
}
// p: posicion de reposo relativa al centro. fase: uFaseCentro.
// Devuelve el desplazamiento (x, y, z) y en n la normal.
vec3 olaGerstner(vec2 p, vec4 fase, float hLocal, out vec3 n) {
    vec3 d = vec3(0.0);
    n = vec3(0.0, 1.0, 0.0);
    if (hLocal <= 0.0) return d;
    vec4 a = 0.5 * hLocal * OLA_PESO;
    vec4 q = min(OLA_AFILADO / max(OLA_K * a * float(NUM_OLAS), vec4(1e-5)), vec4(1.0));
    vec4 th = OLA_K * (OLA_DX * p.x + OLA_DZ * p.y) + fase;
    vec4 s = sin(th), c = cos(th);
    d.y = dot(a, s);
    d.x = dot(q * a * OLA_DX, c);
    d.z = dot(q * a * OLA_DZ, c);
    vec4 ka = OLA_K * a;
    n.x = -dot(OLA_DX * ka, c);
    n.z = -dot(OLA_DZ * ka, c);
    n.y = 1.0 - dot(q * ka, s);
    n = normalize(n);
    return d;
}
)";
    return s;
}

}  // namespace Oceano
