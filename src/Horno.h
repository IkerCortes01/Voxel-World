#pragma once

#include "Quimica.h"
#include <cstdint>
#include <istream>
#include <ostream>

#include "BlockType.h"

// ============================================================================
// ⭐ EL HORNO DE BARRO: COMBUSTIBLES, COMBINACIONES Y SU COCCION
// ============================================================================
// PEDIDO: "que al darle clic derecho te abra una seccion donde tenga 6
// casillas, 3 del lado derecho y las otras 3 del lado izquierdo. En el lado
// derecho, la casilla de arriba [...] un mineral, troncos, madera, hojas,
// tierra, arena, piedra, grava, etc., porque es lo que combinaras; la casilla
// de abajo lo mismo; y en la tercera un tipo de combustible, vegetal o
// mineral, como carbon, troncos, tablones, hojas, pero cada uno da mas calor y
// dura mas que otros; los minerales duran mas que los vegetales. El lado
// izquierdo debe dar los compuestos quemados, combinados: por ejemplo cobre
// crudo con cobre crudo y carbon de combustible te dara lingote de cobre. Y tu
// crearas 50 tipos de combinaciones de metales, piedra, polvos, bloques".
//
// Aqui estan las REGLAS, sin mundo ni OpenGL para poder probarlas:
//
//   EL COMBUSTIBLE  cada uno da un CALOR (bajo, medio o alto) y arde unos
//                   segundos. El vegetal arde poco (hojas 3 s, un tronco 30 s)
//                   y el mineral mucho (el carbon, 80 s, y es el unico que da
//                   calor ALTO).
//   LA COMBINACION  dos ingredientes, en cualquier orden, dan un producto.
//                   Cada una pide un calor minimo: secar tierra sale con hojas,
//                   cocer barro pide madera y fundir metal pide carbon.
//   LA COCCION      el horno solo prende una pieza de combustible si hay algo
//                   que cocer, calor suficiente y sitio donde dejarlo: no
//                   quema leña en balde. Sigue cociendo con la pantalla
//                   cerrada.
// ============================================================================
namespace Horno {

// Lo que cabe en una casilla (igual que MAX_STACK_SIZE del inventario; lo
// comprueba un static_assert en main.cpp).
constexpr int TOPE_PILA = 187;

struct Pila {
    BlockType tipo = BLOCK_AIR;
    int n = 0;
    bool vacia() const { return tipo == BLOCK_AIR || n <= 0; }
    void normalizar() { if (n <= 0 || tipo == BLOCK_AIR) { tipo = BLOCK_AIR; n = 0; } }
};

// ---------------------------------------------------------------------------
// EL COMBUSTIBLE
// ---------------------------------------------------------------------------
enum Calor : int { SIN_CALOR = 0, CALOR_BAJO = 1, CALOR_MEDIO = 2, CALOR_ALTO = 3 };

inline const char* nombreDeCalor(int c) {
    switch (c) {
        case CALOR_BAJO:  return "BAJO";
        case CALOR_MEDIO: return "MEDIO";
        case CALOR_ALTO:  return "ALTO";
        default:          return "NINGUNO";
    }
}

struct Combustible {
    int calor = SIN_CALOR;
    float segundos = 0.0f;
    bool mineral = false;
    bool sirve() const { return calor > SIN_CALOR && segundos > 0.0f; }
};

// Solo cuentan los bloques e items enteros del enum: ni niveles parciales ni
// piezas de la mesa de refineria (medio tablon no arde como uno entero).
inline bool esEntero(BlockType t) {
    if (Quimica::es(t)) return true;
    return (int)t > 0 && (int)t <= BLOCK_TYPE_MAX && !esNivelParcial(t);
}
inline bool esTronco(BlockType t) { return esEntero(t) && esTroncoDeArbol(t); }
inline bool esTabla(BlockType t)  { return esEntero(t) && esTablon(t); }
// (2026-12-20: y la Hoja, item: desde que las hojas no son bloques es lo que
// suelta la copa, y arde igual que la hojarasca.)
inline bool esHoja(BlockType t)   { return t == BLOCK_HOJA_ARBOL || (esEntero(t) && esHojaDeArbol(t)); }
inline bool esRama(BlockType t) {
    return t == BLOCK_RAMA_PINO || t == BLOCK_RAMA_ENCINO || t == BLOCK_RAMA_OYAMEL || t == BLOCK_RAMA_OCOTE;
}

inline Combustible combustibleDe(BlockType t) {
    // MINERAL: el que mas calienta y el que mas dura.
    if (t == BLOCK_COAL_ITEM) return { CALOR_ALTO, 80.0f, true };
    // VEGETAL: de la leña gruesa a la hojarasca.
    if (esTronco(t))          return { CALOR_MEDIO, 30.0f, false };
    // ⭐ LOS TABLONES, COMO EL CARBON. PEDIDO: "haz que el horno con tablones
    // de madera puedas usarlo como combustible igual de efectivo que el
    // carbon": mismo calor (ALTO: funde metal) y lo mismo de largo, 80 s.
    // (Antes daban calor MEDIO durante 15 s.)
    if (esTabla(t))           return { CALOR_ALTO, 80.0f, false };
    if (t == BLOCK_PINA_PINO) return { CALOR_MEDIO, 6.0f, false };   // resinosa
    if (esTazonVacio(t))      return { CALOR_MEDIO, 6.0f, false };
    if (esRama(t))            return { CALOR_BAJO, 8.0f, false };
    if (esRaiz(t))            return { CALOR_BAJO, 6.0f, false };
    if (t == BLOCK_STICK)     return { CALOR_BAJO, 5.0f, false };
    if (t == BLOCK_NOPAL_SECO) return { CALOR_BAJO, 4.0f, false };
    if (t == BLOCK_TECHO_HOJAS) return { CALOR_BAJO, 4.0f, false };
    if (esHoja(t))            return { CALOR_BAJO, 3.0f, false };
    if (t == BLOCK_TALLGRASS || t == BLOCK_HILO_IXTLE) return { CALOR_BAJO, 2.0f, false };
    return {};
}

// ---------------------------------------------------------------------------
// LAS COMBINACIONES (50, mas las dos de la magnetita)
// ---------------------------------------------------------------------------
// Un ingrediente es un bloque concreto o una CLASE (cualquier tronco, cualquier
// tablon...): asi el carbon sale de la madera que sea.
constexpr int CUALQUIER_TRONCO = -1;
constexpr int CUALQUIER_TABLON = -2;
constexpr int CUALQUIER_HOJA   = -3;
constexpr int CUALQUIER_RAMA   = -4;

inline bool casa(int ingrediente, BlockType t) {
    switch (ingrediente) {
        case CUALQUIER_TRONCO: return esTronco(t);
        case CUALQUIER_TABLON: return esTabla(t);
        case CUALQUIER_HOJA:   return esHoja(t);
        case CUALQUIER_RAMA:   return esRama(t);
        default:               return ingrediente > 0 && (int)t == ingrediente;
    }
}

struct Receta {
    int a, b;            // los dos ingredientes (en cualquier orden)
    BlockType sale;
    int cuantas;
    int calor;           // el minimo para que cueza
    float segundos;
};

constexpr int NUM_RECETAS = 60;

// ⭐ LAS RECETAS DE LA QUIMICA NO ESTAN EN LA TABLA: SE CALCULAN.
// Son miles (Quimica::coccion): cada una se numera detras de las de la tabla,
// con lo que sale y cuantas metido en el numero.
constexpr int RECETA_MOL = 0x7F000000;
constexpr int ANILLO_MOL = 256;
inline BlockType* anilloDeMoleculas() {
    static thread_local BlockType A[ANILLO_MOL] = {};
    return A;
}
inline int recetaQuimica(BlockType x, BlockType y) {
    const Quimica::Coccion q = Quimica::coccion(x, y);
    if (q.sale == BLOCK_AIR) return -1;
    if (Quimica::Mol::enRango(q.sale)) {
        // Las sustancias calculadas tienen numeros demasiado grandes para
        // meterlos en el de la receta: se apuntan en un anillo y va su puesto.
        BlockType* A = anilloDeMoleculas();
        static thread_local int siguiente = 0;
        int s = -1;
        for (int k = 0; k < ANILLO_MOL; ++k) if (A[k] == q.sale) s = k;
        if (s < 0) { s = siguiente; A[s] = q.sale; siguiente = (siguiente + 1) % ANILLO_MOL; }
        return RECETA_MOL + s * 8 + q.cuantas;
    }
    return NUM_RECETAS + ((int)q.sale - Quimica::BASE) * 8 + q.cuantas;
}
inline const Receta& receta(int i) {
    if (i >= NUM_RECETAS) {
        static thread_local Receta q;
        const int k = i >= RECETA_MOL ? i - RECETA_MOL : i - NUM_RECETAS;
        q.sale = i >= RECETA_MOL ? anilloDeMoleculas()[(k / 8) % ANILLO_MOL] : (BlockType)(Quimica::BASE + k / 8);
        q.cuantas = k % 8;
        q.a = q.b = 0;
        const Quimica::Que que = Quimica::queEs(q.sale);
        // Fundir metal pide carbon; lo demas se hace con lena.
        const bool metal = que.clase == Quimica::ALEACION || que.clase == Quimica::PROPIA ||
                           (que.clase == Quimica::ELEMENTO && Quimica::elemento(que.a).tipo == Quimica::METAL);
        q.calor = metal ? CALOR_ALTO : CALOR_MEDIO;
        q.segundos = 10.0f;
        return q;
    }
    static const Receta R[NUM_RECETAS] = {
        // ---- METALES: se funden con calor ALTO (carbon) ----
        { BLOCK_RAW_COPPER,      BLOCK_RAW_COPPER,      BLOCK_LINGOTE_COBRE,  1, CALOR_ALTO, 12.0f },
        { BLOCK_PEDAZO_COBRE,    BLOCK_PEDAZO_COBRE,    BLOCK_LINGOTE_COBRE,  1, CALOR_ALTO, 12.0f },
        { BLOCK_RAW_COPPER,      BLOCK_PEDAZO_COBRE,    BLOCK_LINGOTE_COBRE,  1, CALOR_ALTO, 12.0f },
        { BLOCK_RAW_COPPER,      BLOCK_COAL_ITEM,       BLOCK_LINGOTE_COBRE,  1, CALOR_ALTO, 10.0f },
        { BLOCK_PEDAZO_COBRE,    BLOCK_COAL_ITEM,       BLOCK_LINGOTE_COBRE,  1, CALOR_ALTO, 10.0f },
        { BLOCK_RAW_ZINC,        BLOCK_RAW_ZINC,        BLOCK_LINGOTE_ZINC,   1, CALOR_ALTO, 10.0f },
        { BLOCK_RAW_ZINC,        BLOCK_COAL_ITEM,       BLOCK_LINGOTE_ZINC,   1, CALOR_ALTO, 8.0f },
        { BLOCK_RAW_COPPER,      BLOCK_RAW_ZINC,        BLOCK_LINGOTE_LATON,  1, CALOR_ALTO, 14.0f },
        { BLOCK_PEDAZO_COBRE,    BLOCK_RAW_ZINC,        BLOCK_LINGOTE_LATON,  1, CALOR_ALTO, 14.0f },
        { BLOCK_LINGOTE_COBRE,   BLOCK_LINGOTE_ZINC,    BLOCK_LINGOTE_LATON,  2, CALOR_ALTO, 12.0f },
        { BLOCK_LINGOTE_COBRE,   BLOCK_RAW_ZINC,        BLOCK_LINGOTE_LATON,  1, CALOR_ALTO, 12.0f },
        { BLOCK_PEDAZO_HEMATITE, BLOCK_PEDAZO_HEMATITE, BLOCK_LINGOTE_HIERRO, 1, CALOR_ALTO, 16.0f },
        { BLOCK_PEDAZO_GOETHITA, BLOCK_PEDAZO_GOETHITA, BLOCK_LINGOTE_HIERRO, 1, CALOR_ALTO, 16.0f },
        { BLOCK_PEDAZO_LIMONITA, BLOCK_PEDAZO_LIMONITA, BLOCK_LINGOTE_HIERRO, 1, CALOR_ALTO, 16.0f },
        { BLOCK_PEDAZO_HEMATITE, BLOCK_PEDAZO_GOETHITA, BLOCK_LINGOTE_HIERRO, 1, CALOR_ALTO, 16.0f },
        // ⭐ LOS CINCO ACEROS DE DOS MINERALES (cada uno con su lingote, los que
        // el jugador anadio al paquete). La limonita con la hematita daba
        // hierro: ahora da su acero.
        { BLOCK_PEDAZO_HEMATITE, BLOCK_PEDAZO_LIMONITA, BLOCK_ACERO_LIMONITA_HEMATITA,  1, CALOR_ALTO, 18.0f },
        { BLOCK_PEDAZO_HEMATITE, BLOCK_PEDAZO_MAGNETITA, BLOCK_ACERO_HEMATITA_MAGNETITA, 1, CALOR_ALTO, 18.0f },
        { BLOCK_PEDAZO_LIMONITA, BLOCK_PEDAZO_MAGNETITA, BLOCK_ACERO_LIMONITA_MAGNETITA, 1, CALOR_ALTO, 18.0f },
        { BLOCK_PEDAZO_MAGNETITA, BLOCK_PIRITA,          BLOCK_ACERO_MAGNETITA_PIRITA,   1, CALOR_ALTO, 18.0f },
        { BLOCK_PIRITA,          BLOCK_PEDAZO_LIMONITA,  BLOCK_ACERO_PIRITA_LIMONITA,    1, CALOR_ALTO, 18.0f },
        { BLOCK_PEDAZO_GOETHITA, BLOCK_PEDAZO_LIMONITA, BLOCK_LINGOTE_HIERRO, 1, CALOR_ALTO, 16.0f },
        { BLOCK_PEDAZO_HEMATITE, BLOCK_COAL_ITEM,       BLOCK_LINGOTE_HIERRO, 1, CALOR_ALTO, 14.0f },
        { BLOCK_PEDAZO_GOETHITA, BLOCK_COAL_ITEM,       BLOCK_LINGOTE_HIERRO, 1, CALOR_ALTO, 14.0f },
        { BLOCK_PEDAZO_LIMONITA, BLOCK_COAL_ITEM,       BLOCK_LINGOTE_HIERRO, 1, CALOR_ALTO, 14.0f },
        { BLOCK_LINGOTE_HIERRO,  BLOCK_COAL_ITEM,       BLOCK_LINGOTE_ACERO,  1, CALOR_ALTO, 18.0f },
        // La mena de hierro y la smithsonita (el zinc de la zona de oxidacion).
        { BLOCK_MINERAL_HIERRO,  BLOCK_MINERAL_HIERRO,  BLOCK_LINGOTE_HIERRO, 1, CALOR_ALTO, 16.0f },
        { BLOCK_MINERAL_HIERRO,  BLOCK_COAL_ITEM,       BLOCK_LINGOTE_HIERRO, 1, CALOR_ALTO, 14.0f },
        { BLOCK_SMITHSONITA,     BLOCK_SMITHSONITA,     BLOCK_LINGOTE_ZINC,   1, CALOR_ALTO, 10.0f },
        { BLOCK_SMITHSONITA,     BLOCK_COAL_ITEM,       BLOCK_LINGOTE_ZINC,   1, CALOR_ALTO, 8.0f },
        // La magnetita, el cuarto oxido de hierro (llego con los cristales).
        { BLOCK_PEDAZO_MAGNETITA, BLOCK_PEDAZO_MAGNETITA, BLOCK_LINGOTE_HIERRO, 1, CALOR_ALTO, 16.0f },
        { BLOCK_PEDAZO_MAGNETITA, BLOCK_COAL_ITEM,      BLOCK_LINGOTE_HIERRO, 1, CALOR_ALTO, 14.0f },
        // ---- PIEDRA Y CAL ----
        { BLOCK_PEDAZO_PIEDRA,   BLOCK_PEDAZO_PIEDRA,   BLOCK_COBBLESTONE,    1, CALOR_MEDIO, 8.0f },
        { BLOCK_COBBLESTONE,     BLOCK_COBBLESTONE,     BLOCK_STONE,          2, CALOR_ALTO, 10.0f },
        { BLOCK_PEDAZO_GRAVA,    BLOCK_PEDAZO_GRAVA,    BLOCK_GRAVEL,         1, CALOR_MEDIO, 6.0f },
        { BLOCK_GRAVEL,          BLOCK_GRAVEL,          BLOCK_COBBLESTONE,    1, CALOR_ALTO, 10.0f },
        { BLOCK_LIMESTONE,       BLOCK_LIMESTONE,       BLOCK_CAL,            4, CALOR_ALTO, 12.0f },
        { BLOCK_PEDAZO_CALIZA,   BLOCK_PEDAZO_CALIZA,   BLOCK_CAL,            1, CALOR_MEDIO, 8.0f },
        { BLOCK_PEDAZO_PEDERNAL, BLOCK_PEDAZO_PEDERNAL, BLOCK_PEDERNAL_AFILADO, 1, CALOR_MEDIO, 8.0f },
        { BLOCK_CAL,             BLOCK_SAND,            BLOCK_MORTERO,        2, CALOR_BAJO, 5.0f },
        { BLOCK_CAL,             BLOCK_CENIZA,          BLOCK_MORTERO,        2, CALOR_BAJO, 5.0f },
        { BLOCK_CAL,             BLOCK_PEDAZO_BARRO,    BLOCK_MORTERO,        2, CALOR_BAJO, 5.0f },
        { BLOCK_MORTERO,         BLOCK_GRAVEL,          BLOCK_COBBLESTONE,    2, CALOR_BAJO, 6.0f },
        { BLOCK_MORTERO,         BLOCK_COBBLESTONE,     BLOCK_STONE,          2, CALOR_MEDIO, 8.0f },
        // ---- BARRO Y ARCILLA ----
        { BLOCK_PEDAZO_BARRO,    BLOCK_PEDAZO_BARRO,    BLOCK_LADRILLO_BARRO, 2, CALOR_MEDIO, 8.0f },
        { BLOCK_CLAY,            BLOCK_CLAY,            BLOCK_LADRILLO_BARRO, 4, CALOR_MEDIO, 10.0f },
        { BLOCK_PEDAZO_BARRO,    BLOCK_SAND,            BLOCK_LADRILLO_BARRO, 2, CALOR_MEDIO, 8.0f },
        { BLOCK_CLAY,            BLOCK_SAND,            BLOCK_LADRILLO_BARRO, 3, CALOR_MEDIO, 10.0f },
        { BLOCK_CLAY_DIRT,       BLOCK_CLAY_DIRT,       BLOCK_CLAY,           1, CALOR_BAJO, 6.0f },
        { BLOCK_CLAY_SAND,       BLOCK_CLAY_SAND,       BLOCK_CLAY,           1, CALOR_BAJO, 6.0f },
        // ---- TIERRA ----
        { BLOCK_DIRT,            BLOCK_DIRT,            BLOCK_DIRT_POWDER,    4, CALOR_BAJO, 5.0f },
        { BLOCK_PEDAZO_TIERRA,   BLOCK_PEDAZO_TIERRA,   BLOCK_DIRT_POWDER,    1, CALOR_BAJO, 3.0f },
        { BLOCK_GRASS,           BLOCK_GRASS,           BLOCK_DIRT,           2, CALOR_BAJO, 5.0f },
        // ---- VEGETAL: carbon de la leña, ceniza de lo menudo ----
        { CUALQUIER_TRONCO,      CUALQUIER_TRONCO,      BLOCK_COAL_ITEM,      2, CALOR_MEDIO, 10.0f },
        { CUALQUIER_TABLON,      CUALQUIER_TABLON,      BLOCK_COAL_ITEM,      1, CALOR_MEDIO, 8.0f },
        { CUALQUIER_TRONCO,      CUALQUIER_TABLON,      BLOCK_COAL_ITEM,      1, CALOR_MEDIO, 8.0f },
        { CUALQUIER_TRONCO,      CUALQUIER_RAMA,        BLOCK_COAL_ITEM,      1, CALOR_MEDIO, 8.0f },
        { CUALQUIER_HOJA,        CUALQUIER_HOJA,        BLOCK_CENIZA,         1, CALOR_BAJO, 3.0f },
        { CUALQUIER_RAMA,        CUALQUIER_RAMA,        BLOCK_CENIZA,         1, CALOR_BAJO, 4.0f },
        { BLOCK_STICK,           BLOCK_STICK,           BLOCK_CENIZA,         1, CALOR_BAJO, 3.0f },
        { BLOCK_PINA_PINO,       BLOCK_PINA_PINO,       BLOCK_CENIZA,         1, CALOR_BAJO, 3.0f },
    };
    return R[i < 0 ? 0 : (i >= NUM_RECETAS ? NUM_RECETAS - 1 : i)];
}

// La combinacion de dos ingredientes, en cualquier orden; -1 si no hay.
inline int recetaDe(BlockType x, BlockType y) {
    if (x == BLOCK_AIR || y == BLOCK_AIR) return -1;
    for (int i = 0; i < NUM_RECETAS; ++i) {
        const Receta& r = receta(i);
        if ((casa(r.a, x) && casa(r.b, y)) || (casa(r.a, y) && casa(r.b, x))) return i;
    }
    return recetaQuimica(x, y);
}

// ¿Sirve de ingrediente en alguna combinacion?
inline bool esIngrediente(BlockType t) {
    if (Quimica::es(t) || Quimica::esFuente(t)) return true;
    for (int i = 0; i < NUM_RECETAS; ++i)
        if (casa(receta(i).a, t) || casa(receta(i).b, t)) return true;
    return false;
}

// ---------------------------------------------------------------------------
// EL ESTADO DE UN HORNO Y SU COCCION
// ---------------------------------------------------------------------------
constexpr int ENTRADAS = 2;
constexpr int SALIDAS = 3;

struct Estado {
    Pila entrada[ENTRADAS];
    Pila combustible;
    Pila salida[SALIDAS];
    float fuego = 0.0f;        // segundos que le quedan a la pieza que arde
    float fuegoTotal = 0.0f;   // lo que duraba entera (para dibujar la llama)
    int calor = SIN_CALOR;     // el calor de la pieza que arde
    float avance = 0.0f;       // segundos cocidos de la combinacion en curso

    bool ardiendo() const { return fuego > 0.0f; }
    bool vacio() const {
        if (!combustible.vacia()) return false;
        for (const Pila& p : entrada) if (!p.vacia()) return false;
        for (const Pila& p : salida) if (!p.vacia()) return false;
        return true;
    }
};

// La combinacion que toca con lo que hay en las dos casillas; -1 si ninguna.
inline int recetaDe(const Estado& e) {
    if (e.entrada[0].vacia() || e.entrada[1].vacia()) return -1;
    return recetaDe(e.entrada[0].tipo, e.entrada[1].tipo);
}

// La casilla de salida donde caben `n` de `tipo`: primero una que ya tenga de
// lo mismo, si no una vacia; -1 si no cabe.
inline int dondeCabe(const Estado& e, BlockType tipo, int n) {
    for (int i = 0; i < SALIDAS; ++i)
        if (!e.salida[i].vacia() && e.salida[i].tipo == tipo && e.salida[i].n + n <= TOPE_PILA) return i;
    for (int i = 0; i < SALIDAS; ++i)
        if (e.salida[i].vacia()) return i;
    return -1;
}

// Por que no cuece (para decirselo al jugador).
enum Aviso { COCIENDO, FALTA_INGREDIENTE, NO_COMBINAN, FALTA_COMBUSTIBLE, FALTA_CALOR, SALIDA_LLENA };

inline Aviso avisoDe(const Estado& e) {
    if (e.entrada[0].vacia() || e.entrada[1].vacia()) return FALTA_INGREDIENTE;
    const int i = recetaDe(e);
    if (i < 0) return NO_COMBINAN;
    const Receta& r = receta(i);
    if (dondeCabe(e, r.sale, r.cuantas) < 0) return SALIDA_LLENA;
    if (e.ardiendo()) return e.calor >= r.calor ? COCIENDO : FALTA_CALOR;
    const Combustible c = combustibleDe(e.combustible.tipo);
    if (e.combustible.vacia() || !c.sirve()) return FALTA_COMBUSTIBLE;
    return c.calor >= r.calor ? COCIENDO : FALTA_CALOR;
}

// El horno, `dt` segundos despues. Devuelve cuantas cosas ha sacado.
inline int paso(Estado& e, float dt) {
    int hechas = 0;
    int guardia = 4096;
    while (dt > 0.0f && guardia-- > 0) {
        const int i = recetaDe(e);
        const Receta* r = i >= 0 ? &receta(i) : nullptr;
        const bool cabe = r && dondeCabe(e, r->sale, r->cuantas) >= 0;

        if (e.fuego <= 0.0f) {
            // Apagado: solo prende otra pieza si va a servir de algo.
            e.fuego = 0.0f;
            e.calor = SIN_CALOR;
            const Combustible c = combustibleDe(e.combustible.tipo);
            if (!cabe || e.combustible.vacia() || !c.sirve() || c.calor < r->calor) {
                e.avance = 0.0f;   // se enfria
                break;
            }
            e.combustible.n -= 1;
            e.combustible.normalizar();
            e.fuego = e.fuegoTotal = c.segundos;
            e.calor = c.calor;
        }

        const bool cuece = cabe && e.calor >= r->calor;
        float d = dt < e.fuego ? dt : e.fuego;
        if (cuece && r->segundos - e.avance < d) d = r->segundos - e.avance;
        if (d < 1e-4f) d = 1e-4f;
        e.fuego -= d;
        dt -= d;
        if (e.fuego < 1e-5f) e.fuego = 0.0f;
        if (!cuece) {
            e.avance = 0.0f;
            continue;
        }
        e.avance += d;
        if (e.avance >= r->segundos - 1e-4f) {
            const int s = dondeCabe(e, r->sale, r->cuantas);
            e.salida[s].tipo = r->sale;
            e.salida[s].n += r->cuantas;
            for (Pila& p : e.entrada) { p.n -= 1; p.normalizar(); }
            e.avance = 0.0f;
            hechas += r->cuantas;
        }
    }
    return hechas;
}

// ---------------------------------------------------------------------------
// GUARDADO (con el mundo: hornos.dat)
// ---------------------------------------------------------------------------
inline void escribir(std::ostream& f, const Estado& e) {
    auto pila = [&](const Pila& p) {
        const int32_t v[2] = { (int32_t)p.tipo, (int32_t)p.n };
        f.write(reinterpret_cast<const char*>(v), sizeof(v));
    };
    for (const Pila& p : e.entrada) pila(p);
    pila(e.combustible);
    for (const Pila& p : e.salida) pila(p);
    const float v[3] = { e.fuego, e.fuegoTotal, e.avance };
    const int32_t c = e.calor;
    f.write(reinterpret_cast<const char*>(v), sizeof(v));
    f.write(reinterpret_cast<const char*>(&c), sizeof(c));
}

// Lee un horno; false si el archivo se acaba. Lo que no tenga sentido (un
// bloque fuera de rango, una cuenta imposible) se deja vacio.
inline bool leer(std::istream& f, Estado& e) {
    auto pila = [&](Pila& p) {
        int32_t v[2] = { 0, 0 };
        f.read(reinterpret_cast<char*>(v), sizeof(v));
        p.tipo = (BlockType)v[0];
        p.n = v[1];
        if (v[0] <= 0 || (v[0] > BLOCK_TYPE_MAX && !Quimica::es((BlockType)v[0])) || v[1] <= 0 || v[1] > TOPE_PILA) p = Pila();
    };
    for (Pila& p : e.entrada) pila(p);
    pila(e.combustible);
    for (Pila& p : e.salida) pila(p);
    float v[3] = { 0.0f, 0.0f, 0.0f };
    int32_t c = 0;
    f.read(reinterpret_cast<char*>(v), sizeof(v));
    f.read(reinterpret_cast<char*>(&c), sizeof(c));
    if (!f) return false;
    auto sano = [](float x, float tope) { return x >= 0.0f && x <= tope ? x : 0.0f; };
    e.fuego = sano(v[0], 1000.0f);
    e.fuegoTotal = sano(v[1], 1000.0f);
    e.avance = sano(v[2], 1000.0f);
    e.calor = c >= SIN_CALOR && c <= CALOR_ALTO ? c : SIN_CALOR;
    if (e.fuego <= 0.0f) e.calor = SIN_CALOR;
    return true;
}

}  // namespace Horno
