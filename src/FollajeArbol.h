#pragma once
// ============================================================================
// ⭐⭐ LAS HOJAS YA NO SON BLOQUES: SON EL FOLLAJE DEL ARBOL (2026-12-20)
// ============================================================================
// PEDIDO: "has que las hojas no sean bloques, que sean totalmente el item de
// Hoja, que tambien debe estar en el inventario de creativo, y que las hoajs
// tengan un modelo que sea ramas pegadas al arbol o ramas muy gruesas y se
// expandan las ramas y las hojas esten en todo lo fisico posible, se muevan
// con el aire y con el jugador reaccionan sin perder su forma, solo
// moviendose y no ocupen casillas, si no que sean modelos que dependen de las
// ramas y esten en ellas".
//
// LA DECISION DE DATOS (y por que no hay migracion destructiva):
//
//   Un mundo guardado tiene millones de celdas con los ids de hoja (12-14,
//   179, 185-187, 201, 205, 209, 213, 282, 287, 291, 303, 307). Esas celdas
//   ya dicen exactamente lo que hace falta para dibujar la copa: DONDE hay
//   follaje y DE QUE ESPECIE, pegado a que tronco (Follaje3D::vecindad
//   encadena cada nodo hasta la madera). Asi que el id deja de significar
//   "un bloque de hojas" y pasa a significar "UN NODO DEL FOLLAJE DEL ARBOL
//   aqui": el mismo dato, otra semantica. Consecuencias:
//
//     * MIGRACION = IDENTIDAD. Ni un byte del formato cambia, ni un id se
//       mueve o se reutiliza; un mundo viejo se abre con su copa intacta, y
//       un mundo guardado con esto se abre igual con la version anterior.
//       No hay pasada de conversion que pueda corromper nada ni que cueste
//       tiempo de carga: 0 ms por chunk.
//     * NO OCUPA LA CASILLA: un nodo de follaje no frena (isBlockSolid), el
//       rayo de seleccion lo atraviesa (se pica y se coloca A TRAVES de la
//       copa) y un bloque colocado donde hay follaje lo desplaza (la celda
//       se cuenta como libre al colocar, como la hierba alta).
//     * NO SE COLOCA: el id de hoja no es un item colocable; en el
//       inventario (y en los mundos viejos que los tuvieran) pasa a ser el
//       ITEM Hoja (BLOCK_HOJA_ARBOL), el unico que se ve en el creativo.
//     * SE RECOGE DE LA COPA: si lo primero que cruza la mirada es follaje,
//       el clic izquierdo "arranca" ese ramillete -- lo que se ve es lo que
//       se recoge (Follaje3D::botin: hojas y un palo si tenia ramita).
//     * DEPENDE DEL TRONCO: talar el pie tumba la pieza entera
//       (desprenderEstructura) y la copa se deshace con ella: suelta pocas
//       hojas (cosechaAlTalar), no mil items por arbol.
//     * LA SOMBRA Y LA LUZ: el nodo sigue filtrando la luz del cielo como
//       antes (FOLLAJE: TRANSMISION PARCIAL DE LUZ en main.cpp): bajo la copa
//       sigue habiendo sombra, sin tocar el motor de luz.
//     * LOS COLIBRIES: sus perchas (alturaPercha/elegirPercha) siguen
//       leyendo los mismos ids: un colibri se posa en un nodo del follaje,
//       que ahora es una ramita con hojas. No cambia su interfaz.
//
// EL INTERRUPTOR: VOXELWORLD_HOJAS_BLOQUE=1 vuelve al sistema de antes (las
// hojas como celdas solidas que se seleccionan, se colocan y salen en el
// creativo, la copa lejana en cubos y el viento de vertice suelto). Sirve
// para comparar (A/B) y para revertir sin recompilar.
//
// Puro: sin OpenGL ni mundo. Lo usan main.cpp y los tests.
// ============================================================================

#include "BlockType.h"

#include <cmath>
#include <cstdint>
#include <cstdlib>

namespace Follaje {

// -1 = lo que diga el entorno; 0 / 1 = forzado (los tests prueban los dos modos).
inline int& modoForzado() { static int m = -1; return m; }

// ¿Las hojas son bloques, como antes? (VOXELWORLD_HOJAS_BLOQUE=1)
inline bool hojasSonBloque() {
    const int m = modoForzado();
    if (m >= 0) return m == 1;
    static const bool v = [] {
        const char* e = std::getenv("VOXELWORLD_HOJAS_BLOQUE");
        return e && e[0] == '1';
    }();
    return v;
}

// ¿Es este id un NODO del follaje de un arbol (y no un bloque)?
inline bool esNodoFollaje(BlockType t) { return !hojasSonBloque() && esHojaDeArbol(t); }

// Lo que es una hoja como item: el item Hoja. Lo demas, igual. (Inventario de
// mundos viejos y lo que suelta la copa.)
inline BlockType itemDeHoja(BlockType t) { return esNodoFollaje(t) ? BLOCK_HOJA_ARBOL : t; }

// Fuera del menu creativo: los ids de hoja (su item es la Hoja).
inline bool fueraDelCreativoPorFollaje(BlockType t) { return esNodoFollaje(t); }

// Una celda con follaje se cuenta como LIBRE al colocar: el bloque nuevo
// desplaza las ramillas que hubiera.
inline bool desplazableAlColocar(BlockType t) { return esNodoFollaje(t); }

// ¿Que deja un nodo de la copa cuando el arbol se viene abajo entero? Pocas
// cosas: la copa se rompe al caer. Sin esto, la cuenta "lo que se ve se
// recoge" (7-11 hojas por nodo) soltaba ~1.500 items por arbol talado.
// CALCULADO: la mitad de los nodos da una Hoja y uno de cada 8 un palo (un
// encino de 160 nodos: ~80 hojas y ~20 palos). test_follaje_arbol.cpp lo comprueba.
struct Cosecha { int hojas = 0, palos = 0; };
inline Cosecha cosechaAlTalar(int x, int y, int z) {
    uint32_t h = (uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u ^ (uint32_t)z * 83492791u;
    h ^= h >> 13; h *= 1274126177u; h ^= h >> 16;
    Cosecha c;
    c.hojas = (h & 1u) ? 1 : 0;
    c.palos = ((h >> 3) % 8u) == 0u ? 1 : 0;
    return c;
}

// ============================================================================
// ⭐ EL MOVIMIENTO SIN PERDER LA FORMA (espejo del vertex shader)
// ============================================================================
// PEDIDO: "se muevan con el aire y con el jugador reaccionan sin perder su
// forma, solo moviendose". Antes cada vertice del follaje se apartaba por su
// cuenta (peso por vertice): las tarjetas se estiraban y se doblaban como
// goma. Ahora cada vertice lleva, en la parte entera de su UV, su ANCLA (el
// nudo de la ramilla de la que cuelga, en una rejilla de 1/16 de bloque) y el
// PESO de ese nudo. Todo el desplazamiento se calcula EN EL ANCLA, asi que las
// cuatro esquinas de un ramillete se mueven exactamente igual: se traslada
// entero, rigido. La ramita que une dos nudos lleva en cada punta el ancla de
// su nudo: se tiende entre los dos como una rama elastica (jerarquia
// tronco -> rama -> ramilla -> ramillete) y vuelve sola a su sitio, porque el
// desplazamiento es una funcion del tiempo y de quien esta cerca, sin
// memoria: cuando el jugador se va, el ancla vuelve a la posicion de reposo.
// Coste de CPU por hoja: cero (todo en el vertex shader).
//
// La codificacion (U = u + 1 + pesoQ + 16*qx ; V = v + qy + 64*qz):
//   pesoQ 0..15, q = 32 + 16*(ancla - floor(vertice)) en 0..63 por eje
//   (el ancla a [-2, +2) bloques de la celda del vertice).
constexpr float REJILLA_ANCLA = 16.0f;

inline float ajustarAncla(float a) { return std::round(a * REJILLA_ANCLA) / REJILLA_ANCLA; }

inline int cuantizarEje(float ancla, float vertice) {
    const int k = (int)std::lround((ajustarAncla(ancla) - std::floor(vertice)) * REJILLA_ANCLA) + 32;
    return k < 0 ? 0 : (k > 63 ? 63 : k);
}

inline void codificar(float u, float v, const float P[3], const float A[3], float peso, float& U, float& V) {
    int pq = (int)std::lround(peso * 15.0f);
    pq = pq < 0 ? 0 : (pq > 15 ? 15 : pq);
    const int qx = cuantizarEje(A[0], P[0]), qy = cuantizarEje(A[1], P[1]), qz = cuantizarEje(A[2], P[2]);
    U = u + (float)(1 + pq + 16 * qx);
    V = v + (float)(qy + 64 * qz);
}

// Lo que hace el shader al leerlo (misma aritmetica, para los tests).
inline void decodificar(float U, float V, const float P[3], float& u, float& v, float A[3], float& peso) {
    float cod = std::floor(U);
    u = U - cod;
    cod -= 1.0f;
    const float qx = std::floor((cod + 0.5f) / 16.0f);
    peso = (cod - qx * 16.0f) / 15.0f;
    const float cv = std::floor(V);
    v = V - cv;
    const float qz = std::floor((cv + 0.5f) / 64.0f);
    const float qy = cv - qz * 64.0f;
    A[0] = std::floor(P[0]) + (qx - 32.0f) / REJILLA_ANCLA;
    A[1] = std::floor(P[1]) + (qy - 32.0f) / REJILLA_ANCLA;
    A[2] = std::floor(P[2]) + (qz - 32.0f) / REJILLA_ANCLA;
}

// Quien aparta la copa: xyz y radio (radio < 0: esfera, el cuerpo del
// jugador hueso a hueso; > 0: cilindro, pies de animales e items).
struct Empuje { float x, y, z, w; };

inline float suave(float k) { return k * k * (3.0f - 2.0f * k); }

// El desplazamiento de un ancla: brisa + rafagas que cruzan el bosque (mas
// fuertes con el viento del clima, 0..1) + el temblor propio de cada
// ramillete + lo que lo aparta. ESPEJO EXACTO de TerrenoGL.h (follajeRigido).
inline void desplazar(const float A[3], float peso, float t, float viento,
                      const Empuje* e, int n, float d[3]) {
    const float dvx = 0.82f, dvz = 0.57f;
    float fase = std::sin(A[0] * 12.9898f + A[1] * 78.233f + A[2] * 37.719f) * 43758.5453f;
    fase = (fase - std::floor(fase)) * 6.2831853f;
    float raf = 0.5f + 0.5f * std::sin((A[0] * dvx + A[2] * dvz) * 0.21f - t * 1.4f);
    raf *= raf;
    const float fuerza = 0.35f + 1.30f * viento;
    const float empuja = (0.020f + 0.070f * raf) * fuerza;
    const float tiembla = std::sin(t * (2.1f + 1.6f * viento) + fase) * (0.010f + 0.030f * viento);
    d[0] = (dvx * empuja - dvz * tiembla) * peso;
    d[2] = (dvz * empuja + dvx * tiembla) * peso;
    d[1] = std::sin(t * 2.7f + fase * 1.7f) * (0.006f + 0.014f * viento) * peso;
    for (int i = 0; i < n && i < 16; ++i) {
        float k = 0.0f, fx = 0.0f, fz = 1.0f;
        const float qx = A[0] - e[i].x, qy = A[1] - e[i].y, qz = A[2] - e[i].z;
        if (e[i].w > 0.0f) {
            const float dist = std::sqrt(qx * qx + qz * qz);
            if (dist < e[i].w && qy > -0.8f && qy < 2.2f) {
                k = 1.0f - dist / e[i].w;
                if (dist > 0.001f) { fx = qx / dist; fz = qz / dist; }
            }
        } else {
            const float r = -e[i].w + 0.35f;      // la copa se abre un poco antes de tocarla
            const float dist = std::sqrt(qx * qx + qy * qy + qz * qz);
            if (dist < r) {
                k = 1.0f - dist / r;
                const float dh = std::sqrt(qx * qx + qz * qz);
                if (dh > 0.001f) { fx = qx / dh; fz = qz / dh; }
            }
        }
        if (k > 0.0f) {
            k = suave(k) * (0.25f + 0.75f * peso);
            d[0] += fx * k * 0.38f;
            d[2] += fz * k * 0.38f;
            d[1] += k * 0.10f;                    // se levanta al apartarse, no se hunde
        }
    }
}

} // namespace Follaje
